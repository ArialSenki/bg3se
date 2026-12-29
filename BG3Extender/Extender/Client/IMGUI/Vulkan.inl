#pragma once

#include <GameDefinitions/Base/Base.h>
#include <Extender/Client/IMGUI/Backends.h>
#include <Extender/Client/IMGUI/TextureMirror.inl>
#include <Extender/ScriptExtender.h>
#include <CoreLib/Wrappers.h>
#include <BG3Updater/VulkanOwnership.h>
#include <vulkan/vulkan.h>
#include <imgui.h>
#include <backends/imgui_impl_vulkan.h>
#include <imgui_internal.h>

BEGIN_SE()

#define VK_HOOK(name) enum class Vk##name##HookTag {}; \
    using Vk##name##HookType = WrappableFunction<Vk##name##HookTag, decltype(vk##name)>; \
    Vk##name##HookType* Vk##name##HookType::gHook;

VK_HOOK(CreateInstance)
VK_HOOK(DestroyInstance)
VK_HOOK(CreateDevice)
VK_HOOK(DestroyDevice)
VK_HOOK(CreateSwapchainKHR)
VK_HOOK(DestroySwapchainKHR)
VK_HOOK(QueuePresentKHR)

END_SE()


#define VK_ACCESS_ALL_READ_BITS                                                        \
  (VK_ACCESS_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_INDEX_READ_BIT |                    \
   VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_UNIFORM_READ_BIT |                  \
   VK_ACCESS_INPUT_ATTACHMENT_READ_BIT | VK_ACCESS_SHADER_READ_BIT |                   \
   VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | \
   VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_HOST_READ_BIT | VK_ACCESS_MEMORY_READ_BIT)

BEGIN_NS(extui)

class VulkanBackend : public RenderingBackend
{
public:
    static constexpr unsigned TextureSoftCap = 2000;
    static constexpr unsigned TextureHardCap = 2048;

    VulkanBackend(IMGUIManager& ui) : ui_(ui) {}

    ~VulkanBackend() override
    {
        IMGUI_DEBUG("Destroying VK backend");
        DestroyUI();
        releaseSwapChain(swapchain_);
        ReleaseRetiredPools();
        DisableHooks();
    }

    void EnableHooks() override
    {
        if (CreateInstanceHook_.IsWrapped()) return;

        IMGUI_DEBUG("VulkanBackend::EnableHooks()");

        DetourTransactionBegin();
        DetourUpdateThread(GetCurrentThread());
        auto createInstance = vkGetInstanceProcAddr(nullptr, "vkCreateInstance");
        CreateInstanceHook_.Wrap(createInstance);
        DetourTransactionCommit();

        CreateInstanceHook_.SetPostHook(&VulkanBackend::vkCreateInstanceHooked, this);
        DestroyInstanceHook_.SetPreHook(&VulkanBackend::vkDestroyInstanceHooked, this);
        CreateDeviceHook_.SetPostHook(&VulkanBackend::vkCreateDeviceHooked, this);
        DestroyDeviceHook_.SetPreHook(&VulkanBackend::vkDestroyDeviceHooked, this);
        CreateSwapchainKHRHook_.SetPostHook(&VulkanBackend::vkCreateSwapchainKHRHooked, this);
        DestroySwapchainKHRHook_.SetPreHook(&VulkanBackend::vkDestroySwapchainKHRHooked, this);
        QueuePresentKHRHook_.SetWrapper(&VulkanBackend::vkQueuePresentKHRHooked, this);

        auto early = TakeGraphicsStartupState();
        if (early.instance) {
            DEBUG("Vulkan: adopting startup instance (device %d, swapchain %d)", early.device != nullptr, early.chain != nullptr);
            BindInstance(static_cast<VkInstance>(early.instance), &early.candidates);
            if (early.device) {
                BindDevice(static_cast<VkPhysicalDevice>(early.physical), static_cast<VkDevice>(early.device), early.queues);
                if (early.chain && device_ == static_cast<VkDevice>(early.device)) {
                    VkSwapchainCreateInfoKHR info{};
                    info.imageExtent = { early.width, early.height };
                    info.imageArrayLayers = early.layers;
                    info.imageFormat = static_cast<VkFormat>(early.format);
                    candidates_.selected = device_;
                    swapChain_ = static_cast<VkSwapchainKHR>(early.chain);
                    TrackSwapChain(info);
                }
            }
            // The first provisional device may have disappeared before the
            // handoff. Arm swapchain hooks for any remaining live candidate.
            if (!device_ && !early.candidates.selected) {
                for (auto const& entry : early.candidates.devices) {
                    if (!entry.device || entry.device == early.device) continue;
                    BindDevice(static_cast<VkPhysicalDevice>(entry.physical),
                        static_cast<VkDevice>(entry.device), entry.queues);
                    if (device_) break;
                }
            }
        }
    }

    void DisableHooks() override
    {
        if (!CreateInstanceHook_.IsWrapped()) return;

        IMGUI_DEBUG("VulkanBackend::DisableHooks()");

        DetourTransactionBegin();
        DetourUpdateThread(GetCurrentThread());
        CreateInstanceHook_.Unwrap();
        DestroyInstanceHook_.Unwrap();
        CreateDeviceHook_.Unwrap();
        DestroyDeviceHook_.Unwrap();
        CreateSwapchainKHRHook_.Unwrap();
        DestroySwapchainKHRHook_.Unwrap();
        QueuePresentKHRHook_.Unwrap();
        DetourTransactionCommit();
    }

