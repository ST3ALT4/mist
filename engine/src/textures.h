// All loaded textures, each with a descriptor set ready to bind.
#pragma once

#include "gpu.h"
#include "slots.h"

#include <mist/components.h>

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

    void destroy(Texture texture); // the GPU must be idle

    // One combined image sampler at binding 0, for the fragment stage.
    VkDescriptorSetLayout layout() const { return layout_; }
    VkDescriptorSet set(Texture texture) const; // white if there is no such texture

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
    std::vector<VkDescriptorSet> free_sets_;
    uint32_t sets_ = 0; // allocated so far
    Slots<Entry> entries_;
    Texture white_;
};

} // namespace mist
