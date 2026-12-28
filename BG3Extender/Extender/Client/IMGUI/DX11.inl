#pragma once

#include <GameDefinitions/Base/Base.h>
#include <Extender/Client/IMGUI/Backends.h>
#include <Extender/Client/IMGUI/TextureMirror.inl>
#include <Extender/ScriptExtender.h>
#include <CoreLib/Wrappers.h>
#include <BG3Updater/GraphicsStartup.h>
#include <vulkan/vulkan.h>
#include <imgui.h>
#include <backends/imgui_impl_dx11.h>
#include <imgui_internal.h>
#include <dxgi1_2.h>
#include <d3d11.h>

BEGIN_SE()

using D3D11CreateDeviceProc = HRESULT WINAPI (_In_opt_ IDXGIAdapter*,
    D3D_DRIVER_TYPE, HMODULE, UINT,
    _In_reads_opt_(FeatureLevels) CONST D3D_FEATURE_LEVEL*,
    UINT FeatureLevels, UINT, _COM_Outptr_opt_ ID3D11Device**,
    _Out_opt_ D3D_FEATURE_LEVEL*, _COM_Outptr_opt_ ID3D11DeviceContext**);

using CreateDXGIFactory1Proc = HRESULT WINAPI (REFIID riid, _COM_Outptr_ void** ppFactory);

using DXGICreateSwapChainForHwndProc = HRESULT STDMETHODCALLTYPE (
    IDXGIFactory2* pFactory,
    _In_  IUnknown* pDevice,
    _In_  HWND hWnd,
    _In_  const DXGI_SWAP_CHAIN_DESC1* pDesc,
    _In_opt_  const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* pFullscreenDesc,
    _In_opt_  IDXGIOutput* pRestrictToOutput,
    _COM_Outptr_  IDXGISwapChain1** ppSwapChain);

using DXGISwapChainPresentProc = HRESULT STDMETHODCALLTYPE(
    IDXGISwapChain* pSwapChain,
    /* [in] */ UINT SyncInterval,
    /* [in] */ UINT Flags);

using DXGISwapChainResizeBuffersProc = HRESULT STDMETHODCALLTYPE(
    IDXGISwapChain* pSwapChain,
    /* [in] */ UINT BufferCount,
    /* [in] */ UINT Width,
    /* [in] */ UINT Height,
    /* [in] */ DXGI_FORMAT NewFormat,
    /* [in] */ UINT SwapChainFlags);

enum class D3D11CreateDeviceHookTag{};
using D3D11CreateDeviceHookType = WrappableFunction<D3D11CreateDeviceHookTag, D3D11CreateDeviceProc>;
D3D11CreateDeviceHookType* D3D11CreateDeviceHookType::gHook;

enum class CreateDXGIFactory1HookTag{};
using CreateDXGIFactory1HookType = WrappableFunction<CreateDXGIFactory1HookTag, CreateDXGIFactory1Proc>;
CreateDXGIFactory1HookType* CreateDXGIFactory1HookType::gHook;

enum class DXGICreateSwapChainForHwndHookTag{};
using DXGICreateSwapChainForHwndHookType = WrappableFunction<DXGICreateSwapChainForHwndHookTag, DXGICreateSwapChainForHwndProc>;
DXGICreateSwapChainForHwndHookType* DXGICreateSwapChainForHwndHookType::gHook;

enum class DXGISwapChainPresentHookTag{};
using DXGISwapChainPresentHookType = WrappableFunction<DXGISwapChainPresentHookTag, DXGISwapChainPresentProc>;
DXGISwapChainPresentHookType* DXGISwapChainPresentHookType::gHook;

enum class DXGISwapChainResizeBuffersHookTag{};
using DXGISwapChainResizeBuffersHookType = WrappableFunction<DXGISwapChainResizeBuffersHookTag, DXGISwapChainResizeBuffersProc>;
DXGISwapChainResizeBuffersHookType* DXGISwapChainResizeBuffersHookType::gHook;

END_SE()

BEGIN_NS(extui)

class DX11Backend : public RenderingBackend
{
public:
    DX11Backend(IMGUIManager& ui) : ui_(ui) {}

    ~DX11Backend() override
    {
        IMGUI_DEBUG("Destroying DX backend");
        DestroyUI();
        DisableHooks();
    }

