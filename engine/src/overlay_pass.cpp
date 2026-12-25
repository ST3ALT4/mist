#include "overlay_pass.h"

#include "pipeline.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>

#include "overlay.spv.h"

namespace mist {

static VkRect2D clip_rect(const Rect& clip, VkExtent2D target) {
    const vec2 size(target.width, target.height);
    const glm::ivec2 min(glm::round(glm::clamp(clip.min, vec2(0), size)));
    const glm::ivec2 max(glm::round(glm::clamp(clip.max, vec2(0), size)));
    return {{min.x, min.y}, {uint32_t(std::max(max.x - min.x, 0)), uint32_t(std::max(max.y - min.y, 0))}};
}

OverlayPass::OverlayPass(Gpu& gpu, Textures& textures) : gpu_(gpu), textures_(textures) {
    layout_ = create_pipeline_layout(gpu_, {textures_.layout()}, VK_SHADER_STAGE_VERTEX_BIT, sizeof(vec2));

    PipelineDesc desc;
    desc.layout = layout_;
    desc.module = create_shader(gpu_, reinterpret_cast<const uint32_t*>(overlay_spv), sizeof(overlay_spv));
    desc.binding = {0, sizeof(Instance), VK_VERTEX_INPUT_RATE_INSTANCE};
    desc.attributes = {{0, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Instance, center)},
                       {1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Instance, half_size)},
                       {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Instance, uv)},
                       {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Instance, color)},
                       {4, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Instance, axis)},
                       {5, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Instance, shape)}};
    desc.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
    desc.color_format = gpu_.surface_format.format;
    desc.vertex = "vs_main";
    desc.fragment = "fs_main";
    desc.blend = true;
    pipelines_[0] = create_pipeline(gpu_, desc);
    desc.depth_format = gpu_.depth_format; // drawn at depth 0, so it always passes
    pipelines_[1] = create_pipeline(gpu_, desc);
    vkDestroyShaderModule(gpu_.device, desc.module, nullptr);

    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    check(vkCreateSampler(gpu_.device, &sampler, nullptr, &sampler_), "vkCreateSampler");
    const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1};
    VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pool.maxSets = 1;
    pool.poolSizeCount = 1;
    pool.pPoolSizes = &size;
    check(vkCreateDescriptorPool(gpu_.device, &pool, nullptr, &pool_), "descriptor pool");
    const VkDescriptorSetLayout set_layout = textures_.layout();
    VkDescriptorSetAllocateInfo set{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    set.descriptorPool = pool_;
    set.descriptorSetCount = 1;
    set.pSetLayouts = &set_layout;
    check(vkAllocateDescriptorSets(gpu_.device, &set, &set_), "vkAllocateDescriptorSets");
}

OverlayPass::~OverlayPass() {
    for (Buffer& b : instances_) gpu_.destroy(b);
    for (Buffer& b : staging_) gpu_.destroy(b);
    gpu_.destroy(image_);
    vkDestroyDescriptorPool(gpu_.device, pool_, nullptr);
    vkDestroySampler(gpu_.device, sampler_, nullptr);
    for (VkPipeline p : pipelines_) vkDestroyPipeline(gpu_.device, p, nullptr);
    vkDestroyPipelineLayout(gpu_.device, layout_, nullptr);
}

