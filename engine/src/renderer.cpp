#include "renderer.h"

#include <SDL3/SDL_vulkan.h>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <stdexcept>

#include <glm/gtc/packing.hpp>

#include "sprite.spv.h"

namespace eng {
namespace {

void check(VkResult result, const char* what) {
    if (result < 0) throw std::runtime_error(std::string(what) + " failed: VkResult " + std::to_string(result));
}

VKAPI_ATTR VkBool32 VKAPI_CALL on_message(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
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

} // namespace

Renderer::Renderer(SDL_Window* window, vec3 clear_color, const std::string& gpu)
    : window_(window), clear_color_(clear_color) {
    create_instance();
    create_surface();
    pick_gpu(gpu);
    create_device();
    create_frames();
    create_pipelines();
    create_swapchain();

    const uint8_t white[4] = {255, 255, 255, 255};
    create_texture(1, 1, white, Filter::Nearest); // id 0, the default Texture
}

// If the constructor throws, the process is about to exit, so cleaning up a
// half-built device is left to the driver.
Renderer::~Renderer() {
    vkDeviceWaitIdle(device_);
    destroy_surface();
    for (GpuTexture& t : textures_) destroy(t.image);
    for (Frame& f : frames_) {
        destroy(f.instances);
        vkDestroyCommandPool(device_, f.pool, nullptr);
        vkDestroyFence(device_, f.done, nullptr);
        vkDestroySemaphore(device_, f.acquired, nullptr);
    }
    vkDestroyPipeline(device_, cutout_, nullptr);
    vkDestroyPipeline(device_, blend_, nullptr);
    vkDestroyPipelineLayout(device_, pipeline_layout_, nullptr);
    for (VkDescriptorPool pool : descriptor_pools_) vkDestroyDescriptorPool(device_, pool, nullptr);
    vkDestroyDescriptorSetLayout(device_, set_layout_, nullptr);
    for (VkSampler s : samplers_) vkDestroySampler(device_, s, nullptr);
    vmaDestroyAllocator(allocator_);
    vkDestroyDevice(device_, nullptr);
    if (messenger_) vkDestroyDebugUtilsMessengerEXT(instance_, messenger_, nullptr);
    vkDestroyInstance(instance_, nullptr);
}

// ---------------------------------------------------------------- device setup

void Renderer::create_instance() {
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

#ifdef ENG_VALIDATION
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
    app.pEngineName = "eng";
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    info.pNext = layers.empty() ? nullptr : &debug;
    info.pApplicationInfo = &app;
    info.enabledLayerCount = uint32_t(layers.size());
    info.ppEnabledLayerNames = layers.data();
    info.enabledExtensionCount = uint32_t(extensions.size());
    info.ppEnabledExtensionNames = extensions.data();
    check(vkCreateInstance(&info, nullptr, &instance_), "vkCreateInstance");
    volkLoadInstance(instance_);
    if (!layers.empty())
        check(vkCreateDebugUtilsMessengerEXT(instance_, &debug, nullptr, &messenger_), "debug messenger");
}

void Renderer::create_surface() {
    if (!SDL_Vulkan_CreateSurface(window_, instance_, nullptr, &surface_))
        throw std::runtime_error(std::string("SDL_Vulkan_CreateSurface: ") + SDL_GetError());
}

void Renderer::pick_gpu(const std::string& wanted) {
    uint32_t n = 0;
    check(vkEnumeratePhysicalDevices(instance_, &n, nullptr), "vkEnumeratePhysicalDevices");
    std::vector<VkPhysicalDevice> gpus(n);
    check(vkEnumeratePhysicalDevices(instance_, &n, gpus.data()), "vkEnumeratePhysicalDevices");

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
            vkGetPhysicalDeviceSurfaceSupportKHR(gpu, i, surface_, &present);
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
            gpu_ = gpu;
            queue_family_ = family;
        }
    }
    if (!gpu_) throw std::runtime_error("no usable GPU" + rejected);

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(gpu_, &props);
    SDL_Log("GPU: %s", props.deviceName);

