#pragma once
#include "GraphicsStartup.h"
#include <vulkan/vulkan.h>

// Only query the driver when several surface instances overlap. Physical
// device handles belong to an instance, even for the same underlying GPU.
// The caller serializes this lookup with the pre-destroy hooks.
inline VkInstance FindVulkanOwner(GraphicsCandidates const& candidates,
    VkPhysicalDevice physical, PFN_vkGetInstanceProcAddr resolve)
{
    VkInstance single{};
    unsigned count{};
    for (auto i : candidates.instances) {
        if (i) {
            single = static_cast<VkInstance>(i);
            ++count;
        }
    }
    if (count < 2) return single;
    for (auto i : candidates.instances) {
        if (!i) continue;
        auto instance = static_cast<VkInstance>(i);
        auto enumerate = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(
            resolve(instance, "vkEnumeratePhysicalDevices"));
        if (!enumerate) continue;
        VkPhysicalDevice handles[32]{};
        uint32_t size = 32;
        auto result = enumerate(instance, &size, handles);
        if (result != VK_SUCCESS && result != VK_INCOMPLETE) continue;
        for (uint32_t j = 0; j < size; ++j) {
            if (handles[j] == physical) return instance;
        }
    }
    return VK_NULL_HANDLE;
}