void OverlayPass::create_image() {
    // Rare: once at the start, and when the glyphs have outgrown the old image.
    vkDeviceWaitIdle(gpu_.device);
    gpu_.destroy(image_);
    image_size_ = atlas_.size();
    // White, with the coverage as alpha, so that glyphs draw like any other image.
    image_ = gpu_.create_image({uint32_t(image_size_), uint32_t(image_size_)}, VK_FORMAT_R8_UNORM,
                               VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT,
                               false,
                               {VK_COMPONENT_SWIZZLE_ONE, VK_COMPONENT_SWIZZLE_ONE, VK_COMPONENT_SWIZZLE_ONE,
                                VK_COMPONENT_SWIZZLE_R});
    fresh_ = true;
    const VkDescriptorImageInfo info{sampler_, image_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = set_;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = &info;
    vkUpdateDescriptorSets(gpu_.device, 1, &write, 0, nullptr);
}

void OverlayPass::prepare(std::span<const OverlayItem> items, const Fonts& fonts, VkExtent2D target, int frame) {
    batches_.clear();
    if (items.empty()) return;
    to_clip_ = 2.0f / vec2(target.width, target.height);

    // Every glyph gets its place before any is used, since making room can move them.
    keys_.clear();
    for (const OverlayItem& item : items)
        if (item.is_glyph) keys_.push_back(item.glyph);
    atlas_.require(fonts, keys_);
    if (image_size_ != atlas_.size()) create_image();

    const VkDeviceSize bytes = items.size() * sizeof(Instance);
    Buffer& instances = instances_[frame];
    if (instances.size < bytes) {
        gpu_.destroy(instances);
        instances = gpu_.create_buffer(std::max<VkDeviceSize>(bytes * 2, 64 * 1024), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    }
    auto* out = static_cast<Instance*>(instances.mapped);
    uint32_t count = 0;
    const float texel = 1.0f / float(atlas_.size());
    for (const OverlayItem& item : items) {
        Instance instance{item.center, item.half_size, item.uv, item.color,
                          {std::cos(item.rotation), std::sin(item.rotation)}, {}};
        VkDescriptorSet texture = set_;
        if (item.is_glyph) {
            const GlyphAtlas::Spot spot = atlas_.find(item.glyph);
            const vec2 size(spot.size);
            instance.half_size = size * item.half_size * 0.5f;
            instance.center += vec2(spot.offset) * item.half_size + instance.half_size;
            instance.uv = vec4(vec2(spot.at), vec2(spot.at) + size) * texel;
        } else {
            // Untextured boxes use white pixels in the glyph image, to share a draw call with text.
            if (item.texture.id) texture = textures_.set(item.texture);
            else instance.uv = vec4(GlyphAtlas::kWhite * texel);
            const float smaller = std::min(item.half_size.x, item.half_size.y);
            instance.shape = {std::clamp(item.radius, 0.0f, std::max(smaller, 0.0f)), item.border};
        }
        if (!(instance.half_size.x > 0 && instance.half_size.y > 0)) continue;
        const VkRect2D clip = clip_rect(item.clip, target);
        if (!clip.extent.width || !clip.extent.height) continue;
        if (batches_.empty() || batches_.back().texture != texture ||
            std::memcmp(&batches_.back().clip, &clip, sizeof clip) != 0)
            batches_.push_back({texture, clip, count, 0});
        ++batches_.back().count;
        out[count++] = instance;
    }
    check(vmaFlushAllocation(gpu_.allocator, instances.allocation, 0, count * sizeof(Instance)), "flush");

    if (atlas_.dirty_begin() >= atlas_.dirty_end()) return;
    const VkDeviceSize changed = VkDeviceSize(atlas_.dirty_end() - atlas_.dirty_begin()) * VkDeviceSize(image_size_);
    Buffer& staging = staging_[frame];
    if (staging.size < changed) {
        gpu_.destroy(staging);
        staging = gpu_.create_buffer(changed, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    }
    std::memcpy(staging.mapped, atlas_.row(atlas_.dirty_begin()), changed);
    check(vmaFlushAllocation(gpu_.allocator, staging.allocation, 0, changed), "flush");
}

void OverlayPass::upload(VkCommandBuffer cmd, int frame) {
    if (batches_.empty() || atlas_.dirty_begin() >= atlas_.dirty_end()) return;
    // The frame before may still be reading the image. All frames go through one queue,
    // so this barrier makes the copy wait for it; no second image is needed.
    barrier(cmd, image_.handle, VK_IMAGE_ASPECT_COLOR_BIT,
            fresh_ ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0,
            VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageOffset = {0, atlas_.dirty_begin(), 0};
    copy.imageExtent = {uint32_t(image_size_), uint32_t(atlas_.dirty_end() - atlas_.dirty_begin()), 1};
    vkCmdCopyBufferToImage(cmd, staging_[frame].handle, image_.handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    barrier(cmd, image_.handle, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    fresh_ = false;
    atlas_.clear_dirty();
}

void OverlayPass::draw(VkCommandBuffer cmd, int frame, bool with_depth) const {
    if (batches_.empty()) return;
    const VkDeviceSize offset = 0;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines_[with_depth]);
    vkCmdBindVertexBuffers(cmd, 0, 1, &instances_[frame].handle, &offset);
    vkCmdPushConstants(cmd, layout_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(to_clip_), &to_clip_);
    for (const Batch& b : batches_) {
        vkCmdSetScissor(cmd, 0, 1, &b.clip);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &b.texture, 0, nullptr);
        vkCmdDraw(cmd, 4, b.count, 0, b.first);
    }
}

} // namespace mist
