#include "sprite_pass.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include <glm/gtc/packing.hpp>

#include "sprite.spv.h"

namespace eng {

SpritePass::SpritePass(Gpu& gpu, Textures& textures) : gpu_(gpu), textures_(textures) {
    const VkDescriptorSetLayout set_layout = textures_.layout();
    const VkPushConstantRange push{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(mat4)};
    VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layout.setLayoutCount = 1;
    layout.pSetLayouts = &set_layout;
    layout.pushConstantRangeCount = 1;
    layout.pPushConstantRanges = &push;
    check(vkCreatePipelineLayout(gpu_.device, &layout, nullptr, &layout_), "vkCreatePipelineLayout");

    VkShaderModuleCreateInfo module_info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    module_info.codeSize = sizeof(sprite_spv);
    module_info.pCode = reinterpret_cast<const uint32_t*>(sprite_spv);
    VkShaderModule module;
    check(vkCreateShaderModule(gpu_.device, &module_info, nullptr, &module), "vkCreateShaderModule");
    cutout_ = create_pipeline(module, "fs_cutout", false);
    blend_ = create_pipeline(module, "fs_blend", true);
    vkDestroyShaderModule(gpu_.device, module, nullptr);
}

SpritePass::~SpritePass() {
    for (Buffer& b : instances_) gpu_.destroy(b);
    vkDestroyPipeline(gpu_.device, cutout_, nullptr);
    vkDestroyPipeline(gpu_.device, blend_, nullptr);
    vkDestroyPipelineLayout(gpu_.device, layout_, nullptr);
}

VkPipeline SpritePass::create_pipeline(VkShaderModule module, const char* fragment_entry, bool blend) {
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[0].module = stages[1].module = module;
    stages[0].pName = "vs_main";
    stages[1].pName = fragment_entry;

    const VkVertexInputBindingDescription binding{0, sizeof(Instance), VK_VERTEX_INPUT_RATE_INSTANCE};
    const VkVertexInputAttributeDescription attributes[] = {
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Instance, origin)},
        {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Instance, right)},
        {2, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Instance, up)},
        {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Instance, uv)},
        {4, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Instance, color)},
    };
    VkPipelineVertexInputStateCreateInfo input{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    input.vertexBindingDescriptionCount = 1;
    input.pVertexBindingDescriptions = &binding;
    input.vertexAttributeDescriptionCount = uint32_t(std::size(attributes));
    input.pVertexAttributeDescriptions = attributes;

    VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
    VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    viewport.viewportCount = viewport.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    raster.cullMode = VK_CULL_MODE_NONE;
    raster.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo samples{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    depth.depthTestEnable = VK_TRUE;
    depth.depthWriteEnable = !blend;
    depth.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;

    VkPipelineColorBlendAttachmentState target{};
    target.blendEnable = blend;
    target.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    target.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    // Keeps the window itself opaque.
    target.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    target.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    target.colorWriteMask = 0xF;
    VkPipelineColorBlendStateCreateInfo blending{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    blending.attachmentCount = 1;
    blending.pAttachments = &target;

    const VkDynamicState states[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = states;

    VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachmentFormats = &gpu_.surface_format.format;
    rendering.depthAttachmentFormat = gpu_.depth_format;

    VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    info.pNext = &rendering;
    info.stageCount = 2;
    info.pStages = stages;
    info.pVertexInputState = &input;
    info.pInputAssemblyState = &assembly;
    info.pViewportState = &viewport;
    info.pRasterizationState = &raster;
    info.pMultisampleState = &samples;
    info.pDepthStencilState = &depth;
    info.pColorBlendState = &blending;
    info.pDynamicState = &dynamic;
    info.layout = layout_;
    VkPipeline pipeline;
    check(vkCreateGraphicsPipelines(gpu_.device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline), "pipeline creation");
    return pipeline;
}

void SpritePass::prepare(const Camera& camera, int frame) {
    batches_.clear();
    if (items_.empty()) return;

    const vec3 forward = camera.forward();
    // Opaque first, grouped by texture for few draw calls. Then blended, far to near.
    std::stable_sort(items_.begin(), items_.end(), [&](const Item& a, const Item& b) {
        if (a.sprite.blend != b.sprite.blend) return b.sprite.blend;
        if (!a.sprite.blend) return a.sprite.texture.id < b.sprite.texture.id;
        return glm::dot(a.transform.position, forward) > glm::dot(b.transform.position, forward);
    });

    const VkDeviceSize bytes = items_.size() * sizeof(Instance);
    Buffer& instances = instances_[frame];
    if (instances.size < bytes) {
        gpu_.destroy(instances);
        instances = gpu_.create_buffer(std::max<VkDeviceSize>(bytes * 2, 64 * 1024), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    }

    const vec3 cam_right(std::cos(camera.yaw), 0, -std::sin(camera.yaw));
    const vec3 cam_up = glm::cross(cam_right, forward);
    auto* out = static_cast<Instance*>(instances.mapped);
    for (uint32_t i = 0; i < items_.size(); ++i) {
        const auto& [t, s] = items_[i];
        vec3 right = cam_right, up(0, 1, 0);
        if (s.facing == Facing::Ground) {
            right = vec3(1, 0, 0);
            up = vec3(0, 0, -1);
        } else if (s.facing == Facing::FaceCamera) {
            up = cam_up;
        } else if (s.facing == Facing::Fixed) {
            right = t.rotation * vec3(1, 0, 0);
            up = t.rotation * vec3(0, 1, 0);
        }
        right *= s.size.x * t.scale.x;
        up *= s.size.y * t.scale.y;
        out[i] = {t.position - right * s.pivot.x - up * s.pivot.y, right, up, s.uv, glm::packUnorm4x8(s.color)};

        const VkDescriptorSet texture = textures_.set(s.texture);
        if (batches_.empty() || batches_.back().texture != texture || batches_.back().blend != s.blend)
            batches_.push_back({texture, i, 0, s.blend});
        ++batches_.back().count;
    }
    check(vmaFlushAllocation(gpu_.allocator, instances.allocation, 0, bytes), "flush");
}

void SpritePass::draw_opaque(VkCommandBuffer cmd, int frame, const mat4& view_proj) const {
    draw(cmd, frame, view_proj, false);
}

void SpritePass::draw_blended(VkCommandBuffer cmd, int frame, const mat4& view_proj) const {
    draw(cmd, frame, view_proj, true);
}

void SpritePass::draw(VkCommandBuffer cmd, int frame, const mat4& view_proj, bool blend) const {
    bool bound = false;
    for (const Batch& b : batches_) {
        if (b.blend != blend) continue;
        if (!bound) {
            const VkDeviceSize offset = 0;
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, blend ? blend_ : cutout_);
            vkCmdPushConstants(cmd, layout_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(mat4), &view_proj);
            vkCmdBindVertexBuffers(cmd, 0, 1, &instances_[frame].handle, &offset);
            bound = true;
        }
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &b.texture, 0, nullptr);
        vkCmdDraw(cmd, 4, b.count, 0, b.first);
    }
}

} // namespace eng