    void InitializeUI() override
    {
        if (initialized_) return;
        if (!renderQueue_ || !swapchain_.renderPass_ || !swapchain_.commandPool_ || swapchain_.images_.size() < 2) return;

        IMGUI_DEBUG("VulkanBackend::InitializeUI()");

        // ImGui 1.93 binds images and samplers in separate descriptor sets.
        static_assert(TextureHardCap >= TextureSoftCap + IMGUI_IMPL_VULKAN_MINIMUM_SAMPLED_IMAGE_POOL_SIZE);
        VkDescriptorPoolSize poolSizes[] = {
            { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, TextureHardCap },
            { VK_DESCRIPTOR_TYPE_SAMPLER, IMGUI_IMPL_VULKAN_MINIMUM_SAMPLER_POOL_SIZE }
        };

        VkDescriptorPoolCreateInfo createInfo
        {
            .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
            .pNext = nullptr,
            .flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT,
            .maxSets = TextureHardCap + IMGUI_IMPL_VULKAN_MINIMUM_SAMPLER_POOL_SIZE,
            .poolSizeCount = 2,
            .pPoolSizes = poolSizes
        };
        auto result = vkCreateDescriptorPool(device_, &createInfo, nullptr, &descriptorPool_);
        if (result != VK_SUCCESS) {
            descriptorPool_ = VK_NULL_HANDLE;
            ERR("[IMGUI] vkCreateDescriptorPool failed: %d", result);
            return;
        }

        IMGUI_DEBUG("VK initialization: desc pool %p", descriptorPool_);

        ImGui_ImplVulkan_InitInfo init_info = {};
        init_info.Instance = instance_;
        init_info.PhysicalDevice = physicalDevice_;
        init_info.Device = device_;
        init_info.QueueFamily = queueFamily_;
        init_info.Queue = renderQueue_;
        // The game may destroy its own pipeline cache before a UI rebuild.
        init_info.PipelineCache = VK_NULL_HANDLE;
        init_info.DescriptorPool = descriptorPool_;
        init_info.MinImageCount = swapchain_.images_.size();
        init_info.ImageCount = swapchain_.images_.size();
        init_info.Allocator = nullptr;
        init_info.CheckVkResultFn = [](VkResult err) {
            if (err != VK_SUCCESS) {
                ERR("[IMGUI] VK operation failed: %d", err);
                TryDebugBreak();
            }
        };

        init_info.PipelineInfoMain.RenderPass = swapchain_.renderPass_;
        init_info.PipelineInfoMain.Subpass = 0;
        init_info.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
        ImGui_ImplVulkan_Init(&init_info);

        initialized_ = true;

        IMGUI_DEBUG("VK POSTINIT - uiFrameworkStarted %d", uiFrameworkStarted_ ? 1 : 0);
        IMGUI_DEBUG("    Instance %p, PhysicalDevice %p, Device %p", instance_, physicalDevice_, device_);
        IMGUI_DEBUG("    QueueFamily %d, RenderQueue %p", queueFamily_, renderQueue_, swapChain_);
        IMGUI_DEBUG("    PipelineCache %p, DescriptorPool %p", init_info.PipelineCache, descriptorPool_);
        IMGUI_DEBUG("VK SWAPCHAIN");
        IMGUI_DEBUG("    SwapChain %p, RenderPass %p, CommandPool %p", swapChain_, swapchain_.renderPass_, swapchain_.commandPool_);
        IMGUI_DEBUG("VK FRAMEBUFFERS");
        for (auto const& image : swapchain_.images_) {
            IMGUI_DEBUG("    Image %p, FB %p, View %p, Fence %p", image.image, image.framebuffer, image.view, image.fence);
        }
    }

    void DestroyUI() override
    {
        if (!initialized_) return;

        IMGUI_DEBUG("VK shutdown");

        mirroredTextures_.Destroy(&ImGui_ImplVulkan_UpdateTexture);
        ImGui_ImplVulkan_Shutdown();
        drawViewport_ = -1;
        initialized_ = false;

        // ImGui leaves its sampler sets in external pools. Retire the entire generation
        // so an old frame can finish using its images without starving the next backend.
        if (poolSubmitted_ || !textureDescriptors_.empty()) {
            retiredPools_.push_back(RetiredPool{ descriptorPool_, textureGeneration_.load(), RetiredPoolPresents });
        } else {
            vkDestroyDescriptorPool(device_, descriptorPool_, nullptr);
        }
        descriptorPool_ = VK_NULL_HANDLE;
        poolSubmitted_ = false;
        textureDescriptors_.clear();
        textureGeneration_++;
    }

    uint32_t TextureGeneration() override
    {
        return textureGeneration_.load();
    }

    void NewFrame() override
    {
        // Speculative check to avoid unnecessary locking
        if (!initialized_) return;

        OPTICK_EVENT(Optick::Category::Rendering);
        std::lock_guard _(globalResourceLock_);

        // Locked check (at this point we're certain noone is manipulating the initialized flag)
        if (!initialized_) return;

        curViewport_ = (curViewport_ + 1) % viewports_.size();
        GImGui->Viewports[0] = &viewports_[curViewport_].Viewport;
        frameGeneration_ = textureGeneration_.load();

        ImGui_ImplVulkan_NewFrame();
        IMGUI_FRAME_DEBUG("VK: NewFrame");
    }

    void FinishFrame() override
    {
        // Speculative check to avoid unnecessary locking
        if (!initialized_) return;

        OPTICK_EVENT(Optick::Category::Rendering);
        std::lock_guard _(globalResourceLock_);

        // Locked check (at this point we're certain noone is manipulating the initialized flag)
        if (!initialized_) return;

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
        drawGeneration_ = frameGeneration_;
        IMGUI_FRAME_DEBUG("VK: FinishFrame");
    }

    void ClearFrame() override
    {
        if (!initialized_) return;

        std::lock_guard _(globalResourceLock_);
        drawViewport_ = -1;
    }

