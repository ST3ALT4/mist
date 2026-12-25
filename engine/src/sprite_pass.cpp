#include "sprite_pass.h"

#include "pipeline.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include <glm/gtc/packing.hpp>

#include "lit_sprite.spv.h"

namespace mist {

SpritePass::SpritePass(Gpu& gpu, Textures& textures, const Lighting& lighting, const SettingsBuffer& settings)
    : gpu_(gpu), textures_(textures), lighting_(lighting), settings_(settings) {
    layout_ = create_pipeline_layout(gpu_, {lighting_.layout(), textures_.layout(), settings_.layout()}, 0, 0);

    PipelineDesc desc = describe();
    desc.module = create_shader(gpu_, reinterpret_cast<const uint32_t*>(lit_sprite_spv), sizeof(lit_sprite_spv));
    desc.depth_format = Lighting::kShadowFormat;
    desc.vertex = "vs_shadow";
    desc.fragment = "fs_shadow";
    shadow_ = create_pipeline(gpu_, desc);
    vkDestroyShaderModule(gpu_.device, desc.module, nullptr);
}

SpritePass::~SpritePass() {
    for (Buffer& b : instances_) gpu_.destroy(b);
    for (Shader& s : shaders_)
        for (PerTarget* p : {&s.cutout, &s.blend}) destroy(gpu_, *p);
    vkDestroyPipeline(gpu_.device, shadow_, nullptr);
    vkDestroyPipelineLayout(gpu_.device, layout_, nullptr);
}

PipelineDesc SpritePass::describe() const {
    PipelineDesc desc;
    desc.layout = layout_;
    desc.binding = {0, sizeof(Instance), VK_VERTEX_INPUT_RATE_INSTANCE};
    desc.attributes = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Instance, origin)},
                       {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Instance, right)},
                       {2, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Instance, up)},
                       {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Instance, uv)},
                       {4, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Instance, color)},
                       {5, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Instance, pivot)}};
    desc.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
    return desc;
}

void SpritePass::set_shader(uint32_t id, std::span<const uint32_t> spirv) {
    PipelineDesc desc = describe();
    desc.module = create_shader(gpu_, spirv.data(), spirv.size_bytes());
    desc.depth_format = gpu_.depth_format;
    desc.vertex = "vs_main";
    Shader made;
    desc.fragment = "fs_cutout";
    made.cutout = create_per_target(gpu_, desc);
    desc.fragment = "fs_blend";
    desc.blend = true;
    made.blend = create_per_target(gpu_, desc);
    vkDestroyShaderModule(gpu_.device, desc.module, nullptr);
    if (id == shaders_.size()) shaders_.emplace_back();
    destroy(gpu_, shaders_[id].cutout);
    destroy(gpu_, shaders_[id].blend);
    shaders_[id] = made;
}

void SpritePass::prepare(const Camera& camera, const Sun& sun, int frame) {
    batches_.clear();
    shadow_batches_.clear();
    if (items_.empty()) return;

    const vec3 forward = camera.forward();
    // Opaque first, grouped by texture for few draw calls. Then blended, far to near.
    std::stable_sort(items_.begin(), items_.end(), [&](const Item& a, const Item& b) {
        if (a.sprite.blend != b.sprite.blend) return b.sprite.blend;
        if (!a.sprite.blend) return a.sprite.texture.id < b.sprite.texture.id;
        return glm::dot(a.transform.position, forward) > glm::dot(b.transform.position, forward);
    });

    const VkDeviceSize bytes = items_.size() * 2 * sizeof(Instance); // drawn, then shadow casters
    Buffer& instances = instances_[frame];
    if (instances.size < bytes) {
        gpu_.destroy(instances);
        instances = gpu_.create_buffer(std::max<VkDeviceSize>(bytes * 2, 64 * 1024), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    }

    const vec3 cam_right(std::cos(camera.yaw), 0, -std::sin(camera.yaw));
    const vec3 cam_up = glm::cross(cam_right, forward);
    const CasterCard caster = caster_card(sun_basis(sun.direction), cam_right);
    auto* out = static_cast<Instance*>(instances.mapped);
    const uint32_t count = uint32_t(items_.size());
    uint32_t casters = count; // index of the next one
    for (uint32_t i = 0; i < count; ++i) {
        const auto& [t, s] = items_[i];
        vec3 right = cam_right, up(0, 1, 0);
        if (s.facing == Facing::Ground) {
            right = vec3(1, 0, 0);
            up = vec3(0, 0, -1);
        } else if (s.facing == Facing::FaceCamera) {
            up = cam_up;
        } else if (s.facing == Facing::Fixed) {
            right = t.rotation * vec3(1, 0, 0);
            up = t.rotation * vec3(0, 1, 0);
        }
        const bool standing = s.facing == Facing::Upright || s.facing == Facing::FaceCamera;
        const float lighting = !s.lit ? 0.0f : standing ? 2.0f : 1.0f; // the Kind in shaders/mist/surface.slang
        const vec2 size = s.size * vec2(t.scale);
        right *= size.x;
        up *= size.y;
        // Built here and then copied: reading back from GPU memory is slow.
        Instance instance{t.position - right * s.pivot.x - up * s.pivot.y, right, up, s.uv,
                          glm::packUnorm4x8(s.color), vec3(s.pivot, lighting)};
        out[i] = instance;
        const VkDescriptorSet texture = textures_.set(s.texture);
        add_to_batch(batches_, texture, i, s.blend);

        // Sprites on the ground have nothing below them to cast a shadow on.
        if (s.blend || !s.lit || s.facing == Facing::Ground) continue;
        if (standing) {
            // The card leans from its bottom edge, so that the shadow starts at the feet.
            instance.right = caster.right * size.x;
            instance.up = caster.up * size.y;
            instance.origin = t.position - instance.right * s.pivot.x - vec3(0, size.y * s.pivot.y, 0);
        }
        out[casters] = instance;
        add_to_batch(shadow_batches_, texture, casters++, false);
    }
    check(vmaFlushAllocation(gpu_.allocator, instances.allocation, 0, casters * sizeof(Instance)), "flush");
}

void SpritePass::add_to_batch(std::vector<Batch>& batches, VkDescriptorSet texture, uint32_t instance, bool blend) {
    if (batches.empty() || batches.back().texture != texture || batches.back().blend != blend)
        batches.push_back({texture, instance, 0, blend});
    ++batches.back().count;
}

void SpritePass::draw(VkCommandBuffer cmd, int frame, uint32_t shader, Target target, uint32_t settings) const {
    settings_.bind(cmd, layout_, frame, settings);
    draw(cmd, frame, shaders_[shader].cutout[size_t(target)], batches_, false);
    draw(cmd, frame, shaders_[shader].blend[size_t(target)], batches_, true);
}

void SpritePass::draw(VkCommandBuffer cmd, int frame, VkPipeline pipeline, const std::vector<Batch>& batches,
                      bool blend) const {
    bool bound = false;
    for (const Batch& b : batches) {
        if (b.blend != blend) continue;
        if (!bound) {
            const VkDeviceSize offset = 0;
            const VkDescriptorSet lighting = lighting_.set(frame);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &lighting, 0, nullptr);
            vkCmdBindVertexBuffers(cmd, 0, 1, &instances_[frame].handle, &offset);
            bound = true;
        }
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &b.texture, 0, nullptr);
        vkCmdDraw(cmd, 4, b.count, 0, b.first);
    }
}

} // namespace mist
