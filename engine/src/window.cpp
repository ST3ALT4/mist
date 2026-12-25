#include "window.h"

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_vulkan.h>

#include <stdexcept>
#include <string>

namespace mist {

PFN_vkGetInstanceProcAddr vulkan_loader() {
    return reinterpret_cast<PFN_vkGetInstanceProcAddr>(SDL_Vulkan_GetVkGetInstanceProcAddr());
}

std::vector<const char*> window_extensions() {
    uint32_t count = 0;
    const char* const* names = SDL_Vulkan_GetInstanceExtensions(&count);
    return {names, names + count};
}

VkSurfaceKHR create_surface(SDL_Window* window, VkInstance instance) {
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    if (!SDL_Vulkan_CreateSurface(window, instance, nullptr, &surface))
        throw std::runtime_error(std::string("cannot draw to the window: ") + SDL_GetError());
    return surface;
}

glm::ivec2 size_in_pixels(SDL_Window* window) {
    glm::ivec2 size(0);
    SDL_GetWindowSizeInPixels(window, &size.x, &size.y);
    return size;
}

} // namespace mist