    void EnableHooks() override
    {
        if (CreateDeviceHook_.IsWrapped()) return;

        IMGUI_DEBUG("DX11Backend::EnableHooks()");

        auto dx11Lib = LoadLibraryW(L"d3d11.dll");
        auto dxgiLib = LoadLibraryW(L"dxgi.dll");
        auto createDevice = dx11Lib ? (D3D11CreateDeviceProc*)GetProcAddress(dx11Lib, "D3D11CreateDevice") : nullptr;
        auto createDxgiFactory = dxgiLib ? (CreateDXGIFactory1Proc*)GetProcAddress(dxgiLib, "CreateDXGIFactory1") : nullptr;
        if (createDevice == nullptr || createDxgiFactory == nullptr) {
            ERR("DX11 not available (d3d11.dll/dxgi.dll); the extender UI won't show");
            return;
        }

        DetourTransactionBegin();
        DetourUpdateThread(GetCurrentThread());

        CreateDeviceHook_.Wrap(ResolveFunctionTrampoline(createDevice));
        CreateDxgiFactoryHook_.Wrap(ResolveFunctionTrampoline(createDxgiFactory));
        DetourTransactionCommit();

        CreateDeviceHook_.SetPostHook(&DX11Backend::D3D11CreateDeviceHooked, this);
        CreateDxgiFactoryHook_.SetPostHook(&DX11Backend::CreateDXGIFactory1Hooked, this);
        DXGICreateSwapChainForHwndHook_.SetPostHook(&DX11Backend::DXGICreateSwapChainForHwndHooked, this);
        DXGISwapChainPresentHook_.SetPreHook(&DX11Backend::DXGISwapChainPresentHooked, this);
        DXGISwapChainResizeBuffersHook_.SetPostHook(&DX11Backend::DXGISwapChainResizeBuffersHooked, this);

        auto early = TakeGraphicsStartupState();
        if (early.dxgiFactory) {
            auto factory = static_cast<IDXGIFactory2*>(early.dxgiFactory);
            BindFactory(factory);
            factory->Release();
        }
        if (early.dxgiChain) {
            auto chain = static_cast<IDXGISwapChain1*>(early.dxgiChain);
            DXGI_SWAP_CHAIN_DESC1 desc{};
            ID3D11Device* device{};
            if (SUCCEEDED(chain->GetDesc1(&desc)) && SUCCEEDED(chain->GetDevice(IID_PPV_ARGS(&device)))) {
                DEBUG("DX11: adopting startup swapchain");
                device_ = device;
                device_->GetImmediateContext(&context_);
                context_->Release();
                device->Release();
                BindSwapChain(chain, &desc, true);
            }
            chain->Release();
        }
    }

    void DisableHooks() override
    {
        if (!CreateDeviceHook_.IsWrapped()) return;

        IMGUI_DEBUG("DX11Backend::DisableHooks()");

        DetourTransactionBegin();
        DetourUpdateThread(GetCurrentThread());
        CreateDeviceHook_.Unwrap();
        CreateDxgiFactoryHook_.Unwrap();
        DetourTransactionCommit();
    }

    void InitializeUI() override
    {
        if (initialized_) return;

        IMGUI_DEBUG("DX11Backend::InitializeUI()");
        ImGui_ImplDX11_Init(device_, context_);

        initializationFailed_ = false;
        renderObjectsCreated_ = false;
        initialized_ = true;
    }

    void DestroyUI() override
    {
        if (!initialized_) return;

        IMGUI_DEBUG("DX11Backend::DestroyUI()");
        mirroredTextures_.Destroy(&ImGui_ImplDX11_UpdateTexture);
        ImGui_ImplDX11_Shutdown();
        initialized_ = false;
        renderObjectsCreated_ = false;
    }

    void NewFrame() override
    {
        curViewport_ = (curViewport_ + 1) % viewports_.size();
        GImGui->Viewports[0] = &viewports_[curViewport_].Viewport;

        if (!renderObjectsCreated_ && !initializationFailed_) {
            std::lock_guard _(globalResourceLock_);
            OPTICK_EVENT("CreateDeviceObjects", Optick::Category::Rendering);
            IMGUI_DEBUG("Re-initializing DX11 render objects");
            initializationFailed_ = !ImGui_ImplDX11_CreateDeviceObjects();
            if (initializationFailed_) {
                ERR("Failed to initialize IMGUI DX11 backend!");
            } else {
                renderObjectsCreated_ = true;
            }
        }

        if (!initializationFailed_) {
            ImGui_ImplDX11_NewFrame();
        }
    }