    std::optional<TextureLoadResult> RegisterTexture(TextureDescriptor* descriptor) override
    {
        std::lock_guard _(globalResourceLock_);
        if (!initialized_) return {};

        if (descriptor->Vulkan.Views.size() != 1 || !descriptor->Vulkan.Views[0] || !descriptor->Vulkan.Views[0]->View) {
            ERR("VK texture has no render view?");
            return {};
        }

        auto view = descriptor->Vulkan.Views[0]->View;
        if (textures_ >= TextureSoftCap) {
            if (!textureLimitWarningShown_) {
                ERR("UI texture limit reached. Newly loaded textures may not load or render correctly");
                textureLimitWarningShown_ = true;
            }
            return {};
        }

        textures_++;
        return TextureLoadResult{ 
            TextureOpaqueHandle(view),
            descriptor->Vulkan.ImageData.Width, 
            descriptor->Vulkan.ImageData.Height
        };
    }

    void UnregisterTexture(TextureOpaqueHandle opaqueHandle) override
    {
        // The render thread may be tearing the UI down (swapchain rebuild) at the same time.
        std::lock_guard _(globalResourceLock_);
        // Older sets belong to retired pools. Still drop the reference during a rebuild.
        auto imageView = static_cast<VkImageView>(opaqueHandle);
        auto desc = textureDescriptors_.get_or_default(imageView, 0);
        if (desc) {
            vkFreeDescriptorSets(device_, descriptorPool_, 1, &desc);
            textureDescriptors_.remove(imageView);
        }

        // The count restarts at 0 with a new device; textures of the old one must not wrap it
        if (textures_ > 0) textures_--;
    }

    std::optional<ImTextureID> BindTexture(TextureOpaqueHandle opaqueHandle) override
    {
        std::lock_guard _(globalResourceLock_);
        // Not ready (swapchain being rebuilt): no texture this frame; the caller retries later
        // and keeps its binding.
        if (!initialized_) return ImTextureID{};

        auto imageView = static_cast<VkImageView>(opaqueHandle);
        auto desc = textureDescriptors_.get_or_default(imageView, 0);
        if (!desc) {
            desc = ImGui_ImplVulkan_AddTexture(imageView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            if (desc) {
                textureDescriptors_.set(imageView, desc);
            }
        }
        
        return (ImTextureID)desc;
    }

    bool IsInitialized() override
    {
        return initialized_;
    }

    glm::ivec2 GetViewportSize() override
    {
        return glm::ivec2(swapchain_.width_, swapchain_.height_);
    }

private:
    struct SwapchainImageInfo
    {
        VkImage image{ VK_NULL_HANDLE };
        VkFramebuffer framebuffer{ VK_NULL_HANDLE };
        VkImageView view{ VK_NULL_HANDLE };
        VkFence fence{ VK_NULL_HANDLE };
        VkSemaphore uiDoneSemaphore{ VK_NULL_HANDLE };
        VkCommandBuffer commandBuffer{ VK_NULL_HANDLE };
        bool inFlight{ false };
    };

    struct SwapchainInfo
    {
        VkRenderPass renderPass_{ VK_NULL_HANDLE };
        VkCommandPool commandPool_{ VK_NULL_HANDLE };
        Array<SwapchainImageInfo> images_;
        uint32_t width_{ 0 };
        uint32_t height_{ 0 };
    };

    struct ViewportInfo
    {
        ImGuiViewportP Viewport;
        Array<ImDrawList*> ClonedDrawLists;
    };

    void vkCreateInstanceHooked(
        const VkInstanceCreateInfo* pCreateInfo,
        const VkAllocationCallbacks* pAllocator,
        VkInstance* pInstance,
        VkResult result)
    {
        if (result != VK_SUCCESS || !pInstance || !*pInstance
            || !GraphicsExtensionEnabled(pCreateInfo, VK_KHR_SURFACE_EXTENSION_NAME)) return;
        IMGUI_DEBUG("vkCreateInstance -> %p, %d", *pInstance, result);
        if (pCreateInfo->pApplicationInfo != nullptr && pCreateInfo->pApplicationInfo->pApplicationName != nullptr) {
            IMGUI_DEBUG("App=%s", pCreateInfo->pApplicationInfo->pApplicationName);
        }

        for (uint32_t i = 0; i < pCreateInfo->enabledLayerCount; i++) {
            IMGUI_DEBUG("Layer=%s", pCreateInfo->ppEnabledLayerNames[i]);
        }

        for (uint32_t i = 0; i < pCreateInfo->enabledExtensionCount; i++) {
            IMGUI_DEBUG("Extension=%s", pCreateInfo->ppEnabledExtensionNames[i]);
        }

        BindInstance(*pInstance);
    }

    void vkDestroyInstanceHooked(VkInstance instance, const VkAllocationCallbacks*)
    {
        std::lock_guard _(globalResourceLock_);
        candidates_.DropInstance(instance);
        if (instance == instance_) instance_ = VK_NULL_HANDLE;
    }

    void BindInstance(VkInstance instance, GraphicsCandidates const* startup = nullptr)
    {
        std::lock_guard _(globalResourceLock_);
        if (startup) candidates_ = *startup;
        if (!candidates_.AddInstance(instance)) return;
        if (device_) return;
        instance_ = instance;

        if (!CreateDeviceHook_.IsWrapped()) {
            IMGUI_DEBUG("Hooking CreateDevice()");

            DetourTransactionBegin();
            DetourUpdateThread(GetCurrentThread());
            auto createDevice = vkGetInstanceProcAddr(instance_, "vkCreateDevice");
            auto destroyDevice = vkGetInstanceProcAddr(instance_, "vkDestroyDevice");
            DestroyInstanceHook_.Wrap(vkGetInstanceProcAddr(instance_, "vkDestroyInstance"));
            CreateDeviceHook_.Wrap(createDevice);
            DestroyDeviceHook_.Wrap(destroyDevice);
            DetourTransactionCommit();
        }
    }

    void vkCreateDeviceHooked(
        VkPhysicalDevice physicalDevice,
        const VkDeviceCreateInfo* pCreateInfo,
        const VkAllocationCallbacks* pAllocator,
        VkDevice* pDevice,
        VkResult result)
    {
        if (result != VK_SUCCESS || !pDevice || !*pDevice
            || !GraphicsExtensionEnabled(pCreateInfo, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) return;
        IMGUI_DEBUG("vkCreateDevice flags=%x -> %p, %d", pCreateInfo->flags, *pDevice, result);

        for (uint32_t i = 0; i < pCreateInfo->queueCreateInfoCount; i++) {
            auto const& queue = pCreateInfo->pQueueCreateInfos[i];
            IMGUI_DEBUG("Queue=%x, %d, %d", queue.flags, queue.queueFamilyIndex, queue.queueCount);
        }

        for (uint32_t i = 0; i < pCreateInfo->enabledLayerCount; i++) {
            IMGUI_DEBUG("Layer=%s", pCreateInfo->ppEnabledLayerNames[i]);
        }

        for (uint32_t i = 0; i < pCreateInfo->enabledExtensionCount; i++) {
            IMGUI_DEBUG("Extension=%s", pCreateInfo->ppEnabledExtensionNames[i]);
        }

        GraphicsStartupQueues requests{};
        requests.Capture(pCreateInfo);
        BindDevice(physicalDevice, *pDevice, requests);
    }

    struct GraphicsQueue
    {
        VkQueue handle;
        uint32_t family;
        uint32_t index;
    };

    static std::vector<GraphicsQueue> GetGraphicsQueues(VkPhysicalDevice physicalDevice,
        VkDevice device, GraphicsStartupQueues const& requests)
    {
        std::vector<GraphicsQueue> queues;
        if (!requests.count || requests.count > std::size(requests.entries)) return queues;

        uint32_t numFamilies{ 0 };
        vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &numFamilies, nullptr);
        if (!numFamilies) return queues;
        std::vector<VkQueueFamilyProperties> families(numFamilies);
        vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &numFamilies, families.data());

        for (unsigned i = 0; i < requests.count; i++) {
            auto const& request = requests.entries[i];
            DEBUG("Vulkan: device %p requested family %u count %u flags %x",
                device, request.family, request.count, request.flags);
            // vkGetDeviceQueue requires an explicitly created, unflagged queue.
            if (request.flags || request.family >= numFamilies || !request.count) continue;
            auto const& family = families[request.family];
            if (!(family.queueFlags & VK_QUEUE_GRAPHICS_BIT) || request.count > family.queueCount) continue;
            for (uint32_t index = 0; index < request.count; index++) {
                VkQueue handle{ VK_NULL_HANDLE };
                vkGetDeviceQueue(device, request.family, index, &handle);
                if (handle) queues.push_back({ handle, request.family, index });
            }
        }
        return queues;
    }

