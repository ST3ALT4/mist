// Draws sprites as instanced quads.
#pragma once

#include "lighting.h"
#include "textures.h"

#include <array>
#include <vector>

namespace mist {

class SpritePass {
public:
    SpritePass(Gpu& gpu, Textures& textures, const Lighting& lighting);
    ~SpritePass();
    SpritePass(const SpritePass&) = delete;
    SpritePass& operator=(const SpritePass&) = delete;

    void submit(const Transform& transform, const Sprite& sprite) { items_.push_back({transform, sprite}); }
    void clear() { items_.clear(); }

    // Sorts and uploads what was submitted. The GPU must be done with this frame slot.
    void prepare(const Camera& camera, const Sun& sun, int frame);
    void draw_shadows(VkCommandBuffer cmd, int frame) const { draw(cmd, frame, shadow_, shadow_batches_, false); }
    // Two halves, so that other opaque geometry can go between them.
    void draw_opaque(VkCommandBuffer cmd, int frame) const { draw(cmd, frame, cutout_, batches_, false); }
    void draw_blended(VkCommandBuffer cmd, int frame) const { draw(cmd, frame, blend_, batches_, true); }

private:
    struct Item {
        Transform transform;
        Sprite sprite;
    };
    struct Instance {
        vec3 origin, right, up;
        vec4 uv;
        uint32_t color;
        vec3 pivot; // z: how it is lit, see shaders/sprite.slang
    };
    struct Batch {
        VkDescriptorSet texture;
        uint32_t first, count;
        bool blend;
    };
    static void add_to_batch(std::vector<Batch>& batches, VkDescriptorSet texture, uint32_t instance, bool blend);
    void draw(VkCommandBuffer cmd, int frame, VkPipeline pipeline, const std::vector<Batch>& batches, bool blend) const;

    Gpu& gpu_;
    Textures& textures_;
    const Lighting& lighting_;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkPipeline cutout_ = VK_NULL_HANDLE;
    VkPipeline blend_ = VK_NULL_HANDLE;
    VkPipeline shadow_ = VK_NULL_HANDLE;
    std::array<Buffer, kFramesInFlight> instances_{};
    std::vector<Item> items_;
    std::vector<Batch> batches_;
    std::vector<Batch> shadow_batches_;
};

} // namespace mist