    void FinishFrame() override
    {
        OPTICK_EVENT(Optick::Category::Rendering);
        std::lock_guard _(globalResourceLock_);
        auto& vp = viewports_[curViewport_].Viewport;
        auto& drawLists = viewports_[curViewport_].ClonedDrawLists;

        for (auto list : drawLists) {
            list->~ImDrawList();
            IM_FREE(list);
        }

        drawLists.clear();

        for (int i = 0; i < vp.DrawDataP.CmdLists.Size; i++) {
            auto list = vp.DrawDataP.CmdLists[i];
            auto drawList = list->CloneOutput();
            vp.DrawDataP.CmdLists[i] = drawList;
            drawLists.push_back(drawList);
        }

        mirroredTextures_.Sync(vp.DrawDataP);
        drawViewport_ = curViewport_;
    }

    void ClearFrame() override
    {
        std::lock_guard _(globalResourceLock_);
        drawViewport_ = -1;
    }
    
    bool IsInitialized() override
    {
        return initialized_;
    }

    glm::ivec2 GetViewportSize() override
    {
        return glm::ivec2(width_, height_);
    }

    std::optional<TextureLoadResult> RegisterTexture(TextureDescriptor* descriptor) override
    {
        if (descriptor->DX11.Views.size() != 1 || !descriptor->DX11.Views[0].View) {
            ERR("DX11 texture has no render view?");
            return {};
        }

        auto view = descriptor->DX11.Views[0].View;
        return TextureLoadResult{ reinterpret_cast<TextureOpaqueHandle>(view), descriptor->DX11.Width, descriptor->DX11.Height };
    }

    void UnregisterTexture(TextureOpaqueHandle opaqueHandle) override
    {
    }

    std::optional<ImTextureID> BindTexture(TextureOpaqueHandle opaqueHandle) override
    {
        return (ImTextureID)opaqueHandle;
    }

private:
    struct ViewportInfo
    {
        ImGuiViewportP Viewport;
        Array<ImDrawList*> ClonedDrawLists;
    };

    void WINAPI D3D11CreateDeviceHooked(IDXGIAdapter* pAdapter,
        D3D_DRIVER_TYPE DriverType, HMODULE Software, UINT Flags, const D3D_FEATURE_LEVEL* pFeatureLevels,
        UINT FeatureLevels, UINT SDKVersion, ID3D11Device** ppDevice,
        D3D_FEATURE_LEVEL* pFeatureLevel, ID3D11DeviceContext** ppImmediateContext, HRESULT result)
    {
        IMGUI_DEBUG("D3D11CreateDevice -> %p, %d", *ppDevice, result);
        IMGUI_DEBUG("DriverType %x, Software %p, Flags %x, FeatureLevels %d, SDKVersion %x, ppImmediateContext %p", DriverType, Software, Flags, FeatureLevels, SDKVersion, ppImmediateContext);

        for (uint32_t i = 0; i < FeatureLevels; i++) {
            IMGUI_DEBUG("FeatureLevel=%x", pFeatureLevels[i]);
        }

        if (!SUCCEEDED(result)) return;

        if (device_ == nullptr && ppImmediateContext != nullptr 
            // Filter out extra device created by nvidia overlay
            && FeatureLevels == 1
            && (*pFeatureLevels == D3D_FEATURE_LEVEL_11_1 || *pFeatureLevels == D3D_FEATURE_LEVEL_11_0)) {
            adapter_ = pAdapter;
            context_ = *ppImmediateContext;
            device_ = *ppDevice;
            IMGUI_DEBUG("Bind: Adapter %p, Context %p, Device %p", adapter_, context_, device_);
        }
    }

    void WINAPI CreateDXGIFactory1Hooked(REFIID riid, void** ppFactory, HRESULT result)
    {
        IMGUI_DEBUG("CreateDXGIFactory1 -> %p, %d", *ppFactory, result);
        IMGUI_DEBUG("RIID: %08x %04x %04x %016llx", riid.Data1, riid.Data2, riid.Data3, *(uint64_t*)&riid.Data4[0]);

        if (!SUCCEEDED(result)) return;
        if (riid != IID_IDXGIFactory1) return;

        if (DXGICreateSwapChainForHwndHook_.IsWrapped()) return;

        BindFactory((IDXGIFactory2*)*ppFactory);
    }

    void BindFactory(IDXGIFactory2* factory)
    {
        auto createSwapChain = (*(void***)factory)[15];

        IMGUI_DEBUG("Hooking DXGICreateSwapChainForHwnd");
        DetourTransactionBegin();
        DetourUpdateThread(GetCurrentThread());
        DXGICreateSwapChainForHwndHook_.Wrap(ResolveFunctionTrampoline(createSwapChain));
        DetourTransactionCommit();
    }