    bool SelectPresentQueue(VkQueue queue)
    {
        if (queue && renderQueue_ == queue) return true;
        if (!renderQueue_ && queue) {
            for (auto const& candidate : graphicsQueues_) {
                if (candidate.handle != queue) continue;
                queueFamily_ = candidate.family;
                renderQueue_ = candidate.handle;
                DEBUG("Vulkan: device %p presenting and drawing on queue %p family %u index %u",
                    device_, queue, queueFamily_, candidate.index);
                return true;
            }
        }
        if (!warnedQueue_) {
            WARN("Vulkan: skipping overlay for presentation on %p (device %p, render queue %p)",
                queue, device_, renderQueue_);
            warnedQueue_ = true;
        }
        return false;
    }

    void BindDevice(VkPhysicalDevice physicalDevice, VkDevice device, GraphicsStartupQueues const& requests)
    {
        std::lock_guard _(globalResourceLock_);
        // Remember a successor created before teardown without replacing the active device.
        auto known = candidates_.Find(device);
        auto owner = known ? static_cast<VkInstance>(known->instance)
            : FindVulkanOwner(candidates_, physicalDevice, vkGetInstanceProcAddr);
        if (!owner || !candidates_.Remember(owner, physicalDevice, device, requests)) return;
        if (!device_) SelectDevice(owner, physicalDevice, device, requests);
    }

    void SelectDevice(VkInstance owner, VkPhysicalDevice physicalDevice, VkDevice device,
        GraphicsStartupQueues const& requests)
    {
        auto createSwapchainKHR = reinterpret_cast<PFN_vkCreateSwapchainKHR>(vkGetDeviceProcAddr(device, "vkCreateSwapchainKHR"));
        auto destroySwapchainKHR = reinterpret_cast<PFN_vkDestroySwapchainKHR>(vkGetDeviceProcAddr(device, "vkDestroySwapchainKHR"));
        auto queuePresentKHR = reinterpret_cast<PFN_vkQueuePresentKHR>(vkGetDeviceProcAddr(device, "vkQueuePresentKHR"));
        if (!createSwapchainKHR || !destroySwapchainKHR || !queuePresentKHR) {
            IMGUI_DEBUG("Skipping Vulkan device without presentation entry points");
            return;
        }

        auto queues = GetGraphicsQueues(physicalDevice, device, requests);
        if (queues.empty()) {
            WARN("Vulkan: no eligible graphics queue for device %p, skipping overlay", device);
            return;
        }

        instance_ = owner;
        graphicsQueues_ = std::move(queues);
        renderQueue_ = VK_NULL_HANDLE;
        physicalDevice_ = physicalDevice;
        device_ = device;
        firstOverlayError_ = VK_SUCCESS;
        firstPresentError_ = VK_SUCCESS;
        warnedTimeout_ = false;
        lostDevice_ = false;

        if (!CreateSwapchainKHRHook_.IsWrapped()) {
            IMGUI_DEBUG("Hooking swapchain and presentation");

            DetourTransactionBegin();
            DetourUpdateThread(GetCurrentThread());
            CreateSwapchainKHRHook_.Wrap(reinterpret_cast<void*>(createSwapchainKHR));
            DestroySwapchainKHRHook_.Wrap(reinterpret_cast<void*>(destroySwapchainKHR));
            QueuePresentKHRHook_.Wrap(reinterpret_cast<void*>(queuePresentKHR));
            DetourTransactionCommit();
        }
    }

