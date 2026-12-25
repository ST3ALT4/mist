// Draws the 2D overlay on top of the scene, in order.
#pragma once

#include "glyph_atlas.h"
#include "overlay.h"
#include "textures.h"

#include <array>
#include <span>
#include <vector>

namespace mist {

class OverlayPass {
public:
    OverlayPass(Gpu& gpu, Textures& textures);
    ~OverlayPass();
    OverlayPass(const OverlayPass&) = delete;
    OverlayPass& operator=(const OverlayPass&) = delete;

    // The GPU must be done with this frame slot.
    void prepare(std::span<const OverlayItem> items, const Fonts& fonts, VkExtent2D target, int frame);
    // Copies new glyphs to the GPU. Record it outside of rendering, before draw().
    void upload(VkCommandBuffer cmd, int frame);
    // `with_depth` tells whether what is rendered to has a depth buffer, which is not used.
    void draw(VkCommandBuffer cmd, int frame, bool with_depth) const;

private:
    struct Instance {
        vec2 center, half_size;
        vec4 uv, color;
        vec2 axis, shape;
    };
    struct Batch {
        VkDescriptorSet texture;
        VkRect2D clip;
        uint32_t first, count;
    };
    void create_image();

    Gpu& gpu_;
    Textures& textures_;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    std::array<VkPipeline, 2> pipelines_{}; // without a depth buffer, with one
    vec2 to_clip_{0};
    std::array<Buffer, kFramesInFlight> instances_{};
    std::vector<Batch> batches_;

    GlyphAtlas atlas_;
    std::vector<GlyphKey> keys_;
    int image_size_ = 0;
    Image image_;
    bool fresh_ = false; // the image has no contents yet
    VkSampler sampler_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    VkDescriptorSet set_ = VK_NULL_HANDLE;
    std::array<Buffer, kFramesInFlight> staging_{};
};

} // namespace mist
