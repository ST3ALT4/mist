#include "canvas.h"

#include "pipeline.h"

#include <iterator>

namespace mist {

Canvas::Canvas(Gpu& gpu) : gpu_(gpu) {
    for (const VkFilter filter : {VK_FILTER_LINEAR, VK_FILTER_NEAREST}) {
        VkSamplerCreateInfo info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        info.magFilter = info.minFilter = filter;
        info.addressModeU = info.addressModeV = info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        check(vkCreateSampler(gpu_.device, &info, nullptr, &samplers_[filter == VK_FILTER_NEAREST]), "vkCreateSampler");
    }

    VkDescriptorSetLayoutBinding bindings[2]{};
    for (uint32_t i = 0; i < 2; ++i) {
        bindings[i].binding = i;
        bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[i].descriptorCount = 1;
        bindings[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    VkDescriptorSetLayoutCreateInfo layout{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    layout.bindingCount = uint32_t(std::size(bindings));
    layout.pBindings = bindings;
    check(vkCreateDescriptorSetLayout(gpu_.device, &layout, nullptr, &layout_), "vkCreateDescriptorSetLayout");

    const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4};
    VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pool.maxSets = 2;
    pool.poolSizeCount = 1;
    pool.pPoolSizes = &size;
    check(vkCreateDescriptorPool(gpu_.device, &pool, nullptr, &pool_), "descriptor pool");
    for (VkDescriptorSet& set : sets_) {
        VkDescriptorSetAllocateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        info.descriptorPool = pool_;
        info.descriptorSetCount = 1;
        info.pSetLayouts = &layout_;
        check(vkAllocateDescriptorSets(gpu_.device, &info, &set), "vkAllocateDescriptorSets");
    }
}

Canvas::~Canvas() {
    destroy_images();
    vkDestroyDescriptorPool(gpu_.device, pool_, nullptr);
    vkDestroyDescriptorSetLayout(gpu_.device, layout_, nullptr);
    for (VkSampler s : samplers_) vkDestroySampler(gpu_.device, s, nullptr);
}

void Canvas::destroy_images() {
    for (Image& i : colors_) gpu_.destroy(i);
    gpu_.destroy(depth_);
}

void Canvas::require(VkExtent2D extent, bool second) {
    const bool resize = extent.width != extent_.width || extent.height != extent_.height;
    if (!resize && (!second || colors_[1].handle)) return;
    // Rare: when the window or the style changes.
    vkDeviceWaitIdle(gpu_.device);
    if (resize) destroy_images();
    extent_ = extent;
    if (!depth_.handle)
        depth_ = gpu_.create_image(extent, gpu_.depth_format,
                                   VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                   VK_IMAGE_ASPECT_DEPTH_BIT, false);
    for (int i = 0; i < (second ? 2 : 1); ++i) {
        if (colors_[i].handle) continue;
        colors_[i] = gpu_.create_image(extent, kCanvasFormat,
                                       VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                       VK_IMAGE_ASPECT_COLOR_BIT, false);
        const VkDescriptorImageInfo images[] = {
            {samplers_[0], colors_[i].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {samplers_[1], depth_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = sets_[i];
        write.descriptorCount = uint32_t(std::size(images)); // runs on from binding 0 to binding 1
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = images;
        vkUpdateDescriptorSets(gpu_.device, 1, &write, 0, nullptr);
    }
}

} // namespace mist