    void vkDestroyDeviceHooked(VkDevice device, const VkAllocationCallbacks* pAllocator)
    {
        std::lock_guard _(globalResourceLock_);
        candidates_.Forget(device);
        if (device != device_) return;
        IMGUI_DEBUG("VK device destroyed");

        DestroyUI();
        releaseSwapChain(swapchain_);

        ReleaseRetiredPools();
        textures_ = 0;

        swapChain_ = VK_NULL_HANDLE;
        pendingSwapChain_ = VK_NULL_HANDLE;
        physicalDevice_ = VK_NULL_HANDLE;
        device_ = VK_NULL_HANDLE;
        graphicsQueues_.clear();
        queueFamily_ = 0;
        renderQueue_ = VK_NULL_HANDLE;
    }

    void vkCreateSwapchainKHRHooked(
        VkDevice device,
        const VkSwapchainCreateInfoKHR* pCreateInfo,
        const VkAllocationCallbacks* pAllocator,
        VkSwapchainKHR* pSwapchain,
        VkResult result)
    {
        if (result != VK_SUCCESS || !pCreateInfo || !pSwapchain || !*pSwapchain) return;

        std::lock_guard _(globalResourceLock_);
        if (!candidates_.selected
            && (pCreateInfo->imageExtent.width <= 32 || pCreateInfo->imageExtent.height <= 32)) return;
        // The first suitable chain decides between provisional devices. Keep
        // that choice across resizes until its device is destroyed.
        if (device != device_ && !candidates_.selected
            && (pCreateInfo->imageUsage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)) {
            if (auto entry = candidates_.Find(device)) {
                SelectDevice(static_cast<VkInstance>(entry->instance),
                    static_cast<VkPhysicalDevice>(entry->physical), device, entry->queues);
            }
        }
        if (device != device_) return;
        if (!(pCreateInfo->imageUsage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)) {
            if (pendingSwapChain_ && pCreateInfo->oldSwapchain == pendingSwapChain_) {
                pendingSwapChain_ = VK_NULL_HANDLE;
            }
            return;
        }
        IMGUI_DEBUG("VK swap chain created: %p", *pSwapchain);
        if (swapChain_) {
            // Vulkan allows creating a replacement before the old images are released.
            // Defer setup until the game destroys the old chain. Never retain caller pointers.
            if (pCreateInfo->oldSwapchain && (pCreateInfo->oldSwapchain == swapChain_
                || pCreateInfo->oldSwapchain == pendingSwapChain_)) {
                pendingSwapChain_ = *pSwapchain;
                pendingSwapInfo_.imageExtent = pCreateInfo->imageExtent;
                pendingSwapInfo_.imageFormat = pCreateInfo->imageFormat;
                pendingSwapInfo_.imageArrayLayers = pCreateInfo->imageArrayLayers;
            }
            return;
        }
        candidates_.selected = device;
        swapChain_ = *pSwapchain;
        TrackSwapChain(*pCreateInfo);
    }

    void vkDestroySwapchainKHRHooked(
        VkDevice device,
        VkSwapchainKHR swapchain,
        const VkAllocationCallbacks* pAllocator)
    {
        std::lock_guard _(globalResourceLock_);
        if (device != device_ || !swapchain) return;
        if (swapchain == pendingSwapChain_) {
            pendingSwapChain_ = VK_NULL_HANDLE;
            return;
        }
        if (swapchain != swapChain_) return;

        IMGUI_DEBUG("VK swap chain destroyed");
        DestroyUI();
        releaseSwapChain(swapchain_);

        swapChain_ = pendingSwapChain_;
        pendingSwapChain_ = VK_NULL_HANDLE;
        renderQueue_ = VK_NULL_HANDLE;
        if (swapChain_) TrackSwapChain(pendingSwapInfo_);
    }

    // Only the first presentation tells us which requested queue is in use.
    // Copy scalar fields now, then create the command pool for that queue's family.
    void TrackSwapChain(VkSwapchainCreateInfoKHR const& info)
    {
        activeSwapInfo_.imageExtent = info.imageExtent;
        activeSwapInfo_.imageFormat = info.imageFormat;
        activeSwapInfo_.imageArrayLayers = info.imageArrayLayers;
        swapchain_.width_ = info.imageExtent.width;
        swapchain_.height_ = info.imageExtent.height;
        renderQueue_ = VK_NULL_HANDLE;
        warnedQueue_ = false;
    }

    void releaseSwapChain(SwapchainInfo& swapchain)
    {
        for (auto& image : swapchain.images_) {
            if (image.commandBuffer) vkFreeCommandBuffers(device_, swapchain.commandPool_, 1, &image.commandBuffer);
            vkDestroySemaphore(device_, image.uiDoneSemaphore, nullptr);
            vkDestroyFence(device_, image.fence, nullptr);
            vkDestroyFramebuffer(device_, image.framebuffer, nullptr);
            vkDestroyImageView(device_, image.view, nullptr);
        }

        swapchain.images_.clear();

        if (swapchain.renderPass_ != VK_NULL_HANDLE) {
            vkDestroyRenderPass(device_, swapchain.renderPass_, nullptr);
            swapchain.renderPass_ = VK_NULL_HANDLE;
        }

        if (swapchain.commandPool_ != VK_NULL_HANDLE) {
            vkDestroyCommandPool(device_, swapchain.commandPool_, nullptr);
            swapchain.commandPool_ = VK_NULL_HANDLE;
        }
    }

