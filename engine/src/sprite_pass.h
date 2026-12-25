// Draws sprites as instanced quads.
#pragma once

#include "lighting.h"
#include "pipeline.h"
#include "settings_buffer.h"
#include "textures.h"

#include <array>
#include <span>
#include <vector>

namespace mist {

class SpritePass {
public:
    SpritePass(Gpu& gpu, Textures& textures, const Lighting& lighting, const SettingsBuffer& settings);
    ~SpritePass();
    SpritePass(const SpritePass&) = delete;
    SpritePass& operator=(const SpritePass&) = delete;

    // As in MeshPass.
    void set_shader(uint32_t id, std::span<const uint32_t> spirv);

    void submit(const Transform& transform, const Sprite& sprite) { items_.push_back({transform, sprite}); }
    void clear() { items_.clear(); }

    // Sorts and uploads what was submitted. The GPU must be done with this frame slot.
    void prepare(const Camera& camera, const Sun& sun, int frame);
    void draw_shadows(VkCommandBuffer cmd, int frame) const { draw(cmd, frame, shadow_, shadow_batches_, false); }
    // `settings` is a block of the SettingsBuffer.
    void draw(VkCommandBuffer cmd, int frame, uint32_t shader, Target target, uint32_t settings) const;

private:
    struct Shader {
        PerTarget cutout{}, blend{};
    };
    struct Item {
        Transform transform;
        Sprite sprite;
    };
    struct Instance {
        vec3 origin, right, up;
        vec4 uv;
        uint32_t color;
        vec3 pivot; // z: how it is lit, the Kind in shaders/mist/surface.slang
    };
    struct Batch {
        VkDescriptorSet texture;
        uint32_t first, count;
        bool blend;
    };
    PipelineDesc describe() const; // what all pipelines of this pass share
    static void add_to_batch(std::vector<Batch>& batches, VkDescriptorSet texture, uint32_t instance, bool blend);
    void draw(VkCommandBuffer cmd, int frame, VkPipeline pipeline, const std::vector<Batch>& batches, bool blend) const;

    Gpu& gpu_;
    Textures& textures_;
    const Lighting& lighting_;
    const SettingsBuffer& settings_;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    std::vector<Shader> shaders_;
    VkPipeline shadow_ = VK_NULL_HANDLE;
    std::array<Buffer, kFramesInFlight> instances_{};
    std::vector<Item> items_;
    std::vector<Batch> batches_;
    std::vector<Batch> shadow_batches_;
};

} // namespace mist
