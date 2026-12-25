// The settings in which the engine's graphics pipelines differ.
#pragma once

#include "gpu.h"

#include <vector>

namespace mist {

struct PipelineDesc {
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkShaderModule module = VK_NULL_HANDLE;
    const char* vertex = nullptr;
    const char* fragment = nullptr;
    VkVertexInputBindingDescription binding{};
    std::vector<VkVertexInputAttributeDescription> attributes;
    VkPrimitiveTopology topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkFormat color_format = VK_FORMAT_UNDEFINED; // undefined: no colour target
    VkFormat depth_format = VK_FORMAT_UNDEFINED;
    bool blend = false;
    bool dynamic_cull = false; // cull mode and front face are set while drawing; otherwise both sides are drawn
};

// The viewport and scissor are always set while drawing.
VkPipeline create_pipeline(const Gpu& gpu, const PipelineDesc& desc);

VkShaderModule create_shader(const Gpu& gpu, const uint32_t* code, size_t bytes);

// Sets 0 and 1, and the push constants, which start at 0.
VkPipelineLayout create_pipeline_layout(const Gpu& gpu, VkDescriptorSetLayout set0, VkDescriptorSetLayout set1,
                                        VkShaderStageFlags push_stages, uint32_t push_bytes);

} // namespace mist
