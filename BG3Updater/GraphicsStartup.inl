#pragma once
#include "VulkanOwnership.h"
#include <dxgi1_2.h>
#include <d3d11.h>
#include <vulkan/vulkan.h>

BEGIN_SE()

// Detours rolls back a failed commit. Only abort a transaction we own.
template <class Stage>
bool StartupTransaction(Stage stage)
{
    if (DetourTransactionBegin() == NO_ERROR) {
        if (DetourUpdateThread(GetCurrentThread()) != NO_ERROR || !stage()) {
            DetourTransactionAbort();
        } else if (DetourTransactionCommit() == NO_ERROR) {
            return true;
        }
    }
    OutputDebugStringA("BG3Updater: startup hook transaction failed.\n");
    return false;
}

template <class Setup, class... Hooks>
bool AttachStartupHooks(Setup setup, Hooks&... hooks)
{
    if ((hooks.IsWrapped() || ...)) return false;
    if (StartupTransaction([&] {
        setup();
        return (hooks.IsWrapped() && ...);
    })) return true;

    (hooks.ResetAfterDetach(), ...);
    (hooks.ClearHook(), ...);
    return false;
}

template <class... Hooks>
bool DetachStartupHooks(Hooks&... hooks)
{
    if (!(hooks.IsWrapped() || ...)) return true;
    if (!StartupTransaction([&] { return (hooks.StageDetach() && ...); })) return false;
    (hooks.ResetAfterDetach(), ...);
    return true;
}

using EarlySwapProc = HRESULT STDMETHODCALLTYPE(IDXGIFactory2*, IUnknown*, HWND,
    DXGI_SWAP_CHAIN_DESC1 const*, DXGI_SWAP_CHAIN_FULLSCREEN_DESC const*, IDXGIOutput*, IDXGISwapChain1**);

#define STARTUP_HOOK(name, type) struct name##Tag {}; \
    using name##Hook = WrappableFunction<name##Tag, type>; \
    name##Hook* name##Hook::gHook;

STARTUP_HOOK(EarlyFactory, decltype(CreateDXGIFactory1))
STARTUP_HOOK(EarlySwap, EarlySwapProc)
STARTUP_HOOK(EarlyInstance, decltype(vkCreateInstance))
STARTUP_HOOK(EarlyDevice, decltype(vkCreateDevice))
STARTUP_HOOK(EarlyChain, decltype(vkCreateSwapchainKHR))
STARTUP_HOOK(EarlyDropChain, decltype(vkDestroySwapchainKHR))
STARTUP_HOOK(EarlyDropDevice, decltype(vkDestroyDevice))
STARTUP_HOOK(EarlyDropInstance, decltype(vkDestroyInstance))
#undef STARTUP_HOOK

// Observe creation only until the loader hands control to the renderer.
// Never create a second device or present frames from the loader.
class GraphicsStartup
{
    EarlyFactoryHook factory_;
    EarlySwapHook swap_;
    EarlyInstanceHook instance_;
    EarlyDeviceHook device_;
    EarlyChainHook chain_;
    EarlyDropChainHook dropChain_;
    EarlyDropDeviceHook dropDevice_;
    EarlyDropInstanceHook dropInstance_;
    PFN_vkGetInstanceProcAddr getInstance_{};
    HMODULE ownedModule_{};
    GraphicsStartupState state_{};
    std::mutex mutex_;

    void Factory(REFIID, void** out, HRESULT result)
    {
        if (FAILED(result) || !out || !*out) return;
        std::lock_guard lock(mutex_);
        if (swap_.IsWrapped()) return;
        IDXGIFactory2* factory{};
        if (FAILED(static_cast<IUnknown*>(*out)->QueryInterface(IID_PPV_ARGS(&factory)))) return;
        if (!AttachStartupHooks([&] {
            swap_.Wrap(ResolveFunctionTrampoline((*(void***)factory)[15]));
            swap_.SetPostHook(&GraphicsStartup::Swap, this);
        }, swap_)) {
            factory->Release();
        } else {
            state_.dxgiFactory = factory;
        }
    }

