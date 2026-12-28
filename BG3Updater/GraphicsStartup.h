#pragma once

#include <cstddef>
#include <cstring>
#include <type_traits>

// Compute-only Vulkan users can share the process with the game. A loader
// trampoline alone does not establish that the caller enabled an extension.
template <class CreateInfo>
inline bool GraphicsExtensionEnabled(CreateInfo const* info, char const* name)
{
    if (!info || !info->ppEnabledExtensionNames) return false;
    for (unsigned i = 0; i < info->enabledExtensionCount; ++i) {
        auto ext = info->ppEnabledExtensionNames[i];
        if (ext && std::strcmp(ext, name) == 0) return true;
    }
    return false;
}

struct GraphicsQueueRequest
{
    unsigned family{}, count{}, flags{};
};

// The device creation arrays belong to the caller. Keep only the values needed
// to select a requested graphics queue, never a pointer into VkDeviceCreateInfo.
struct GraphicsStartupQueues
{
    static constexpr unsigned Capacity = 32;
    unsigned count{};
    GraphicsQueueRequest entries[Capacity]{};

    template <class CreateInfo>
    void Capture(CreateInfo const* info)
    {
        *this = {};
        if (!info || !info->pQueueCreateInfos || info->queueCreateInfoCount > Capacity) return;
        count = info->queueCreateInfoCount;
        for (unsigned i = 0; i < count; ++i) {
            auto const& request = info->pQueueCreateInfos[i];
            entries[i] = { request.queueFamilyIndex, request.queueCount, request.flags };
        }
    }
};

// Startup-only state. Keep the legacy prefix unchanged for older binaries.
// Vulkan handles are borrowed. A DXGI reference is transferred to the caller.
struct GraphicsStartupState
{
    void* instance{};
    void* physical{};
    void* device{};
    void* chain{};
    unsigned width{}, height{}, format{}, layers{};
    void* dxgiChain{};
    void* dxgiFactory{};
    GraphicsStartupQueues queues{};
};

inline constexpr size_t GraphicsStartupLegacySize = offsetof(GraphicsStartupState, queues);
static_assert(std::is_standard_layout_v<GraphicsStartupState> && std::is_trivially_copyable_v<GraphicsStartupState>);
static_assert(GraphicsStartupLegacySize == 6 * sizeof(void*) + 4 * sizeof(unsigned));

inline GraphicsStartupState TakeGraphicsStartupState()
{
    GraphicsStartupState state{};
    auto loader = GetModuleHandleW(L"DWrite.dll");
    if (loader) {
        using TakeProc = void(GraphicsStartupState*, size_t);
        auto take = reinterpret_cast<TakeProc*>(GetProcAddress(loader, "SEUpdaterTakeGraphicsStartup"));
        if (take) {
            // Older loaders reject unknown sizes without consuming their state.
            state.queues.count = GraphicsStartupQueues::Capacity + 1;
            take(&state, sizeof(state));
            if (state.queues.count > GraphicsStartupQueues::Capacity) {
                state = {};
                take(&state, GraphicsStartupLegacySize);
            }
        }
    }
    return state;
}
