#include "renderer.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace mist {

namespace {
constexpr auto kColorStage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
constexpr auto kDepthStages =
    VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
} // namespace

Renderer::Renderer(SDL_Window* window, const std::string& gpu)
    : gpu_(window, gpu), swapchain_(gpu_), textures_(gpu_), lighting_(gpu_), settings_(gpu_), canvas_(gpu_),
      meshes_(gpu_, textures_, lighting_, settings_), sprites_(gpu_, textures_, lighting_, settings_),
      effects_(gpu_, lighting_, canvas_, settings_), overlay_(gpu_, textures_),
      shaders_(gpu_, meshes_, sprites_, effects_, settings_) {
    create_frames();
}

Renderer::~Renderer() {
    vkDeviceWaitIdle(gpu_.device);
    for (Frame& f : frames_) {
        vkDestroyCommandPool(gpu_.device, f.pool, nullptr);
        vkDestroyFence(gpu_.device, f.done, nullptr);
        vkDestroySemaphore(gpu_.device, f.acquired, nullptr);
    }
}

void Renderer::create_frames() {
    for (Frame& f : frames_) {
        VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pool.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        pool.queueFamilyIndex = gpu_.queue_family;
        check(vkCreateCommandPool(gpu_.device, &pool, nullptr, &f.pool), "vkCreateCommandPool");
        VkCommandBufferAllocateInfo cmd{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        cmd.commandPool = f.pool;
        cmd.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cmd.commandBufferCount = 1;
        check(vkAllocateCommandBuffers(gpu_.device, &cmd, &f.cmd), "vkAllocateCommandBuffers");
        VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fence.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        check(vkCreateFence(gpu_.device, &fence, nullptr, &f.done), "vkCreateFence");
        VkSemaphoreCreateInfo sem{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        check(vkCreateSemaphore(gpu_.device, &sem, nullptr, &f.acquired), "vkCreateSemaphore");
    }
}

void Renderer::suspend() {
    swapchain_.destroy();
    gpu_.destroy_surface();
}

void Renderer::resume() {
    if (!gpu_.surface) gpu_.create_surface();
    stale_ = true;
}

Renderer::Plan Renderer::make_plan(const Style& style, float time) {
    settings_.clear();
    Plan plan;
    plan.background = style.background;
    plan.surface = style.surface.id;
    plan.surface_settings = shaders_.add_settings(style.surface, style.settings);
    for (const Effect& e : style.effects)
        if (e.shader.id) plan.steps.push_back({e.shader.id, shaders_.add_settings(e.shader, e.settings)});

    // Enlarged by a whole number, so that all pixels are equally large. The last row and
    // column may then be cut by the edge of the screen.
    const VkExtent2D screen = swapchain_.extent;
    const float rows = float(screen.height);
    const int scale = style.resolution > 0 ? std::max(int(std::lround(rows / float(style.resolution))), 1) : 1;
    const uint32_t s = uint32_t(scale);
    plan.picture = {{(screen.width + s - 1) / s, (screen.height + s - 1) / s},
                    vec2(screen.width, screen.height) / float(scale), time};
    if (scale > 1)
        plan.steps.push_back({StyleShaders::kEnlarge.id,
                              shaders_.add_settings(StyleShaders::kEnlarge, {{"scale", float(scale)}})});
    if (!plan.steps.empty()) canvas_.require(plan.picture.extent, plan.steps.size() > 1);
    return plan;
}

// Starts drawing to an image whose old contents do not matter. `background` clears it.
void Renderer::begin_target(VkCommandBuffer cmd, VkImage image, VkImageView view, VkExtent2D extent,
                            const vec3* background, const Image* depth) {
    // The images are shared by all frames in flight, so wait for the previous one. An
    // effect may have been reading them.
    barrier(cmd, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            kColorStage | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, kColorStage,
            VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT);
    VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView = view;
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = background ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    if (background) color.clearValue.color = {{background->r, background->g, background->b, 1.0f}};
    VkRenderingAttachmentInfo depth_info{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    if (depth) {
        barrier(cmd, depth->handle, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, kDepthStages | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, kDepthStages,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
        depth_info.imageView = depth->view;
        depth_info.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        depth_info.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        // Effects read the canvas's depth; the screen's own is never looked at again.
        depth_info.storeOp =
            depth == &swapchain_.depth ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
        depth_info.clearValue.depthStencil = {1.0f, 0};
    }
    VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
    rendering.renderArea = {{0, 0}, extent};
    rendering.layerCount = 1;
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachments = &color;
    rendering.pDepthAttachment = depth ? &depth_info : nullptr;
    vkCmdBeginRendering(cmd, &rendering);
    const VkViewport viewport{0, 0, float(extent.width), float(extent.height), 0, 1};
    const VkRect2D scissor{{0, 0}, extent};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
}

void Renderer::draw_scene(VkCommandBuffer cmd, const Plan& plan, Target target) {
    const VkViewport viewport{0, 0, plan.picture.size.x, plan.picture.size.y, 0, 1};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    meshes_.draw(cmd, frame_index_, plan.surface, target, plan.surface_settings);
    sprites_.draw(cmd, frame_index_, plan.surface, target, plan.surface_settings);
}

// Each effect reads what the one before it drew. The last one draws to the screen, where
// the overlay follows.
void Renderer::draw_effects(VkCommandBuffer cmd, uint32_t image_index, const Plan& plan) {
    const VkExtent2D extent = plan.picture.extent;
    const auto end_canvas = [&](const Image& color) {
        vkCmdEndRendering(cmd);
        barrier(cmd, color.handle, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, kColorStage, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    };

    begin_target(cmd, canvas_.color(0).handle, canvas_.color(0).view, extent, &plan.background, &canvas_.depth());
    draw_scene(cmd, plan, Target::Canvas);
    end_canvas(canvas_.color(0));
    barrier(cmd, canvas_.depth().handle, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);

    for (size_t i = 0; i < plan.steps.size(); ++i) {
        const auto [effect, settings] = plan.steps[i];
        const int from = int(i % 2);
        if (i + 1 < plan.steps.size()) {
            const Image& to = canvas_.color(1 - from);
            begin_target(cmd, to.handle, to.view, extent, nullptr, nullptr);
            effects_.draw(cmd, frame_index_, effect, Target::Canvas, from, settings);
            end_canvas(to);
        } else {
            begin_target(cmd, swapchain_.images[image_index], swapchain_.views[image_index], swapchain_.extent, nullptr,
                         nullptr);
            effects_.draw(cmd, frame_index_, effect, Target::Screen, from, settings);
            overlay_.draw(cmd, frame_index_, false);
            vkCmdEndRendering(cmd);
        }
    }
}

void Renderer::record(VkCommandBuffer cmd, uint32_t image_index, const Plan& plan, const Buffer* readback) {
    VkImage image = swapchain_.images[image_index];
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    check(vkBeginCommandBuffer(cmd, &begin), "vkBeginCommandBuffer");

    lighting_.begin_shadows(cmd);
    if (lighting_.has_shadows()) {
        meshes_.draw_shadows(cmd, frame_index_);
        sprites_.draw_shadows(cmd, frame_index_);
    }
    lighting_.end_shadows(cmd);
    overlay_.upload(cmd, frame_index_);

    if (plan.steps.empty()) {
        begin_target(cmd, image, swapchain_.views[image_index], swapchain_.extent, &plan.background, &swapchain_.depth);
        draw_scene(cmd, plan, Target::Screen);
        overlay_.draw(cmd, frame_index_, true);
        vkCmdEndRendering(cmd);
    } else {
        draw_effects(cmd, image_index, plan);
    }

    VkImageLayout layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkPipelineStageFlags2 stage = kColorStage;
    VkAccessFlags2 access = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    if (readback) {
        barrier(cmd, image, VK_IMAGE_ASPECT_COLOR_BIT, layout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, stage, access,
                VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {swapchain_.extent.width, swapchain_.extent.height, 1};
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

bool Renderer::render(const View& view) {
    struct ClearSubmitted {
        Renderer& r;
        ~ClearSubmitted() {
            r.sprites_.clear();
            r.meshes_.clear();
            r.lighting_.clear();
        }
    } clear_submitted{*this};

    if (!gpu_.surface) return false;
    if (stale_ || !swapchain_.handle) {
        stale_ = true; // until create() succeeds
        swapchain_.destroy();
        if (!swapchain_.create()) return false;
        stale_ = false;
    }

    Frame& frame = frames_[frame_index_];
    check(vkWaitForFences(gpu_.device, 1, &frame.done, VK_TRUE, UINT64_MAX), "vkWaitForFences");

    uint32_t image_index = 0;
    const VkResult acquired =
        vkAcquireNextImageKHR(gpu_.device, swapchain_.handle, UINT64_MAX, frame.acquired, VK_NULL_HANDLE, &image_index);
    if (acquired == VK_ERROR_OUT_OF_DATE_KHR) {
        stale_ = true;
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
        if (!swapchain_.can_capture) throw std::runtime_error("this surface does not support screenshots");
        readback = gpu_.create_buffer(VkDeviceSize(swapchain_.extent.width) * swapchain_.extent.height * 4,
                                      VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    }

    const Plan plan = make_plan(view.style, view.time);
    settings_.upload(frame_index_);
    lighting_.prepare(view.camera, plan.picture, view.sun, frame_index_);
    sprites_.prepare(view.camera, view.sun, frame_index_);
    overlay_.prepare(view.overlay, view.fonts, swapchain_.extent, frame_index_);
    check(vkResetCommandPool(gpu_.device, frame.pool, 0), "vkResetCommandPool");
    record(frame.cmd, image_index, plan, readback.handle ? &readback : nullptr);

    VkSemaphoreSubmitInfo wait{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
    wait.semaphore = frame.acquired;
    wait.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSemaphoreSubmitInfo signal{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
    signal.semaphore = swapchain_.rendered[image_index];
    signal.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    VkCommandBufferSubmitInfo cmd{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
    cmd.commandBuffer = frame.cmd;
    VkSubmitInfo2 submit{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
    submit.waitSemaphoreInfoCount = submit.signalSemaphoreInfoCount = submit.commandBufferInfoCount = 1;
    submit.pWaitSemaphoreInfos = &wait;
    submit.pSignalSemaphoreInfos = &signal;
    submit.pCommandBufferInfos = &cmd;
    // Reset only now: an early return above must leave the fence signalled.
    check(vkResetFences(gpu_.device, 1, &frame.done), "vkResetFences");
    check(vkQueueSubmit2(gpu_.queue, 1, &submit, frame.done), "vkQueueSubmit2");
    frame_index_ = (frame_index_ + 1) % kFramesInFlight;

    VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    present.waitSemaphoreCount = 1;
    present.pWaitSemaphores = &swapchain_.rendered[image_index];
    present.swapchainCount = 1;
    present.pSwapchains = &swapchain_.handle;
    present.pImageIndices = &image_index;
    const VkResult presented = vkQueuePresentKHR(gpu_.queue, &present);

    if (readback.handle) {
        check(vkWaitForFences(gpu_.device, 1, &frame.done, VK_TRUE, UINT64_MAX), "vkWaitForFences");
        save_capture(readback);
        gpu_.destroy(readback);
    }

    // SUBOPTIMAL is ignored: Android reports it every frame while the
    // compositor rotates for us, and real size changes arrive as window events.
    if (presented == VK_ERROR_OUT_OF_DATE_KHR) {
        stale_ = true;
    } else if (presented == VK_ERROR_SURFACE_LOST_KHR) {
        suspend();
        resume();
    } else {
        check(presented, "vkQueuePresentKHR");
    }
    return true;
}

void Renderer::save_capture(const Buffer& readback) {
    check(vmaInvalidateAllocation(gpu_.allocator, readback.allocation, 0, readback.size), "invalidate");
    const SDL_PixelFormat format =
        gpu_.surface_format.format == VK_FORMAT_B8G8R8A8_SRGB ? SDL_PIXELFORMAT_BGRA32 : SDL_PIXELFORMAT_RGBA32;
    const int width = int(swapchain_.extent.width), height = int(swapchain_.extent.height);
    SDL_Surface* surface = SDL_CreateSurfaceFrom(width, height, format, readback.mapped, width * 4);
    const bool saved = surface && SDL_SavePNG(surface, capture_path_.c_str());
    SDL_DestroySurface(surface);
    if (!saved) throw std::runtime_error("cannot save '" + capture_path_ + "': " + SDL_GetError());
    SDL_Log("saved %s", capture_path_.c_str());
    capture_path_.clear();
}

} // namespace mist