    void Swap(IDXGIFactory2*, IUnknown*, HWND window, DXGI_SWAP_CHAIN_DESC1 const* desc,
        DXGI_SWAP_CHAIN_FULLSCREEN_DESC const*, IDXGIOutput*, IDXGISwapChain1** out, HRESULT result)
    {
        RECT r{};
        if (FAILED(result) || !out || !*out || !desc || !GetClientRect(window, &r)
            || r.right <= 32 || r.bottom <= 32) return;
        std::lock_guard lock(mutex_);
        ID3D11Device* device{};
        if (FAILED((*out)->GetDevice(IID_PPV_ARGS(&device)))) return;
        device->Release();
        auto previous = static_cast<IDXGISwapChain1*>(state_.dxgiChain);
        if (previous) {
            HWND current{};
            if (SUCCEEDED(previous->GetHwnd(&current)) && current != window && IsWindow(current)) {
                // A background helper must not replace the foreground game
                // while the extender is still loading.
                if (GetForegroundWindow() == current
                    || (IsWindowVisible(current) && !IsWindowVisible(window))) return;
            }
        }
        (*out)->AddRef();
        if (previous) previous->Release();
        state_.dxgiChain = *out;
    }

    void Instance(VkInstanceCreateInfo const* info, VkAllocationCallbacks const*, VkInstance* out, VkResult result)
    {
        if (result != VK_SUCCESS || !out || !*out
            || !GraphicsExtensionEnabled(info, VK_KHR_SURFACE_EXTENSION_NAME)) return;
        std::lock_guard lock(mutex_);
        if (!state_.candidates.AddInstance(*out)) return;
        if (!state_.device) state_.instance = *out;
        auto create = getInstance_(*out, "vkCreateDevice");
        auto destroy = getInstance_(*out, "vkDestroyInstance");
        auto destroyDevice = getInstance_(*out, "vkDestroyDevice");
        if (!create || !destroy || !destroyDevice || device_.IsWrapped()) return;
        if (!AttachStartupHooks([&] {
            device_.Wrap(create);
            device_.SetPostHook(&GraphicsStartup::Device, this);
            dropInstance_.Wrap(destroy);
            dropInstance_.SetPreHook(&GraphicsStartup::DropInstance, this);
            dropDevice_.Wrap(destroyDevice);
            dropDevice_.SetPreHook(&GraphicsStartup::DropDevice, this);
        }, device_, dropInstance_, dropDevice_)) {
            state_.candidates.DropInstance(*out);
            state_.instance = nullptr;
        }
    }

