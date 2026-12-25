// The window's images and the depth buffer that goes with them.
#pragma once

#include "gpu.h"

#include <vector>

namespace mist {

class Swapchain {
public:
    explicit Swapchain(Gpu& gpu) : gpu_(gpu) {}
    ~Swapchain() { destroy(); }
    Swapchain(const Swapchain&) = delete;
    Swapchain& operator=(const Swapchain&) = delete;

    bool create(); // false if the window currently has no area
    void destroy();

    // Read-only outside this class.
    VkSwapchainKHR handle = VK_NULL_HANDLE;
    VkExtent2D extent{};
    bool can_capture = false;
    std::vector<VkImage> images;
    std::vector<VkImageView> views;
    std::vector<VkSemaphore> rendered; // one per image: presentation holds on to it
    Image depth;

private:
    Gpu& gpu_;
};

} // namespace mist
