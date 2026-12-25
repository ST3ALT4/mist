// What Vulkan needs to know about the window.
#pragma once

#include <mist/components.h>

#include <volk.h>

#include <vector>

struct SDL_Window;

namespace mist {

PFN_vkGetInstanceProcAddr vulkan_loader();
std::vector<const char*> window_extensions();
VkSurfaceKHR create_surface(SDL_Window* window, VkInstance instance);
glm::ivec2 size_in_pixels(SDL_Window* window);

} // namespace mist