    void STDMETHODCALLTYPE DXGICreateSwapChainForHwndHooked(
        IDXGIFactory2* pFactory,
        IUnknown* pDevice,
        HWND hWnd,
        const DXGI_SWAP_CHAIN_DESC1* pDesc,
        const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* pFullscreenDesc,
        IDXGIOutput* pRestrictToOutput,
        IDXGISwapChain1** ppSwapChain,
        HRESULT result)
    {
        IMGUI_DEBUG("DXGICreateSwapChainForHwnd -> %p, %d",
            ppSwapChain != nullptr ? *ppSwapChain : nullptr, result);

        if (!SUCCEEDED(result)
            || ppSwapChain == nullptr
            || *ppSwapChain == nullptr
            || pDevice == nullptr
            || pDesc == nullptr) {
            return;
        }

        IMGUI_DEBUG(
            "Device %p, HWND %p, %d x %d, fmt %d, usage %d, flags %x",
            pDevice, (void*)hWnd, pDesc->Width, pDesc->Height,
            pDesc->Format, pDesc->BufferUsage, pDesc->Flags);

        // FG / interop layers may create auxiliary swap chains while handling
        // the game's CreateSwapChainForHwnd call. Only bind the ImGui backend
        // to swap chains created from BG3's D3D11 device.
        ID3D11Device* candidateDevice{ nullptr };

        if (FAILED(pDevice->QueryInterface(IID_PPV_ARGS(&candidateDevice)))
            || candidateDevice == nullptr) {
            IMGUI_DEBUG("Ignoring non-D3D11 swap chain %p", *ppSwapChain);
            return;
        }

        bool isGameDevice = (device_ != nullptr && candidateDevice == device_);
        candidateDevice->Release();

        if (!isGameDevice) {
            IMGUI_DEBUG(
                "Ignoring swap chain %p created for a different D3D11 device",
                *ppSwapChain);
            return;
        }

        // OptiScaler's DX11 -> DX12 FG bridge creates a hidden 1x1 D3D11
        // helper swap chain. Do not let helper swap chains become BG3SE's
        // ImGui presentation target.
        RECT clientRect{};

        if (GetClientRect(hWnd, &clientRect)) {
            auto clientWidth = clientRect.right - clientRect.left;
            auto clientHeight = clientRect.bottom - clientRect.top;

            if (clientWidth <= 32 || clientHeight <= 32) {
                IMGUI_DEBUG(
                    "Ignoring helper swap chain %p on tiny HWND %p (%ld x %ld)",
                    *ppSwapChain, (void*)hWnd, clientWidth, clientHeight);
                return;
            }
        }

        BindSwapChain(*ppSwapChain, pDesc, false);
    }

    void BindSwapChain(IDXGISwapChain1* newSwapChain, DXGI_SWAP_CHAIN_DESC1 const* pDesc, bool deferred)
    {
        auto present = (*(void***)newSwapChain)[8];
        auto resizeBuffers = (*(void***)newSwapChain)[13];
        if (!present || !resizeBuffers) return;

        // Compare the vtable entries before resolving jumps. Installed detours
        // can turn the first instruction into a jump to our own hook.
        if (!DXGISwapChainPresentHook_.IsWrapped()
            || !DXGISwapChainResizeBuffersHook_.IsWrapped()
            || presentEntry_ != present || resizeBuffersEntry_ != resizeBuffers) {
            // Complete the detach before reusing the wrapper's trampoline storage.
            if (DXGISwapChainPresentHook_.IsWrapped() || DXGISwapChainResizeBuffersHook_.IsWrapped()) {
                if (DetourTransactionBegin() != NO_ERROR) return;
                if (DetourUpdateThread(GetCurrentThread()) != NO_ERROR
                    || !DXGISwapChainPresentHook_.StageDetach()
                    || !DXGISwapChainResizeBuffersHook_.StageDetach()) {
                    DetourTransactionAbort();
                    ERR("DX11: failed to detach previous swap chain hooks");
                    return;
                }
                if (DetourTransactionCommit() != NO_ERROR) {
                    ERR("DX11: failed to commit swap chain detach");
                    return;
                }

                DXGISwapChainPresentHook_.ResetAfterDetach();
                DXGISwapChainResizeBuffersHook_.ResetAfterDetach();
                presentEntry_ = nullptr;
                resizeBuffersEntry_ = nullptr;
                swapChain_ = nullptr;
                initializeOnPresent_ = false;
            }

            if (DetourTransactionBegin() != NO_ERROR) return;
            if (DetourUpdateThread(GetCurrentThread()) != NO_ERROR) {
                DetourTransactionAbort();
                return;
            }

            DXGISwapChainPresentHook_.Wrap(ResolveFunctionTrampoline(present));
            DXGISwapChainResizeBuffersHook_.Wrap(ResolveFunctionTrampoline(resizeBuffers));
            auto const ready = DXGISwapChainPresentHook_.IsWrapped() && DXGISwapChainResizeBuffersHook_.IsWrapped();
            if (!ready) DetourTransactionAbort();
            if (!ready || DetourTransactionCommit() != NO_ERROR) {
                // Detours rolls back a failed commit. Discard provisional
                // trampolines so that the next chain can retry the attach.
                DXGISwapChainPresentHook_.ResetAfterDetach();
                DXGISwapChainResizeBuffersHook_.ResetAfterDetach();
                ERR("DX11: failed to bind swap chain hooks");
                return;
            }

            presentEntry_ = present;
            resizeBuffersEntry_ = resizeBuffers;
        }

        initializeOnPresent_ = deferred;
        swapChain_ = newSwapChain;
        width_ = pDesc->Width;
        height_ = pDesc->Height;

        if (!deferred && swapChain_ != nullptr && device_ != nullptr) {
            ui_.OnRenderBackendInitialized();
        }
    }