    void Device(VkPhysicalDevice physical, VkDeviceCreateInfo const* info, VkAllocationCallbacks const*, VkDevice* out, VkResult result)
    {
        if (result != VK_SUCCESS || !out || !*out
            || !GraphicsExtensionEnabled(info, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) return;
        std::lock_guard lock(mutex_);
        // Remember a successor created before teardown without replacing the active device.
        auto owner = FindVulkanOwner(state_.candidates, physical, getInstance_);
        if (!owner) return;
        auto get = reinterpret_cast<PFN_vkGetDeviceProcAddr>(getInstance_(owner, "vkGetDeviceProcAddr"));
        if (!get) return;
        auto create = get(*out, "vkCreateSwapchainKHR");
        auto destroy = get(*out, "vkDestroySwapchainKHR");
        if (!create || !destroy) return;
        GraphicsStartupQueues requests{};
        requests.Capture(info);
        if (!state_.candidates.Remember(owner, physical, *out, requests) || state_.device) return;
        state_.instance = owner;
        state_.physical = physical;
        state_.device = *out;
        state_.queues = requests;
        if (chain_.IsWrapped()) return;
        if (!AttachStartupHooks([&] {
            chain_.Wrap(create);
            chain_.SetPostHook(&GraphicsStartup::Chain, this);
            dropChain_.Wrap(destroy);
            dropChain_.SetPreHook(&GraphicsStartup::DropChain, this);
        }, chain_, dropChain_)) {
            state_.candidates.Forget(*out);
            state_.physical = nullptr;
            state_.device = nullptr;
            state_.queues = {};
        }
    }

    void Chain(VkDevice device, VkSwapchainCreateInfoKHR const* info, VkAllocationCallbacks const*, VkSwapchainKHR* out, VkResult result)
    {
        if (result != VK_SUCCESS || !out || !info || info->imageExtent.width <= 32 || info->imageExtent.height <= 32) return;
        std::lock_guard lock(mutex_);
        if (!*out || !(info->imageUsage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)) return;
        if (state_.candidates.selected && state_.candidates.selected != device) return;
        auto entry = state_.candidates.Find(device);
        if (!entry || (state_.chain && info->oldSwapchain != state_.chain)) return;
        state_.candidates.selected = device;
        state_.instance = entry->instance;
        state_.physical = entry->physical;
        state_.device = device;
        state_.queues = entry->queues;
        state_.chain = *out;
        state_.width = info->imageExtent.width;
        state_.height = info->imageExtent.height;
        state_.format = info->imageFormat;
        state_.layers = info->imageArrayLayers;
    }

    void DropChain(VkDevice device, VkSwapchainKHR chain, VkAllocationCallbacks const*)
    {
        std::lock_guard lock(mutex_);
        if (device == state_.device && chain == state_.chain) state_.chain = nullptr;
    }

    void DropDevice(VkDevice device, VkAllocationCallbacks const*)
    {
        std::lock_guard lock(mutex_);
        state_.candidates.Forget(device);
        if (device == state_.device) {
            state_.device = state_.physical = state_.chain = nullptr;
            state_.queues = {};
        }
    }

    void DropInstance(VkInstance instance, VkAllocationCallbacks const*)
    {
        std::lock_guard lock(mutex_);
        state_.candidates.DropInstance(instance);
        if (instance == state_.instance) {
            state_.device = state_.physical = state_.chain = state_.instance = nullptr;
            state_.queues = {};
            for (auto i : state_.candidates.instances) if (i) state_.instance = i;
        }
    }

public:
    void Arm(bool load)
    {
        std::lock_guard lock(mutex_);
        if (factory_.IsWrapped() || instance_.IsWrapped()) return;
        auto dx = GetModuleHandleW(L"bg3_dx11.exe") != nullptr;
        auto name = dx ? L"dxgi.dll" : L"vulkan-1.dll";
        auto module = GetModuleHandleW(name);
        if (!module && load) {
            ownedModule_ = LoadLibraryExW(name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            module = ownedModule_;
        }
        if (!module) return;
        if (dx) {
            auto create = GetProcAddress(module, "CreateDXGIFactory1");
            if (!create) return;
            AttachStartupHooks([&] {
                factory_.Wrap(ResolveFunctionTrampoline(create));
                factory_.SetPostHook(&GraphicsStartup::Factory, this);
            }, factory_);
        } else {
            getInstance_ = reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(module, "vkGetInstanceProcAddr"));
            auto create = getInstance_ ? getInstance_(nullptr, "vkCreateInstance") : nullptr;
            if (!create) return;
            AttachStartupHooks([&] {
                instance_.Wrap(create);
                instance_.SetPostHook(&GraphicsStartup::Instance, this);
            }, instance_);
        }
    }

    bool Stop()
    {
        std::lock_guard lock(mutex_);
        return DetachStartupHooks(swap_, factory_, dropChain_, chain_,
            dropDevice_, device_, dropInstance_, instance_);
    }

    // Also cover a failed load or an older extender that never took ownership.
    void Finish()
    {
        auto unused = Take();
        if (unused.dxgiChain) static_cast<IDXGISwapChain1*>(unused.dxgiChain)->Release();
        if (unused.dxgiFactory) static_cast<IDXGIFactory2*>(unused.dxgiFactory)->Release();
        if (ownedModule_) FreeLibrary(std::exchange(ownedModule_, nullptr));
    }

    GraphicsStartupState Take()
    {
        std::lock_guard lock(mutex_);
        return std::exchange(state_, GraphicsStartupState{});
    }
};

static GraphicsStartup graphicsStartup;

extern "C" __declspec(dllexport) void SEUpdaterTakeGraphicsStartup(GraphicsStartupState* state, size_t size)
{
    if (!state || (size != sizeof(*state) && size != GraphicsStartupQueueSize && size != GraphicsStartupLegacySize)) return;
    auto snapshot = graphicsStartup.Take();
    std::memcpy(state, &snapshot, size);
}

END_SE()