    n = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(gpu_, surface_, &n, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(n);
    vkGetPhysicalDeviceSurfaceFormatsKHR(gpu_, surface_, &n, formats.data());
    for (const VkSurfaceFormatKHR& f : formats) {
        if ((f.format == VK_FORMAT_B8G8R8A8_SRGB || f.format == VK_FORMAT_R8G8B8A8_SRGB) &&
            f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
            surface_format_ = f;
            break;
        }
    }
    if (surface_format_.format == VK_FORMAT_UNDEFINED) throw std::runtime_error("no 8-bit sRGB surface format");

    // The spec guarantees at least one of these.
    VkFormatProperties depth;
    vkGetPhysicalDeviceFormatProperties(gpu_, VK_FORMAT_D32_SFLOAT, &depth);
    depth_format_ = (depth.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)
                        ? VK_FORMAT_D32_SFLOAT
                        : VK_FORMAT_X8_D24_UNORM_PACK32;
}

void Renderer::create_device() {
    const float priority = 1.0f;
    VkDeviceQueueCreateInfo queue{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    queue.queueFamilyIndex = queue_family_;
    queue.queueCount = 1;
    queue.pQueuePriorities = &priority;

    // Every Vulkan 1.3 device must support these three.
    VkPhysicalDeviceVulkan13Features features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    features.dynamicRendering = VK_TRUE;
    features.synchronization2 = VK_TRUE;
    features.shaderDemoteToHelperInvocation = VK_TRUE; // Slang may compile `discard` to this

    const char* extensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    VkDeviceCreateInfo info{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    info.pNext = &features;
    info.queueCreateInfoCount = 1;
    info.pQueueCreateInfos = &queue;
    info.enabledExtensionCount = 1;
    info.ppEnabledExtensionNames = extensions;
    check(vkCreateDevice(gpu_, &info, nullptr, &device_), "vkCreateDevice");
    volkLoadDevice(device_);
    vkGetDeviceQueue(device_, queue_family_, 0, &queue_);

    VmaVulkanFunctions functions{};
    functions.vkGetInstanceProcAddr = vkGetInstanceProcAddr;
    functions.vkGetDeviceProcAddr = vkGetDeviceProcAddr;
    VmaAllocatorCreateInfo alloc{};
    alloc.physicalDevice = gpu_;
    alloc.device = device_;
    alloc.instance = instance_;
    alloc.pVulkanFunctions = &functions;
    alloc.vulkanApiVersion = VK_API_VERSION_1_3;
    check(vmaCreateAllocator(&alloc, &allocator_), "vmaCreateAllocator");
}

void Renderer::create_frames() {
    for (Frame& f : frames_) {
        VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pool.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        pool.queueFamilyIndex = queue_family_;
        check(vkCreateCommandPool(device_, &pool, nullptr, &f.pool), "vkCreateCommandPool");
        VkCommandBufferAllocateInfo cmd{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        cmd.commandPool = f.pool;
        cmd.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cmd.commandBufferCount = 1;
        check(vkAllocateCommandBuffers(device_, &cmd, &f.cmd), "vkAllocateCommandBuffers");
        VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fence.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        check(vkCreateFence(device_, &fence, nullptr, &f.done), "vkCreateFence");
        VkSemaphoreCreateInfo sem{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        check(vkCreateSemaphore(device_, &sem, nullptr, &f.acquired), "vkCreateSemaphore");
    }
}

void Renderer::create_pipelines() {
    for (int i = 0; i < 2; ++i) {
        const VkFilter filter = Filter(i) == Filter::Nearest ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
        VkSamplerCreateInfo info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        info.magFilter = info.minFilter = filter;
        info.addressModeU = info.addressModeV = info.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        check(vkCreateSampler(device_, &info, nullptr, &samplers_[i]), "vkCreateSampler");
    }

    VkDescriptorSetLayoutBinding binding{};
    binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    binding.descriptorCount = 1;
    binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo set{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    set.bindingCount = 1;
    set.pBindings = &binding;
    check(vkCreateDescriptorSetLayout(device_, &set, nullptr, &set_layout_), "vkCreateDescriptorSetLayout");

    const VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(mat4)};
    VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layout.setLayoutCount = 1;
    layout.pSetLayouts = &set_layout_;
    layout.pushConstantRangeCount = 1;
    layout.pPushConstantRanges = &push;
    check(vkCreatePipelineLayout(device_, &layout, nullptr, &pipeline_layout_), "vkCreatePipelineLayout");

    VkShaderModuleCreateInfo module_info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    module_info.codeSize = sizeof(sprite_spv);
    module_info.pCode = reinterpret_cast<const uint32_t*>(sprite_spv);
    VkShaderModule module;
    check(vkCreateShaderModule(device_, &module_info, nullptr, &module), "vkCreateShaderModule");
    cutout_ = create_pipeline(module, "fs_cutout", false);
    blend_ = create_pipeline(module, "fs_blend", true);
    vkDestroyShaderModule(device_, module, nullptr);
}

VkPipeline Renderer::create_pipeline(VkShaderModule module, const char* fragment_entry, bool blend) {
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[0].module = stages[1].module = module;
    stages[0].pName = "vs_main";
    stages[1].pName = fragment_entry;

    const VkVertexInputBindingDescription binding{0, sizeof(Instance), VK_VERTEX_INPUT_RATE_INSTANCE};
    const VkVertexInputAttributeDescription attributes[] = {
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Instance, origin)},
        {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Instance, right)},
        {2, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Instance, up)},
        {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Instance, uv)},
        {4, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Instance, color)},
    };
    VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    input.vertexBindingDescriptionCount = 1;
    input.pVertexBindingDescriptions = &binding;
    input.vertexAttributeDescriptionCount = uint32_t(std::size(attributes));
    input.pVertexAttributeDescriptions = attributes;

    VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
    VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    viewport.viewportCount = viewport.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    raster.cullMode = VK_CULL_MODE_NONE;
    raster.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo samples{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    depth.depthTestEnable = VK_TRUE;
    depth.depthWriteEnable = !blend;
    depth.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;

    VkPipelineColorBlendAttachmentState target{};
    target.blendEnable = blend;
    target.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    target.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    // Keeps the window itself opaque.
    target.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    target.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    target.colorWriteMask = 0xF;
    VkPipelineColorBlendStateCreateInfo blending{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    blending.attachmentCount = 1;
    blending.pAttachments = &target;

    const VkDynamicState states[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = states;

    VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachmentFormats = &surface_format_.format;
    rendering.depthAttachmentFormat = depth_format_;

    VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    info.pNext = &rendering;
    info.stageCount = 2;
    info.pStages = stages;
    info.pVertexInputState = &input;
    info.pInputAssemblyState = &assembly;
    info.pViewportState = &viewport;
    info.pRasterizationState = &raster;
    info.pMultisampleState = &samples;
    info.pDepthStencilState = &depth;
    info.pColorBlendState = &blending;
    info.pDynamicState = &dynamic;
    info.layout = pipeline_layout_;
    VkPipeline pipeline;
    check(vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline), "pipeline creation");
    return pipeline;
}

// ------------------------------------------------------- swapchain and lifecycle

bool Renderer::create_swapchain() {
    VkSurfaceCapabilitiesKHR caps;
    check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu_, surface_, &caps), "surface capabilities");

    VkExtent2D extent = caps.currentExtent;
    if (extent.width == UINT32_MAX) { // the surface takes its size from us, e.g. on Wayland
        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(window_, &w, &h);
        extent.width = std::clamp(uint32_t(w), caps.minImageExtent.width, caps.maxImageExtent.width);
        extent.height = std::clamp(uint32_t(h), caps.minImageExtent.height, caps.maxImageExtent.height);
    }
    swapchain_stale_ = true;
    if (extent.width == 0 || extent.height == 0) return false;

    uint32_t image_count = std::max(3u, caps.minImageCount);
    if (caps.maxImageCount) image_count = std::min(image_count, caps.maxImageCount);
    can_capture_ = caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT;

    VkCompositeAlphaFlagBitsKHR alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    if (!(caps.supportedCompositeAlpha & alpha)) alpha = VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;

    VkSwapchainCreateInfoKHR info{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    info.surface = surface_;
    info.minImageCount = image_count;
    info.imageFormat = surface_format_.format;
    info.imageColorSpace = surface_format_.colorSpace;
    info.imageExtent = extent;
    info.imageArrayLayers = 1;
    info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | (can_capture_ ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0);
    // Identity lets the phone's compositor rotate the image. Rotating it here
    // instead saves some power; worth doing once there is a device to measure.
    info.preTransform = (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR)
                            ? VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR
                            : caps.currentTransform;
    info.compositeAlpha = alpha;
    info.presentMode = VK_PRESENT_MODE_FIFO_KHR; // vsync; always available
    info.clipped = VK_TRUE;
    check(vkCreateSwapchainKHR(device_, &info, nullptr, &swapchain_), "vkCreateSwapchainKHR");
    extent_ = extent;

    uint32_t n = 0;
    check(vkGetSwapchainImagesKHR(device_, swapchain_, &n, nullptr), "vkGetSwapchainImagesKHR");
    images_.resize(n);
    check(vkGetSwapchainImagesKHR(device_, swapchain_, &n, images_.data()), "vkGetSwapchainImagesKHR");
    for (VkImage image : images_) {
        VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        view.image = image;
        view.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view.format = surface_format_.format;
        view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        check(vkCreateImageView(device_, &view, nullptr, &views_.emplace_back()), "vkCreateImageView");
        VkSemaphoreCreateInfo sem{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        check(vkCreateSemaphore(device_, &sem, nullptr, &rendered_.emplace_back()), "vkCreateSemaphore");
    }
    depth_ = create_image(extent_, depth_format_, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                          VK_IMAGE_ASPECT_DEPTH_BIT, true);
    swapchain_stale_ = false;
    return true;
}

void Renderer::destroy_swapchain() {
    if (!swapchain_) return;
    vkDeviceWaitIdle(device_);
    destroy(depth_);
    for (VkImageView v : views_) vkDestroyImageView(device_, v, nullptr);
    for (VkSemaphore s : rendered_) vkDestroySemaphore(device_, s, nullptr);
    views_.clear();
    rendered_.clear();
    images_.clear();
    vkDestroySwapchainKHR(device_, swapchain_, nullptr);
    swapchain_ = VK_NULL_HANDLE;
}

void Renderer::destroy_surface() {
    destroy_swapchain();
    if (surface_) vkDestroySurfaceKHR(instance_, surface_, nullptr);
    surface_ = VK_NULL_HANDLE;
}

void Renderer::suspend() { destroy_surface(); }

void Renderer::resume() {
    if (!surface_) create_surface();
    swapchain_stale_ = true;
}

// ------------------------------------------------------------------- resources

Renderer::Buffer Renderer::create_buffer(VkDeviceSize size, VkBufferUsageFlags usage, bool readback) {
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
    check(vmaCreateBuffer(allocator_, &info, &alloc, &buffer.handle, &buffer.allocation, &result), "buffer creation");
    buffer.mapped = result.pMappedData;
    buffer.size = size;
    return buffer;
}

Renderer::Image Renderer::create_image(VkExtent2D extent, VkFormat format, VkImageUsageFlags usage,
                                       VkImageAspectFlags aspect, bool transient) {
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
    check(vmaCreateImage(allocator_, &info, &alloc, &image.handle, &image.allocation, nullptr), "image creation");

    VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    view.image = image.handle;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = format;
    view.subresourceRange = {aspect, 0, 1, 0, 1};
    check(vkCreateImageView(device_, &view, nullptr, &image.view), "vkCreateImageView");
    return image;
}

void Renderer::destroy(Buffer& b) {
    if (b.handle) vmaDestroyBuffer(allocator_, b.handle, b.allocation);
    b = {};
}

void Renderer::destroy(Image& i) {
    if (i.view) vkDestroyImageView(device_, i.view, nullptr);
    if (i.handle) vmaDestroyImage(allocator_, i.handle, i.allocation);
    i = {};
}

VkDescriptorSet Renderer::allocate_set() {
    constexpr uint32_t kSetsPerPool = 256;
    if (textures_.size() % kSetsPerPool == 0) {
        const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kSetsPerPool};
        VkDescriptorPoolCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        info.maxSets = kSetsPerPool;
        info.poolSizeCount = 1;
        info.pPoolSizes = &size;
        check(vkCreateDescriptorPool(device_, &info, nullptr, &descriptor_pools_.emplace_back()), "descriptor pool");
    }
    VkDescriptorSetAllocateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    info.descriptorPool = descriptor_pools_.back();
    info.descriptorSetCount = 1;
    info.pSetLayouts = &set_layout_;
    VkDescriptorSet set;
    check(vkAllocateDescriptorSets(device_, &info, &set), "vkAllocateDescriptorSets");
    return set;
}

