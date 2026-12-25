// All loaded textures, each with a descriptor set ready to bind.
#pragma once

#include "gpu.h"

#include <mist/mist.h>

#include <array>
#include <vector>

namespace mist {

class Textures {
public:
    explicit Textures(Gpu& gpu);
    ~Textures();
    Textures(const Textures&) = delete;
    Textures& operator=(const Textures&) = delete;

    // `rgba` holds sRGB pixels, 4 bytes each, top row first.
    Texture create(int width, int height, const uint8_t* rgba, Filter filter);

    // One combined image sampler at binding 0, for the fragment stage.
    VkDescriptorSetLayout layout() const { return layout_; }
    VkDescriptorSet set(Texture texture) const; // throws if the handle is invalid

private:
    struct Entry {
        Image image;
        VkDescriptorSet set;
    };
    VkDescriptorSet allocate_set();

    Gpu& gpu_;
    std::array<VkSampler, 2> samplers_{};
    VkDescriptorSetLayout layout_ = VK_NULL_HANDLE;
    std::vector<VkDescriptorPool> pools_;
    std::vector<Entry> entries_;
};

} // namespace mist
