#include "gpu.h"

#include <SDL3/SDL_vulkan.h>

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace mist {

void check(VkResult result, const char* what) {
    if (result < 0) throw std::runtime_error(std::string(what) + " failed: VkResult " + std::to_string(result));
}

static VKAPI_ATTR VkBool32 VKAPI_CALL on_message(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                          VkDebugUtilsMessageTypeFlagsEXT,
                                          const VkDebugUtilsMessengerCallbackDataEXT* data, void*) {
    const bool error = severity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    SDL_LogMessage(SDL_LOG_CATEGORY_RENDER, error ? SDL_LOG_PRIORITY_ERROR : SDL_LOG_PRIORITY_WARN, "%s",
                   data->pMessage);
    return VK_FALSE;
}

void barrier(VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect, VkImageLayout from, VkImageLayout to,
             VkPipelineStageFlags2 src_stage, VkAccessFlags2 src_access, VkPipelineStageFlags2 dst_stage,
             VkAccessFlags2 dst_access) {
    VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    b.srcStageMask = src_stage;
    b.srcAccessMask = src_access;
    b.dstStageMask = dst_stage;
    b.dstAccessMask = dst_access;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = {aspect, 0, 1, 0, 1};
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.imageMemoryBarrierCount = 1;
    dep.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &dep);
}

// If the constructor throws, the process is about to exit, so cleaning up a
// half-built device is left to the driver.
Gpu::Gpu(SDL_Window* window, const std::string& wanted) : window(window) {
    create_instance();
    create_surface();
    pick_device(wanted);
    create_device();
}

Gpu::~Gpu() {
    destroy_surface();
    vmaDestroyAllocator(allocator);
    vkDestroyDevice(device, nullptr);
    if (messenger_) vkDestroyDebugUtilsMessengerEXT(instance, messenger_, nullptr);
    vkDestroyInstance(instance, nullptr);
}

