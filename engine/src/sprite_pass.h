// Draws sprites as instanced quads.
#pragma once

#include "textures.h"

#include <array>
#include <vector>

namespace eng {

class SpritePass {
public:
    SpritePass(Gpu& gpu, Textures& textures);
    ~SpritePass();
    SpritePass(const SpritePass&) = delete;
    SpritePass& operator=(const SpritePass&) = delete;

    void submit(const Transform& transform, const Sprite& sprite) { items_.push_back({transform, sprite}); }
    void clear() { items_.clear(); }

    // Sorts and uploads what was submitted. The GPU must be done with this frame slot.
    void prepare(const Camera& camera, int frame);
    // Two halves, so that other opaque geometry can go between them.
    void draw_opaque(VkCommandBuffer cmd, int frame, const mat4& view_proj) const;
    void draw_blended(VkCommandBuffer cmd, int frame, const mat4& view_proj) const;

private:
    struct Item {
        Transform transform;
        Sprite sprite;
    };
    struct Instance {
        vec3 origin, right, up;
        vec4 uv;
        uint32_t color;
    };
    struct Batch {
        VkDescriptorSet texture;
        uint32_t first, count;
        bool blend;
    };
    VkPipeline create_pipeline(VkShaderModule module, const char* fragment_entry, bool blend);
    void draw(VkCommandBuffer cmd, int frame, const mat4& view_proj, bool blend) const;

    Gpu& gpu_;
    Textures& textures_;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkPipeline cutout_ = VK_NULL_HANDLE;
    VkPipeline blend_ = VK_NULL_HANDLE;
    std::array<Buffer, kFramesInFlight> instances_{};
    std::vector<Item> items_;
    std::vector<Batch> batches_;
};

} // namespace eng
