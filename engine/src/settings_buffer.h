// Hands the settings of a frame's shaders to the GPU: descriptor set 2 of the passes.
#pragma once

#include "gpu.h"
#include "settings.h"

#include <array>
#include <vector>

namespace mist {

class SettingsBuffer {
public:
    explicit SettingsBuffer(Gpu& gpu);
    ~SettingsBuffer();
    SettingsBuffer(const SettingsBuffer&) = delete;
    SettingsBuffer& operator=(const SettingsBuffer&) = delete;

    void clear() { data_.clear(); }
    // Room for one block of kSettingsBytes, valid until the next call. Its number is count() - 1.
    uint8_t* add();
    uint32_t count() const { return uint32_t(data_.size() / kSettingsBytes); }
    // The GPU must be done with this frame slot.
    void upload(int frame);
    void bind(VkCommandBuffer cmd, VkPipelineLayout layout, int frame, uint32_t block) const;

    VkDescriptorSetLayout layout() const { return layout_; }

private:
    Gpu& gpu_;
    VkDescriptorSetLayout layout_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, kFramesInFlight> sets_{};
    std::array<Buffer, kFramesInFlight> buffers_{};
    std::vector<uint8_t> data_;
};

} // namespace mist
