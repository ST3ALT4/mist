#include "settings_buffer.h"

#include <cstring>

namespace mist {

SettingsBuffer::SettingsBuffer(Gpu& gpu) : gpu_(gpu) {
    VkDescriptorSetLayoutBinding binding{};
    binding.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    binding.descriptorCount = 1;
    binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo layout{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    layout.bindingCount = 1;
    layout.pBindings = &binding;
    check(vkCreateDescriptorSetLayout(gpu_.device, &layout, nullptr, &layout_), "vkCreateDescriptorSetLayout");

    const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, kFramesInFlight};
    VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pool.maxSets = kFramesInFlight;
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

SettingsBuffer::~SettingsBuffer() {
    for (Buffer& b : buffers_) gpu_.destroy(b);
    vkDestroyDescriptorPool(gpu_.device, pool_, nullptr);
    vkDestroyDescriptorSetLayout(gpu_.device, layout_, nullptr);
}

uint8_t* SettingsBuffer::add() {
    data_.resize(data_.size() + kSettingsBytes);
    return data_.data() + data_.size() - kSettingsBytes;
}

void SettingsBuffer::upload(int frame) {
    if (data_.empty()) return;
    Buffer& buffer = buffers_[frame];
    if (buffer.size < data_.size()) {
        gpu_.destroy(buffer);
        buffer = gpu_.create_buffer(data_.size() * 2, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
        const VkDescriptorBufferInfo info{buffer.handle, 0, kSettingsBytes};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = sets_[frame];
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
        write.pBufferInfo = &info;
        vkUpdateDescriptorSets(gpu_.device, 1, &write, 0, nullptr);
    }
    std::memcpy(buffer.mapped, data_.data(), data_.size());
    check(vmaFlushAllocation(gpu_.allocator, buffer.allocation, 0, data_.size()), "flush");
}

void SettingsBuffer::bind(VkCommandBuffer cmd, VkPipelineLayout layout, int frame, uint32_t block) const {
    const uint32_t offset = block * kSettingsBytes;
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 2, 1, &sets_[frame], 1, &offset);
}

} // namespace mist
