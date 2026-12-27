// NOT ORIGINAL - the system's Vulkan loader opened through volk (vulkan_loader.h).
#include "gpu_vulkan/vulkan_loader.h"

#include <cstdint>
#include <volk.h>
#ifdef __APPLE__
#include <SDL3/SDL_vulkan.h>
#endif

namespace render::vulkan {

bool open_loader()
{
#ifdef __APPLE__
    // SDL can open either the system loader or MoltenVK directly. The surface and the instance must use the same one.
    if (auto proc = SDL_Vulkan_GetVkGetInstanceProcAddr()) {
        auto loader = reinterpret_cast<PFN_vkGetInstanceProcAddr>(proc);
        if (vkGetInstanceProcAddr != loader) {
            volkInitializeCustom(loader);
        }
        return volkGetInstanceVersion() != 0;
    }
#endif
    return volkGetInstanceVersion() != 0 || volkInitialize() == VK_SUCCESS;
}

uint32_t loader_version()
{
    return volkGetInstanceVersion();
}

} // namespace render::vulkan