Texture Renderer::create_texture(int width, int height, const uint8_t* rgba, Filter filter) {
    if (width <= 0 || height <= 0) throw std::runtime_error("texture has no pixels");
    const VkExtent2D extent{uint32_t(width), uint32_t(height)};
    const VkDeviceSize bytes = VkDeviceSize(width) * height * 4;
    Buffer staging = create_buffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    std::memcpy(staging.mapped, rgba, bytes);
    check(vmaFlushAllocation(allocator_, staging.allocation, 0, bytes), "flush");

    GpuTexture texture;
    texture.image = create_image(extent, VK_FORMAT_R8G8B8A8_SRGB,
                                 VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                                 VK_IMAGE_ASPECT_COLOR_BIT, false);

    // Blocks until the copy is done: simple, and fine while loading.
    VkCommandPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pool_info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    pool_info.queueFamilyIndex = queue_family_;
    VkCommandPool pool;
    check(vkCreateCommandPool(device_, &pool_info, nullptr, &pool), "vkCreateCommandPool");
    VkCommandBufferAllocateInfo cmd_info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cmd_info.commandPool = pool;
    cmd_info.commandBufferCount = 1;
    VkCommandBuffer cmd;
    check(vkAllocateCommandBuffers(device_, &cmd_info, &cmd), "vkAllocateCommandBuffers");
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    check(vkBeginCommandBuffer(cmd, &begin), "vkBeginCommandBuffer");
    barrier(cmd, texture.image.handle, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_COPY_BIT,
            VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {extent.width, extent.height, 1};
    vkCmdCopyBufferToImage(cmd, staging.handle, texture.image.handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    barrier(cmd, texture.image.handle, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    check(vkEndCommandBuffer(cmd), "vkEndCommandBuffer");
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    check(vkQueueSubmit(queue_, 1, &submit, VK_NULL_HANDLE), "vkQueueSubmit");
    check(vkQueueWaitIdle(queue_), "vkQueueWaitIdle");
    vkDestroyCommandPool(device_, pool, nullptr);
    destroy(staging);

    texture.set = allocate_set();
    const VkDescriptorImageInfo image{samplers_[size_t(filter)], texture.image.view,
                                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = texture.set;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = &image;
    vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);

    textures_.push_back(texture);
    return Texture{uint32_t(textures_.size() - 1)};
}

// --------------------------------------------------------------------- drawing

void Renderer::build_batches(const Camera& camera, Frame& frame) {
    batches_.clear();
    if (sprites_.empty()) return;

    const vec3 forward = camera.forward();
    // Opaque first, grouped by texture for few draw calls. Then blended, far to near.
    std::stable_sort(sprites_.begin(), sprites_.end(), [&](const Sprite& a, const Sprite& b) {
        if (a.blend != b.blend) return b.blend;
        if (!a.blend) return a.texture.id < b.texture.id;
        return glm::dot(a.position, forward) > glm::dot(b.position, forward);
    });

    const VkDeviceSize bytes = sprites_.size() * sizeof(Instance);
    if (frame.instances.size < bytes) {
        // This frame's fence has been waited on, so the GPU is done with the old buffer.
        destroy(frame.instances);
        frame.instances = create_buffer(std::max<VkDeviceSize>(bytes * 2, 64 * 1024), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    }

    const vec3 cam_right(std::cos(camera.yaw), 0, -std::sin(camera.yaw));
    const vec3 cam_up = glm::cross(cam_right, forward);
    auto* out = static_cast<Instance*>(frame.instances.mapped);
    for (uint32_t i = 0; i < sprites_.size(); ++i) {
        const Sprite& s = sprites_[i];
        if (s.texture.id >= textures_.size()) throw std::runtime_error("sprite uses an invalid texture");
        vec3 right = cam_right, up(0, 1, 0);
        if (s.facing == Facing::Ground) {
            right = vec3(1, 0, 0);
            up = vec3(0, 0, -1);
        } else if (s.facing == Facing::FaceCamera) {
            up = cam_up;
        }
        right *= s.size.x;
        up *= s.size.y;
        out[i] = {s.position - right * s.pivot.x - up * s.pivot.y, right, up, s.uv, glm::packUnorm4x8(s.color)};

        if (batches_.empty() || batches_.back().texture != s.texture.id || batches_.back().blend != s.blend)
            batches_.push_back({s.texture.id, i, 0, s.blend});
        ++batches_.back().count;
    }
    check(vmaFlushAllocation(allocator_, frame.instances.allocation, 0, bytes), "flush");
}

void Renderer::record(Frame& frame, uint32_t image_index, const mat4& view_proj, const Buffer* readback) {
    VkCommandBuffer cmd = frame.cmd;
    VkImage image = images_[image_index];
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    check(vkBeginCommandBuffer(cmd, &begin), "vkBeginCommandBuffer");

    constexpr auto kColorStage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    constexpr auto kDepthStage =
        VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
    barrier(cmd, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            kColorStage, 0, kColorStage, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT);
    // The depth image is shared by all frames in flight, so wait for the previous one's writes.
    barrier(cmd, depth_.handle, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, kDepthStage, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
            kDepthStage, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);

    VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView = views_[image_index];
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.clearValue.color = {{clear_color_.r, clear_color_.g, clear_color_.b, 1.0f}};
    VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    depth.imageView = depth_.view;
    depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depth.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depth.clearValue.depthStencil = {1.0f, 0};
    VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
    rendering.renderArea = {{0, 0}, extent_};
    rendering.layerCount = 1;
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachments = &color;
    rendering.pDepthAttachment = &depth;
    vkCmdBeginRendering(cmd, &rendering);

    const VkViewport viewport{0, 0, float(extent_.width), float(extent_.height), 0, 1};
    const VkRect2D scissor{{0, 0}, extent_};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
    vkCmdPushConstants(cmd, pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(mat4), &view_proj);
    if (!batches_.empty()) {
        const VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &frame.instances.handle, &offset);
    }
    VkPipeline bound = VK_NULL_HANDLE;
    for (const Batch& b : batches_) {
        const VkPipeline pipeline = b.blend ? blend_ : cutout_;
        if (pipeline != bound) vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bound = pipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_layout_, 0, 1,
                                &textures_[b.texture].set, 0, nullptr);
        vkCmdDraw(cmd, 4, b.count, 0, b.first);
    }
    vkCmdEndRendering(cmd);

    VkImageLayout layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkPipelineStageFlags2 stage = kColorStage;
    VkAccessFlags2 access = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    if (readback) {
        barrier(cmd, image, VK_IMAGE_ASPECT_COLOR_BIT, layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, stage, access,
                VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {extent_.width, extent_.height, 1};
        vkCmdCopyImageToBuffer(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback->handle, 1, &copy);
        VkMemoryBarrier2 to_host{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        to_host.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        to_host.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        to_host.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
        to_host.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
        VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dep.memoryBarrierCount = 1;
        dep.pMemoryBarriers = &to_host;
        vkCmdPipelineBarrier2(cmd, &dep);
        layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        stage = VK_PIPELINE_STAGE_2_COPY_BIT;
        access = 0;
    }
    barrier(cmd, image, VK_IMAGE_ASPECT_COLOR_BIT, layout, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, stage, access,
            VK_PIPELINE_STAGE_2_NONE, 0);
    check(vkEndCommandBuffer(cmd), "vkEndCommandBuffer");
}

bool Renderer::render(const Camera& camera) {
    struct ClearSprites {
        std::vector<Sprite>& sprites;
        ~ClearSprites() { sprites.clear(); }
    } clear_sprites{sprites_};

    if (!surface_) return false;
    if (swapchain_stale_ || !swapchain_) {
        destroy_swapchain();
        if (!create_swapchain()) return false;
    }

    Frame& frame = frames_[frame_index_];
    check(vkWaitForFences(device_, 1, &frame.done, VK_TRUE, UINT64_MAX), "vkWaitForFences");

    uint32_t image_index = 0;
    const VkResult acquired =
        vkAcquireNextImageKHR(device_, swapchain_, UINT64_MAX, frame.acquired, VK_NULL_HANDLE, &image_index);
    if (acquired == VK_ERROR_OUT_OF_DATE_KHR) {
        swapchain_stale_ = true;
        return false;
    }
    if (acquired == VK_ERROR_SURFACE_LOST_KHR) {
        suspend();
        resume();
        return false;
    }
    check(acquired, "vkAcquireNextImageKHR");

    Buffer readback;
    if (!capture_path_.empty()) {
        if (!can_capture_) throw std::runtime_error("this surface does not support screenshots");
        readback = create_buffer(VkDeviceSize(extent_.width) * extent_.height * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    }

    build_batches(camera, frame);
    check(vkResetCommandPool(device_, frame.pool, 0), "vkResetCommandPool");
    record(frame, image_index, camera.view_proj(float(extent_.width) / float(extent_.height)),
           readback.handle ? &readback : nullptr);

    VkSemaphoreSubmitInfo wait{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
    wait.semaphore = frame.acquired;
    wait.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSemaphoreSubmitInfo signal{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
    signal.semaphore = rendered_[image_index];
    signal.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    VkCommandBufferSubmitInfo cmd{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
    cmd.commandBuffer = frame.cmd;
    VkSubmitInfo2 submit{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
    submit.waitSemaphoreInfoCount = submit.signalSemaphoreInfoCount = submit.commandBufferInfoCount = 1;
    submit.pWaitSemaphoreInfos = &wait;
    submit.pSignalSemaphoreInfos = &signal;
    submit.pCommandBufferInfos = &cmd;
    // Reset only now: an early return above must leave the fence signalled.
    check(vkResetFences(device_, 1, &frame.done), "vkResetFences");
    check(vkQueueSubmit2(queue_, 1, &submit, frame.done), "vkQueueSubmit2");
    frame_index_ = (frame_index_ + 1) % kFramesInFlight;

    VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    present.waitSemaphoreCount = 1;
    present.pWaitSemaphores = &rendered_[image_index];
    present.swapchainCount = 1;
    present.pSwapchains = &swapchain_;
    present.pImageIndices = &image_index;
    const VkResult presented = vkQueuePresentKHR(queue_, &present);

    if (readback.handle) {
        check(vkWaitForFences(device_, 1, &frame.done, VK_TRUE, UINT64_MAX), "vkWaitForFences");
        save_capture(readback);
        destroy(readback);
    }

    // SUBOPTIMAL is ignored: Android reports it every frame while the
    // compositor rotates for us, and real size changes arrive as window events.
    if (presented == VK_ERROR_OUT_OF_DATE_KHR) {
        swapchain_stale_ = true;
    } else if (presented == VK_ERROR_SURFACE_LOST_KHR) {
        suspend();
        resume();
    } else {
        check(presented, "vkQueuePresentKHR");
    }
    return true;
}

void Renderer::save_capture(const Buffer& readback) {
    check(vmaInvalidateAllocation(allocator_, readback.allocation, 0, readback.size), "invalidate");
    const SDL_PixelFormat format =
        surface_format_.format == VK_FORMAT_B8G8R8A8_SRGB ? SDL_PIXELFORMAT_BGRA32 : SDL_PIXELFORMAT_RGBA32;
    SDL_Surface* surface = SDL_CreateSurfaceFrom(int(extent_.width), int(extent_.height), format, readback.mapped,
                                                 int(extent_.width) * 4);
    const bool saved = surface && SDL_SavePNG(surface, capture_path_.c_str());
    SDL_DestroySurface(surface);
    if (!saved) throw std::runtime_error("cannot save '" + capture_path_ + "': " + SDL_GetError());
    SDL_Log("saved %s", capture_path_.c_str());
    capture_path_.clear();
}

} // namespace eng
