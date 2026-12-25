// The camera, light and shadow data that every pass reads, and the shadow map.
#pragma once

#include "gpu.h"
#include "light_math.h"

#include <array>
#include <vector>

namespace mist {

class Lighting {
public:
    explicit Lighting(Gpu& gpu);
    ~Lighting();
    Lighting(const Lighting&) = delete;
    Lighting& operator=(const Lighting&) = delete;

    void submit(vec3 position, const PointLight& light) { lights_.push_back({position, light}); }
    void clear() { lights_.clear(); }

    // Uploads the frame's data. The GPU must be done with this frame slot.
    void prepare(const Camera& camera, float aspect, const Sun& sun, int frame);
    // Shadow casters are drawn between these two. The map must be cleared and
    // ended even when has_shadows() is false.
    void begin_shadows(VkCommandBuffer cmd) const;
    void end_shadows(VkCommandBuffer cmd) const;
    bool has_shadows() const { return has_shadows_; }

    // Descriptor set 0 of every pass; see shaders/lighting.slang.
    VkDescriptorSetLayout layout() const { return layout_; }
    VkDescriptorSet set(int frame) const { return sets_[frame]; }

    static constexpr VkFormat kShadowFormat = VK_FORMAT_D16_UNORM; // every device can draw to and sample this

private:
    Gpu& gpu_;
    Image shadow_map_;
    VkSampler sampler_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout layout_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, kFramesInFlight> sets_{};
    std::array<Buffer, kFramesInFlight> buffers_{};
    std::vector<PlacedLight> lights_;
    bool has_shadows_ = false;
};

} // namespace mist