    void collectSwapChainInfo(const VkSwapchainCreateInfoKHR* pCreateInfo)
    {
        SwapchainInfo& swapInfo = swapchain_;
        // A failed create may leave its output undefined. Only release valid handles.
        auto created = [&](VkResult result, auto& handle, char const* operation) {
            if (CheckOverlayResult(result, operation)) return true;
            handle = VK_NULL_HANDLE;
            releaseSwapChain(swapInfo);
            return false;
        };

        swapInfo.width_ = pCreateInfo->imageExtent.width;
        swapInfo.height_ = pCreateInfo->imageExtent.height;
        IMGUI_DEBUG("Swap chain size: %d x %d", swapInfo.width_, swapInfo.height_);

        {
            VkAttachmentDescription attDesc = {
                0,
                pCreateInfo->imageFormat,
                VK_SAMPLE_COUNT_1_BIT,
                VK_ATTACHMENT_LOAD_OP_LOAD,
                VK_ATTACHMENT_STORE_OP_STORE,
                VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                VK_ATTACHMENT_STORE_OP_DONT_CARE,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            };

            VkAttachmentReference attRef = { 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };

            VkSubpassDescription sub = {
                0,    VK_PIPELINE_BIND_POINT_GRAPHICS,
                0,    NULL,       // inputs
                1,    &attRef,    // color
                NULL,             // resolve
                NULL,             // depth-stencil
                0,    NULL,       // preserve
            };

            VkRenderPassCreateInfo rpinfo = {
                VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
                NULL,
                0,
                1,
                &attDesc,
                1,
                &sub,
                0,
                NULL,    // dependencies
            };

            if (!created(vkCreateRenderPass(device_, &rpinfo, NULL, &swapInfo.renderPass_), swapInfo.renderPass_, "vkCreateRenderPass")) return;
        }

        {
            VkCommandPoolCreateInfo createInfo = {
                VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
                NULL,
                VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
                queueFamily_
            };
            if (!created(vkCreateCommandPool(device_, &createInfo, nullptr, &swapInfo.commandPool_), swapInfo.commandPool_, "vkCreateCommandPool")) return;
        }

        // serialise out the swap chain images
        {
            uint32_t numSwapImages{ 0 };
            if (!CheckOverlayResult(vkGetSwapchainImagesKHR(device_, swapChain_, &numSwapImages, NULL), "vkGetSwapchainImagesKHR")
                || numSwapImages < 2) {
                releaseSwapChain(swapInfo);
                return;
            }

            Array<VkImage> images;
            images.resize(numSwapImages);

            // go through our own function so we assign these images IDs
            if (!CheckOverlayResult(vkGetSwapchainImagesKHR(device_, swapChain_, &numSwapImages, images.data()), "vkGetSwapchainImagesKHR")
                || numSwapImages < 2) {
                releaseSwapChain(swapInfo);
                return;
            }
            swapInfo.images_.resize(numSwapImages);

            for (uint32_t i = 0; i < numSwapImages; i++)
            {
                auto& imInfo = swapInfo.images_[i];

                // memory doesn't exist for genuine WSI created images
                imInfo.image = images[i];

                VkImageSubresourceRange range;
                range.baseMipLevel = range.baseArrayLayer = 0;
                range.levelCount = 1;
                range.layerCount = pCreateInfo->imageArrayLayers;
                range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;

                {
                    VkCommandBufferAllocateInfo allocInfo = {
                        VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
                        NULL,
                        swapchain_.commandPool_,
                        VK_COMMAND_BUFFER_LEVEL_PRIMARY,
                        1
                    };
                    if (!created(vkAllocateCommandBuffers(device_, &allocInfo, &imInfo.commandBuffer), imInfo.commandBuffer, "vkAllocateCommandBuffers")) return;
                }

                {
                    VkFenceCreateInfo fenceInfo = { VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, NULL,
                                                    VK_FENCE_CREATE_SIGNALED_BIT };

                    if (!created(vkCreateFence(device_, &fenceInfo, NULL, &imInfo.fence), imInfo.fence, "vkCreateFence")) return;
                }

                {
                    VkSemaphoreCreateInfo semInfo = { VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };

                    if (!created(vkCreateSemaphore(device_, &semInfo, NULL, &imInfo.uiDoneSemaphore), imInfo.uiDoneSemaphore, "vkCreateSemaphore")) return;
                }

                {
                    VkImageViewCreateInfo info = {
                        VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
                        NULL,
                        0,
                        images[i],
                        VK_IMAGE_VIEW_TYPE_2D,
                        pCreateInfo->imageFormat,
                        {VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY,
                            VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY},
                        {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
                    };

                    if (!created(vkCreateImageView(device_, &info, NULL, &imInfo.view), imInfo.view, "vkCreateImageView")) return;

                    VkFramebufferCreateInfo fbinfo = {
                        VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
                        NULL,
                        0,
                        swapchain_.renderPass_,
                        1,
                        &imInfo.view,
                        (uint32_t)pCreateInfo->imageExtent.width,
                        (uint32_t)pCreateInfo->imageExtent.height,
                        1,
                    };

                    if (!created(vkCreateFramebuffer(device_, &fbinfo, NULL, &imInfo.framebuffer), imInfo.framebuffer, "vkCreateFramebuffer")) return;
                }
            }
        }
    }

    bool CheckOverlayResult(VkResult result, char const* operation)
    {
        if (result == VK_SUCCESS) return true;
        if (result == VK_ERROR_DEVICE_LOST && !lostDevice_) {
            lostDevice_ = true;
            if (firstOverlayError_ != VK_SUCCESS) {
                ERR("Vulkan: VK_ERROR_DEVICE_LOST at %s after overlay error %d (device %p frame %d)",
                    operation, firstOverlayError_, device_, frameNo_);
            }
        }
        if (result < 0 && firstOverlayError_ == VK_SUCCESS) {
            firstOverlayError_ = result;
            ERR("Vulkan: first overlay error %d at %s (device %p queue %p family %u frame %d)",
                result, operation, device_, renderQueue_, queueFamily_, frameNo_);
        } else if (result > 0 && !warnedTimeout_) {
            WARN("Vulkan: %s returned %d, skipping overlay", operation, result);
            warnedTimeout_ = true;
        }
        return false;
    }

    VkSemaphore SubmitOverlay(VkPresentInfoKHR const* pPresentInfo)
    {
        auto& vp = viewports_[drawViewport_].Viewport;
        if (!vp.DrawDataP.Valid || pPresentInfo->pImageIndices[0] >= swapchain_.images_.size()) return VK_NULL_HANDLE;

        auto& image = swapchain_.images_[pPresentInfo->pImageIndices[0]];
        if (!image.fence || !image.uiDoneSemaphore || !image.commandBuffer || !image.framebuffer) return VK_NULL_HANDLE;
        IMGUI_FRAME_DEBUG("vkQueuePresentKHR: Swap chain image #%d (%p)", pPresentInfo->pImageIndices[0], image.image);

        // A timeout leaves the old submission in flight. Never reset its buffer or fence.
        if (image.inFlight) {
            if (!CheckOverlayResult(vkWaitForFences(device_, 1, &image.fence, VK_TRUE, 50000000), "vkWaitForFences")) return VK_NULL_HANDLE;
            image.inFlight = false;
        }

        if (!CheckOverlayResult(vkResetCommandBuffer(image.commandBuffer, 0), "vkResetCommandBuffer")) return VK_NULL_HANDLE;

        VkCommandBufferBeginInfo beginInfo = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL,
                                              VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT };

        if (!CheckOverlayResult(vkBeginCommandBuffer(image.commandBuffer, &beginInfo), "vkBeginCommandBuffer")) return VK_NULL_HANDLE;

        VkImageMemoryBarrier bbBarrier = {
            VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
            NULL,
            0,
            0,
            VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            queueFamily_,
            queueFamily_,
            image.image,
            {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
        };

        bbBarrier.srcAccessMask = VK_ACCESS_ALL_READ_BITS;
        bbBarrier.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

        vkCmdPipelineBarrier(image.commandBuffer, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
            VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0,
            NULL,
            0, NULL,
            1, &bbBarrier);

        VkSubmitInfo submitInfo = { VK_STRUCTURE_TYPE_SUBMIT_INFO };

        // Vulkan requires one stage mask for every semaphore supplied by the game.
        waitStages_.resize(pPresentInfo->waitSemaphoreCount, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
        submitInfo.pWaitDstStageMask = waitStages_.data();
        submitInfo.pWaitSemaphores = pPresentInfo->pWaitSemaphores;
        submitInfo.waitSemaphoreCount = pPresentInfo->waitSemaphoreCount;

        // and signal overlaydone
        submitInfo.pSignalSemaphores = &image.uiDoneSemaphore;
        submitInfo.signalSemaphoreCount = 1;

        {
            VkClearValue clearval = {};
            VkRenderPassBeginInfo rpbegin = {
                VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
                NULL,
                swapchain_.renderPass_,
                image.framebuffer,
                {{
                     0,
                     0,
                 },
                 {swapchain_.width_, swapchain_.height_}},
                1,
                &clearval,
            };
            vkCmdBeginRenderPass(image.commandBuffer, &rpbegin, VK_SUBPASS_CONTENTS_INLINE);
        }

        mirroredTextures_.BeginRender();
        ImGui_ImplVulkan_RenderDrawData(&vp.DrawDataP, image.commandBuffer);

        vkCmdEndRenderPass(image.commandBuffer);

        std::swap(bbBarrier.srcQueueFamilyIndex, bbBarrier.dstQueueFamilyIndex);
        std::swap(bbBarrier.oldLayout, bbBarrier.newLayout);
        bbBarrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        bbBarrier.dstAccessMask = VK_ACCESS_ALL_READ_BITS;

        vkCmdPipelineBarrier(image.commandBuffer, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
            VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0,
            NULL,
            0, NULL,
            1, &bbBarrier);

        if (!CheckOverlayResult(vkEndCommandBuffer(image.commandBuffer), "vkEndCommandBuffer")) return VK_NULL_HANDLE;

        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &image.commandBuffer;
        if (!CheckOverlayResult(vkResetFences(device_, 1, &image.fence), "vkResetFences")) return VK_NULL_HANDLE;
        if (!CheckOverlayResult(vkQueueSubmit(renderQueue_, 1, &submitInfo, image.fence), "vkQueueSubmit")) return VK_NULL_HANDLE;

        // A failed submit signals neither the fence nor the semaphore.
        image.inFlight = true;
        poolSubmitted_ = true;
        return image.uiDoneSemaphore;
    }

    // Called with globalResourceLock_ held, after each present that drew the UI
    void RetireOldPools()
    {
        for (auto it = retiredPools_.begin(); it != retiredPools_.end();) {
            // Count presents only once the drawn frame was built entirely after the rebuild
            if (drawGeneration_ > it->Generation && --it->PresentsLeft <= 0) {
                vkDestroyDescriptorPool(device_, it->Pool, nullptr);
                it = retiredPools_.erase(it);
            } else {
                ++it;
            }
        }
    }

    void ReleaseRetiredPools()
    {
        for (auto const& pool : retiredPools_) {
            vkDestroyDescriptorPool(device_, pool.Pool, nullptr);
        }
        retiredPools_.clear();
    }

    VkResult vkQueuePresentKHRHooked(VkQueuePresentKHRHookType::BaseFuncType* next,
        VkQueue queue, VkPresentInfoKHR const* pPresentInfo)
    {
        auto done = PreparePresent(queue, pPresentInfo);
        // Keep the caller's structure and its wait array untouched.
        auto present = *pPresentInfo;
        if (done) {
            present.pWaitSemaphores = &done;
            present.waitSemaphoreCount = 1;
        }
        auto result = next(queue, done ? &present : pPresentInfo);
        if (result < 0) {
            std::lock_guard _(globalResourceLock_);
            // Multi-chain presents skip drawing, but device loss still applies to
            // every chain in the batch. Other errors may belong to another chain.
            bool applies = false;
            if (swapChain_ && (present.swapchainCount == 1 || result == VK_ERROR_DEVICE_LOST)) {
                for (uint32_t i = 0; i < present.swapchainCount; ++i) {
                    if (present.pSwapchains[i] == swapChain_) {
                        applies = true;
                        break;
                    }
                }
            }
            if (applies) {
                if (result == VK_ERROR_DEVICE_LOST && !lostDevice_) {
                    lostDevice_ = true;
                    if (firstPresentError_ != VK_SUCCESS) {
                        ERR("Vulkan: VK_ERROR_DEVICE_LOST after presentation error %d (device %p frame %d)",
                            firstPresentError_, device_, frameNo_);
                    }
                }
                if (firstPresentError_ == VK_SUCCESS) {
                    firstPresentError_ = result;
                    ERR("Vulkan: first presentation error %d (device %p queue %p frame %d overlay %d)",
                        result, device_, queue, frameNo_, done != VK_NULL_HANDLE);
                }
            }
        }
        return result;
    }

    VkSemaphore PreparePresent(VkQueue queue, VkPresentInfoKHR const* pPresentInfo)
    {
        std::lock_guard _(globalResourceLock_);
        if (pPresentInfo->swapchainCount != 1
            || pPresentInfo->pSwapchains[0] != swapChain_) {
            IMGUI_FRAME_DEBUG("vkQueuePresentKHR: Bad swapchain (%d: %p vs. %p)",
                pPresentInfo->swapchainCount, 
                pPresentInfo->swapchainCount ? pPresentInfo->pSwapchains[0] : nullptr,
                swapChain_);
            frameNo_++;
            return VK_NULL_HANDLE;
        }

        if (!swapChain_ || lostDevice_) return VK_NULL_HANDLE;
        bool first = !renderQueue_;
        if (!SelectPresentQueue(queue)) return VK_NULL_HANDLE;
        if (first) collectSwapChainInfo(&activeSwapInfo_);
        if (!swapchain_.commandPool_ || !swapchain_.renderPass_) return VK_NULL_HANDLE;

        if (!initialized_) {
            IMGUI_DEBUG("vkQueuePresentKHR: Render backend initialized yet");
            frameNo_ = 0;

            if (!uiFrameworkStarted_) {
                ui_.OnRenderBackendInitialized();
                uiFrameworkStarted_ = true;
                IMGUI_DEBUG("vkQueuePresentKHR: uiFrameworkStarted_ = true");

                for (auto i = 0; i < viewports_.size(); i++) {
                    viewports_[i].Viewport = *GImGui->Viewports[0];
                }
            
                GImGui->Viewports[0] = &viewports_[0].Viewport;
            } else {
                ui_.OnRenderBackendInitialized();
                InitializeUI();
            }
        }

        VkSemaphore done{ VK_NULL_HANDLE };
        if (initialized_ && drawViewport_ != -1) {
            done = SubmitOverlay(pPresentInfo);
            if (done) RetireOldPools();
        } else {
            IMGUI_FRAME_DEBUG("vkQueuePresentKHR: Cannot append command buffer - initialized %d, drawViewport %d",
                initialized_ ? 1 : 0, drawViewport_);
        }

        frameNo_++;
        return done;
    }

    IMGUIManager& ui_;
    GraphicsCandidates candidates_{};
    VkInstance instance_{ VK_NULL_HANDLE };
    VkPhysicalDevice physicalDevice_{ VK_NULL_HANDLE };
    VkDevice device_{ VK_NULL_HANDLE };
    std::vector<GraphicsQueue> graphicsQueues_;
    VkSwapchainCreateInfoKHR activeSwapInfo_{};
    bool warnedQueue_{ false };
    bool warnedTimeout_{ false };
    bool lostDevice_{ false };
    VkResult firstOverlayError_{ VK_SUCCESS };
    VkResult firstPresentError_{ VK_SUCCESS };
    uint32_t queueFamily_{ 0 };
    VkQueue renderQueue_{ VK_NULL_HANDLE };
    VkSwapchainKHR swapChain_{ VK_NULL_HANDLE };
    VkSwapchainKHR pendingSwapChain_{ VK_NULL_HANDLE };
    VkSwapchainCreateInfoKHR pendingSwapInfo_{};
    VkDescriptorPool descriptorPool_{ VK_NULL_HANDLE };
    std::array<ViewportInfo, 3> viewports_;
    int32_t drawViewport_{ -1 };
    int32_t curViewport_{ 0 };
    TextureMirrorSet mirroredTextures_;
    int32_t frameNo_{ 0 };
    bool textureLimitWarningShown_{ false };

    bool initialized_{ false };
    bool uiFrameworkStarted_{ false };
    std::mutex globalResourceLock_;

    HashMap<VkImageView, VkDescriptorSet> textureDescriptors_;

    struct RetiredPool
    {
        VkDescriptorPool Pool;
        uint32_t Generation;
        int PresentsLeft;
    };

    // Presents (of frames of a newer generation) to wait before freeing a retired pool:
    // more than the frames the game keeps in flight
    static constexpr int RetiredPoolPresents = 4;
    std::vector<RetiredPool> retiredPools_;
    bool poolSubmitted_{ false };
    std::atomic<uint32_t> textureGeneration_{ 0 };
    uint32_t frameGeneration_{ 0 };
    uint32_t drawGeneration_{ 0 };

    VkCreateInstanceHookType CreateInstanceHook_;
    VkDestroyInstanceHookType DestroyInstanceHook_;
    VkCreateDeviceHookType CreateDeviceHook_;
    VkDestroyDeviceHookType DestroyDeviceHook_;
    VkCreateSwapchainKHRHookType CreateSwapchainKHRHook_;
    VkDestroySwapchainKHRHookType DestroySwapchainKHRHook_;
    VkQueuePresentKHRHookType QueuePresentKHRHook_;

    SwapchainInfo swapchain_;
    std::vector<VkPipelineStageFlags> waitStages_;
    uint32_t textures_{ 0 };
};

END_NS()