void Gpu::create_instance() {
    volkInitializeCustom(reinterpret_cast<PFN_vkGetInstanceProcAddr>(SDL_Vulkan_GetVkGetInstanceProcAddr()));

    uint32_t count = 0;
    const char* const* wanted = SDL_Vulkan_GetInstanceExtensions(&count);
    std::vector<const char*> extensions(wanted, wanted + count);
    std::vector<const char*> layers;

    VkDebugUtilsMessengerCreateInfoEXT debug{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
    debug.messageSeverity =
        VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    debug.messageType =
        VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    debug.pfnUserCallback = on_message;

#ifdef MIST_VALIDATION
    constexpr const char* kLayer = "VK_LAYER_KHRONOS_validation";
    uint32_t n = 0;
    vkEnumerateInstanceLayerProperties(&n, nullptr);
    std::vector<VkLayerProperties> available(n);
    vkEnumerateInstanceLayerProperties(&n, available.data());
    if (std::any_of(available.begin(), available.end(),
                    [&](const auto& l) { return std::strcmp(l.layerName, kLayer) == 0; })) {
        layers.push_back(kLayer);
        extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    } else {
        SDL_Log("Vulkan validation layers are not installed; API misuse will go unreported");
    }
#endif

    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pEngineName = "mist";
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    info.pNext = layers.empty() ? nullptr : &debug;
    info.pApplicationInfo = &app;
    info.enabledLayerCount = uint32_t(layers.size());
    info.ppEnabledLayerNames = layers.data();
    info.enabledExtensionCount = uint32_t(extensions.size());
    info.ppEnabledExtensionNames = extensions.data();
    check(vkCreateInstance(&info, nullptr, &instance), "vkCreateInstance");
    volkLoadInstance(instance);
    if (!layers.empty())
        check(vkCreateDebugUtilsMessengerEXT(instance, &debug, nullptr, &messenger_), "debug messenger");
}

void Gpu::create_surface() {
    if (!SDL_Vulkan_CreateSurface(window, instance, nullptr, &surface))
        throw std::runtime_error(std::string("SDL_Vulkan_CreateSurface: ") + SDL_GetError());
}

void Gpu::destroy_surface() {
    if (surface) vkDestroySurfaceKHR(instance, surface, nullptr);
    surface = VK_NULL_HANDLE;
}

void Gpu::pick_device(const std::string& wanted) {
    uint32_t n = 0;
    check(vkEnumeratePhysicalDevices(instance, &n, nullptr), "vkEnumeratePhysicalDevices");
    std::vector<VkPhysicalDevice> gpus(n);
    check(vkEnumeratePhysicalDevices(instance, &n, gpus.data()), "vkEnumeratePhysicalDevices");

    int best = -1;
    std::string rejected;
    for (VkPhysicalDevice gpu : gpus) {
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(gpu, &props);
        auto reject = [&](const char* why) { rejected += std::string("\n  ") + props.deviceName + ": " + why; };

        if (!wanted.empty() && !SDL_strcasestr(props.deviceName, wanted.c_str())) {
            reject("does not match --gpu");
            continue;
        }
        if (props.apiVersion < VK_API_VERSION_1_3) {
            reject("no Vulkan 1.3");
            continue;
        }
        uint32_t families = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(gpu, &families, nullptr);
        std::vector<VkQueueFamilyProperties> family_props(families);
        vkGetPhysicalDeviceQueueFamilyProperties(gpu, &families, family_props.data());
        uint32_t family = families;
        for (uint32_t i = 0; i < families && family == families; ++i) {
            VkBool32 present = VK_FALSE;
            vkGetPhysicalDeviceSurfaceSupportKHR(gpu, i, surface, &present);
            if (present && (family_props[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) family = i;
        }
        if (family == families) {
            reject("cannot draw to this window");
            continue;
        }
        const int score = props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU     ? 2
                          : props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 1
                                                                                       : 0;
        if (score > best) {
            best = score;
            physical = gpu;
            queue_family = family;
        }
    }
    if (!physical) throw std::runtime_error("no usable GPU" + rejected);

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(physical, &props);
    SDL_Log("GPU: %s", props.deviceName);

    n = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &n, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(n);
    vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &n, formats.data());
    for (const VkSurfaceFormatKHR& f : formats) {
        if ((f.format == VK_FORMAT_B8G8R8A8_SRGB || f.format == VK_FORMAT_R8G8B8A8_SRGB) &&
            f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
            surface_format = f;
            break;
        }
    }
    if (surface_format.format == VK_FORMAT_UNDEFINED) throw std::runtime_error("no 8-bit sRGB surface format");

    // The spec guarantees at least one of these.
    VkFormatProperties depth;
    vkGetPhysicalDeviceFormatProperties(physical, VK_FORMAT_D32_SFLOAT, &depth);
    depth_format = (depth.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)
                        ? VK_FORMAT_D32_SFLOAT
                        : VK_FORMAT_X8_D24_UNORM_PACK32;
}

void Gpu::create_device() {
    const float priority = 1.0f;
    VkDeviceQueueCreateInfo queue_info{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    queue_info.queueFamilyIndex = queue_family;
    queue_info.queueCount = 1;
    queue_info.pQueuePriorities = &priority;

    // Every Vulkan 1.3 device must support these three.
    VkPhysicalDeviceVulkan13Features features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    features.dynamicRendering = VK_TRUE;
    features.synchronization2 = VK_TRUE;
    features.shaderDemoteToHelperInvocation = VK_TRUE; // Slang may compile `discard` to this

    const char* extensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    VkDeviceCreateInfo info{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    info.pNext = &features;
    info.queueCreateInfoCount = 1;
    info.pQueueCreateInfos = &queue_info;
    info.enabledExtensionCount = 1;
    info.ppEnabledExtensionNames = extensions;
    check(vkCreateDevice(physical, &info, nullptr, &device), "vkCreateDevice");
    volkLoadDevice(device);
    vkGetDeviceQueue(device, queue_family, 0, &queue);

    VmaVulkanFunctions functions{};
    functions.vkGetInstanceProcAddr = vkGetInstanceProcAddr;
    functions.vkGetDeviceProcAddr = vkGetDeviceProcAddr;
    VmaAllocatorCreateInfo alloc{};
    alloc.physicalDevice = physical;
    alloc.device = device;
    alloc.instance = instance;
    alloc.pVulkanFunctions = &functions;
    alloc.vulkanApiVersion = VK_API_VERSION_1_3;
    check(vmaCreateAllocator(&alloc, &allocator), "vmaCreateAllocator");
}

Buffer Gpu::create_buffer(VkDeviceSize size, VkBufferUsageFlags usage, bool readback) {
    VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size = size;
    info.usage = usage;
    VmaAllocationCreateInfo alloc{};
    alloc.usage = VMA_MEMORY_USAGE_AUTO;
    alloc.flags = VMA_ALLOCATION_CREATE_MAPPED_BIT |
                  (readback ? VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT
                            : VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT);
    Buffer buffer;
    VmaAllocationInfo result;
    check(vmaCreateBuffer(allocator, &info, &alloc, &buffer.handle, &buffer.allocation, &result), "buffer creation");
    buffer.mapped = result.pMappedData;
    buffer.size = size;
    return buffer;
}

Buffer Gpu::create_static_buffer(const void* data, VkDeviceSize size, VkBufferUsageFlags usage) {
    VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size = size;
    info.usage = usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    VmaAllocationCreateInfo alloc{};
    alloc.usage = VMA_MEMORY_USAGE_AUTO;
    Buffer buffer;
    check(vmaCreateBuffer(allocator, &info, &alloc, &buffer.handle, &buffer.allocation, nullptr), "buffer creation");
    buffer.size = size;

    Buffer staging = create_buffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    std::memcpy(staging.mapped, data, size);
    check(vmaFlushAllocation(allocator, staging.allocation, 0, size), "flush");
    run_now([&](VkCommandBuffer cmd) {
        const VkBufferCopy copy{0, 0, size};
        vkCmdCopyBuffer(cmd, staging.handle, buffer.handle, 1, &copy);
        VkMemoryBarrier2 to_draw{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        to_draw.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        to_draw.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        to_draw.dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT;
        to_draw.dstAccessMask = VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_2_INDEX_READ_BIT;
        VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dep.memoryBarrierCount = 1;
        dep.pMemoryBarriers = &to_draw;
        vkCmdPipelineBarrier2(cmd, &dep);
    });
    destroy(staging);
    return buffer;
}

Image Gpu::create_image(VkExtent2D extent, VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect,
                        bool transient, VkComponentMapping swizzle) {
    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = format;
    info.extent = {extent.width, extent.height, 1};
    info.mipLevels = info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = usage | (transient ? VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT : 0);
    VmaAllocationCreateInfo alloc{};
    alloc.usage = VMA_MEMORY_USAGE_AUTO;
    // On tile-based (mobile) GPUs a transient image never needs real memory.
    if (transient) alloc.preferredFlags = VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT;
    Image image;
    check(vmaCreateImage(allocator, &info, &alloc, &image.handle, &image.allocation, nullptr), "image creation");

    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image = image.handle;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = format;
    view.components = swizzle;
    view.subresourceRange = {aspect, 0, 1, 0, 1};
    check(vkCreateImageView(device, &view, nullptr, &image.view), "vkCreateImageView");
    return image;
}

void Gpu::destroy(Buffer& b) {
    if (b.handle) vmaDestroyBuffer(allocator, b.handle, b.allocation);
    b = {};
}

void Gpu::destroy(Image& i) {
    if (i.view) vkDestroyImageView(device, i.view, nullptr);
    if (i.handle) vmaDestroyImage(allocator, i.handle, i.allocation);
    i = {};
}

void Gpu::run_now(const std::function<void(VkCommandBuffer)>& record) {
    VkCommandPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pool_info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    pool_info.queueFamilyIndex = queue_family;
    VkCommandPool pool;
    check(vkCreateCommandPool(device, &pool_info, nullptr, &pool), "vkCreateCommandPool");
    VkCommandBufferAllocateInfo cmd_info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cmd_info.commandPool = pool;
    cmd_info.commandBufferCount = 1;
    VkCommandBuffer cmd;
    check(vkAllocateCommandBuffers(device, &cmd_info, &cmd), "vkAllocateCommandBuffers");
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    check(vkBeginCommandBuffer(cmd, &begin), "vkBeginCommandBuffer");
    record(cmd);
    check(vkEndCommandBuffer(cmd), "vkEndCommandBuffer");
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    check(vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE), "vkQueueSubmit");
    check(vkQueueWaitIdle(queue), "vkQueueWaitIdle");
    vkDestroyCommandPool(device, pool, nullptr);
}

} // namespace mist
