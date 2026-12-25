// The Vulkan device and the few helpers every render pass needs.
#pragma once

#include <mist/components.h>

#include <SDL3/SDL.h>
#include <volk.h>
#include <vk_mem_alloc.h>

#include <functional>
#include <string>

namespace mist {

inline constexpr int kFramesInFlight = 2;

// Throws if a Vulkan call failed.
void check(VkResult result, const char* what);

void barrier(VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect, VkImageLayout from, VkImageLayout to,
             VkPipelineStageFlags2 src_stage, VkAccessFlags2 src_access, VkPipelineStageFlags2 dst_stage,
             VkAccessFlags2 dst_access);

struct Buffer {
    VkBuffer handle = VK_NULL_HANDLE;
    VmaAllocation allocation = nullptr;
    void* mapped = nullptr;
    VkDeviceSize size = 0;
};

struct Image {
    VkImage handle = VK_NULL_HANDLE;
    VmaAllocation allocation = nullptr;
    VkImageView view = VK_NULL_HANDLE;
};

class Gpu {
public:
    // `wanted` picks the first device whose name contains it; empty means automatic.
    Gpu(SDL_Window* window, const std::string& wanted);
    ~Gpu();
    Gpu(const Gpu&) = delete;
    Gpu& operator=(const Gpu&) = delete;

    void create_surface();
    void destroy_surface();

    // Always mapped. Flush after writing, invalidate before reading.
    Buffer create_buffer(VkDeviceSize size, VkBufferUsageFlags usage, bool readback = false);
    // Holds `data` in the GPU's own memory. Not mapped.
    Buffer create_static_buffer(const void* data, VkDeviceSize size, VkBufferUsageFlags usage);
    // `transient` images live only within one render pass. `swizzle` is what shaders see.
    Image create_image(VkExtent2D extent, VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect,
                       bool transient, VkComponentMapping swizzle = {});
    void destroy(Buffer& buffer);
    void destroy(Image& image);

    // Records and runs commands, and waits for them. For loading, not for every frame.
    void run_now(const std::function<void(VkCommandBuffer)>& record);

    // Read-only outside this class.
    SDL_Window* window = nullptr;
    VkInstance instance = VK_NULL_HANDLE;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkPhysicalDevice physical = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    uint32_t queue_family = 0;
    VkQueue queue = VK_NULL_HANDLE;
    VmaAllocator allocator = nullptr;
    VkSurfaceFormatKHR surface_format{};
    VkFormat depth_format = VK_FORMAT_UNDEFINED;

private:
    void create_instance();
    void pick_device(const std::string& wanted);
    void create_device();

    VkDebugUtilsMessengerEXT messenger_ = VK_NULL_HANDLE;
};

} // namespace mist
