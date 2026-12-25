#include "swapchain.h"

#include "window.h"

#include <algorithm>

namespace mist {

bool Swapchain::create() {
    VkSurfaceCapabilitiesKHR caps;
    check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu_.physical, gpu_.surface, &caps), "surface capabilities");

    VkExtent2D size = caps.currentExtent;
    if (size.width == UINT32_MAX) { // the surface takes its size from us, e.g. on Wayland
        const glm::ivec2 window = size_in_pixels(gpu_.window);
        size.width = std::clamp(uint32_t(window.x), caps.minImageExtent.width, caps.maxImageExtent.width);
        size.height = std::clamp(uint32_t(window.y), caps.minImageExtent.height, caps.maxImageExtent.height);
    }
    if (size.width == 0 || size.height == 0) return false;

    uint32_t image_count = std::max(3u, caps.minImageCount);
    if (caps.maxImageCount) image_count = std::min(image_count, caps.maxImageCount);
    can_capture = caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT;

    VkCompositeAlphaFlagBitsKHR alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    if (!(caps.supportedCompositeAlpha & alpha)) alpha = VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;

    VkSwapchainCreateInfoKHR info{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    info.surface = gpu_.surface;
    info.minImageCount = image_count;
    info.imageFormat = gpu_.surface_format.format;
    info.imageColorSpace = gpu_.surface_format.colorSpace;
    info.imageExtent = size;
    info.imageArrayLayers = 1;
    info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | (can_capture ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0);
    // Identity lets the phone's compositor rotate the image. Rotating it here
    // instead saves some power; worth doing once there is a device to measure.
    info.preTransform = (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR)
                            ? VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR
                            : caps.currentTransform;
    info.compositeAlpha = alpha;
    info.presentMode = VK_PRESENT_MODE_FIFO_KHR; // vsync; always available
    info.clipped = VK_TRUE;
    check(vkCreateSwapchainKHR(gpu_.device, &info, nullptr, &handle), "vkCreateSwapchainKHR");
    extent = size;

    uint32_t n = 0;
    check(vkGetSwapchainImagesKHR(gpu_.device, handle, &n, nullptr), "vkGetSwapchainImagesKHR");
    images.resize(n);
    check(vkGetSwapchainImagesKHR(gpu_.device, handle, &n, images.data()), "vkGetSwapchainImagesKHR");
    for (VkImage image : images) {
        VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        view.image = image;
        view.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view.format = gpu_.surface_format.format;
        view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        check(vkCreateImageView(gpu_.device, &view, nullptr, &views.emplace_back()), "vkCreateImageView");
        VkSemaphoreCreateInfo sem{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        check(vkCreateSemaphore(gpu_.device, &sem, nullptr, &rendered.emplace_back()), "vkCreateSemaphore");
    }
    depth = gpu_.create_image(extent, gpu_.depth_format, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                              VK_IMAGE_ASPECT_DEPTH_BIT, true);
    return true;
}

void Swapchain::destroy() {
    if (!handle) return;
    vkDeviceWaitIdle(gpu_.device);
    gpu_.destroy(depth);
    for (VkImageView v : views) vkDestroyImageView(gpu_.device, v, nullptr);
    for (VkSemaphore s : rendered) vkDestroySemaphore(gpu_.device, s, nullptr);
    views.clear();
    rendered.clear();
    images.clear();
    vkDestroySwapchainKHR(gpu_.device, handle, nullptr);
    handle = VK_NULL_HANDLE;
}

} // namespace mist
