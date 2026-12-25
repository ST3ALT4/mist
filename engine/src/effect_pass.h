// Draws effects: shaders that turn one picture into the next.
#pragma once

#include "canvas.h"
#include "lighting.h"
#include "pipeline.h"
#include "settings_buffer.h"

#include <span>
#include <vector>

namespace mist {

class EffectPass {
public:
    EffectPass(Gpu& gpu, const Lighting& lighting, const Canvas& canvas, const SettingsBuffer& settings);
    ~EffectPass();
    EffectPass(const EffectPass&) = delete;
    EffectPass& operator=(const EffectPass&) = delete;

    // Replaces the effect if there is one with this id; the GPU must be idle then.
    // Otherwise `id` must be the next one.
    void set_shader(uint32_t id, std::span<const uint32_t> spirv);
    // Reads the canvas image `from`.
    void draw(VkCommandBuffer cmd, int frame, uint32_t id, Target target, int from, uint32_t settings) const;

private:
    Gpu& gpu_;
    const Lighting& lighting_;
    const Canvas& canvas_;
    const SettingsBuffer& settings_;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    std::vector<PerTarget> pipelines_;
};

} // namespace mist