    void STDMETHODCALLTYPE DXGISwapChainPresentHooked(
        IDXGISwapChain* pSwapChain,
        /* [in] */ UINT SyncInterval,
        /* [in] */ UINT Flags)
    {
        if (initializeOnPresent_ && pSwapChain == swapChain_) {
            initializeOnPresent_ = false;
            ui_.OnRenderBackendInitialized();
        }
        std::lock_guard _(globalResourceLock_);
        if (pSwapChain != swapChain_
            || !initialized_
            || initializationFailed_
            || !renderObjectsCreated_
            || drawViewport_ == -1) {
            return;
        }

        auto& vp = viewports_[drawViewport_].Viewport;
        if (!vp.DrawDataP.Valid) return;

        mirroredTextures_.BeginRender();
        ImGui_ImplDX11_RenderDrawData(&vp.DrawDataP);
    }

    void STDMETHODCALLTYPE DXGISwapChainResizeBuffersHooked(
        IDXGISwapChain* pSwapChain,
        /* [in] */ UINT BufferCount,
        /* [in] */ UINT Width,
        /* [in] */ UINT Height,
        /* [in] */ DXGI_FORMAT NewFormat,
        /* [in] */ UINT SwapChainFlags,
        HRESULT result)
    {
        if (!SUCCEEDED(result)) return;
        if (pSwapChain != swapChain_) return;

        IMGUI_DEBUG("DXGISwapChainResizeBuffers -> (%d, %d)", Width, Height);
        // A zero dimension lets DXGI choose the client area size.
        if (!Width || !Height) {
            DXGI_SWAP_CHAIN_DESC desc{};
            if (FAILED(pSwapChain->GetDesc(&desc))) return;
            Width = desc.BufferDesc.Width;
            Height = desc.BufferDesc.Height;
        }

        if (Width && Height && (width_ != Width || height_ != Height)) {
            width_ = Width;
            height_ = Height;
            ui_.OnViewportResized();
        }
    }


    IMGUIManager& ui_;
    std::array<ViewportInfo, 3> viewports_;
    int32_t drawViewport_{ -1 };
    int32_t curViewport_{ 0 };
    TextureMirrorSet mirroredTextures_;

    IDXGIAdapter* adapter_{ nullptr };
    ID3D11DeviceContext* context_{ nullptr };
    ID3D11Device* device_{ nullptr };
    void* presentEntry_{ nullptr };
    void* resizeBuffersEntry_{ nullptr };
    bool initializeOnPresent_{ false };
    IDXGISwapChain* swapChain_{ nullptr };

    bool initialized_{ false };
    bool renderObjectsCreated_{ false };
    bool initializationFailed_{ false };
    std::mutex globalResourceLock_;
    uint32_t width_{ 0 };
    uint32_t height_{ 0 };

    D3D11CreateDeviceHookType CreateDeviceHook_;
    CreateDXGIFactory1HookType CreateDxgiFactoryHook_;
    DXGICreateSwapChainForHwndHookType DXGICreateSwapChainForHwndHook_;
    DXGISwapChainPresentHookType DXGISwapChainPresentHook_;
    DXGISwapChainResizeBuffersHookType DXGISwapChainResizeBuffersHook_;
};

END_NS()
