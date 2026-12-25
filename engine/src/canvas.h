// The images a scene is drawn into when effects follow, and that effects read.
#pragma once

#include "gpu.h"

#include <array>

namespace mist {

class Canvas {
public:
    explicit Canvas(Gpu& gpu);
    ~Canvas();
    Canvas(const Canvas&) = delete;
    Canvas& operator=(const Canvas&) = delete;

    // Makes the images if there are none of this size. The second colour image is only
    // needed by a style with several effects.
    void require(VkExtent2D extent, bool second);

    VkExtent2D extent() const { return extent_; }
    const Image& color(int index) const { return colors_[index]; }
    const Image& depth() const { return depth_; }

    // Descriptor set 1 of effects: one colour image, and the depth.
    VkDescriptorSetLayout layout() const { return layout_; }
    VkDescriptorSet set(int color) const { return sets_[color]; }

private:
    void destroy_images();

    Gpu& gpu_;
    VkExtent2D extent_{};
    std::array<Image, 2> colors_{};
    Image depth_;
    std::array<VkSampler, 2> samplers_{}; // colour, depth
    VkDescriptorSetLayout layout_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, 2> sets_{};
};

} // namespace mist
