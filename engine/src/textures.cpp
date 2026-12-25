#include "textures.h"

#include "log.h"

#include <cstring>
#include <stdexcept>

namespace mist {

Textures::Textures(Gpu& gpu) : gpu_(gpu) {
    for (int i = 0; i < 2; ++i) {
        const VkFilter filter = Filter(i) == Filter::Nearest ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
        VkSamplerCreateInfo info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        info.magFilter = info.minFilter = filter;
        info.addressModeU = info.addressModeV = info.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        check(vkCreateSampler(gpu_.device, &info, nullptr, &samplers_[i]), "vkCreateSampler");
    }

    VkDescriptorSetLayoutBinding binding{};
    binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    binding.descriptorCount = 1;
    binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo set{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    set.bindingCount = 1;
    set.pBindings = &binding;
    check(vkCreateDescriptorSetLayout(gpu_.device, &set, nullptr, &layout_), "vkCreateDescriptorSetLayout");

    const uint8_t white[4] = {255, 255, 255, 255};
    white_ = create(1, 1, white, Filter::Nearest);
}

Textures::~Textures() {
    entries_.each([&](Entry& e) { gpu_.destroy(e.image); });
    for (VkDescriptorPool pool : pools_) vkDestroyDescriptorPool(gpu_.device, pool, nullptr);
    vkDestroyDescriptorSetLayout(gpu_.device, layout_, nullptr);
    for (VkSampler s : samplers_) vkDestroySampler(gpu_.device, s, nullptr);
}

VkDescriptorSet Textures::set(Texture texture) const {
    if (const Entry* e = entries_.find(texture.id)) return e->set;
    if (texture.id) warn_once("a texture that is no longer loaded was to be drawn");
    return entries_.find(white_.id)->set;
}

void Textures::destroy(Texture texture) {
    if (std::optional<Entry> e = entries_.take(texture.id)) {
        gpu_.destroy(e->image);
        free_sets_.push_back(e->set);
    }
}

VkDescriptorSet Textures::allocate_set() {
    constexpr uint32_t kSetsPerPool = 256;
    if (!free_sets_.empty()) {
        const VkDescriptorSet set = free_sets_.back();
        free_sets_.pop_back();
        return set;
    }
    if (sets_++ % kSetsPerPool == 0) {
        const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kSetsPerPool};
        VkDescriptorPoolCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        info.maxSets = kSetsPerPool;
        info.poolSizeCount = 1;
        info.pPoolSizes = &size;
        check(vkCreateDescriptorPool(gpu_.device, &info, nullptr, &pools_.emplace_back()), "descriptor pool");
    }
    VkDescriptorSetAllocateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    info.descriptorPool = pools_.back();
    info.descriptorSetCount = 1;
    info.pSetLayouts = &layout_;
    VkDescriptorSet set;
    check(vkAllocateDescriptorSets(gpu_.device, &info, &set), "vkAllocateDescriptorSets");
    return set;
}

Texture Textures::create(int width, int height, const uint8_t* rgba, Filter filter) {
    if (width <= 0 || height <= 0) throw std::runtime_error("texture has no pixels");
    const VkExtent2D extent{uint32_t(width), uint32_t(height)};
    const VkDeviceSize bytes = VkDeviceSize(width) * height * 4;
    Buffer staging = gpu_.create_buffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    std::memcpy(staging.mapped, rgba, bytes);
    check(vmaFlushAllocation(gpu_.allocator, staging.allocation, 0, bytes), "flush");

    Entry texture;
    texture.image = gpu_.create_image(extent, VK_FORMAT_R8G8B8A8_SRGB,
                                      VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                                      VK_IMAGE_ASPECT_COLOR_BIT, false);

    // Blocks until the copy is done: simple, and fine while loading.
    gpu_.run_now([&](VkCommandBuffer cmd) {
        barrier(cmd, texture.image.handle, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_COPY_BIT,
                VK_ACCESS_2_TRANSFER_WRITE_BIT);
        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {extent.width, extent.height, 1};
        vkCmdCopyBufferToImage(cmd, staging.handle, texture.image.handle, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                               &copy);
        barrier(cmd, texture.image.handle, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    });
    gpu_.destroy(staging);

    texture.set = allocate_set();
    const VkDescriptorImageInfo image{samplers_[size_t(filter)], texture.image.view,
                                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = texture.set;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = &image;
    vkUpdateDescriptorSets(gpu_.device, 1, &write, 0, nullptr);

    return Texture{entries_.add(texture)};
}

} // namespace mist
