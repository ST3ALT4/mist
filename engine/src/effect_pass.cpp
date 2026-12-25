#include "effect_pass.h"

namespace mist {

EffectPass::EffectPass(Gpu& gpu, const Lighting& lighting, const Canvas& canvas, const SettingsBuffer& settings)
    : gpu_(gpu), lighting_(lighting), canvas_(canvas), settings_(settings) {
    layout_ = create_pipeline_layout(gpu_, {lighting_.layout(), canvas_.layout(), settings_.layout()}, 0, 0);
}

EffectPass::~EffectPass() {
    for (PerTarget& p : pipelines_) destroy(gpu_, p);
    vkDestroyPipelineLayout(gpu_.device, layout_, nullptr);
}

void EffectPass::set_shader(uint32_t id, std::span<const uint32_t> spirv) {
    PipelineDesc desc;
    desc.layout = layout_;
    desc.module = create_shader(gpu_, spirv.data(), spirv.size_bytes());
    desc.vertex = "vs_main";
    desc.fragment = "fs_main";
    const PerTarget made = create_per_target(gpu_, desc);
    vkDestroyShaderModule(gpu_.device, desc.module, nullptr);
    if (id == pipelines_.size()) pipelines_.emplace_back();
    destroy(gpu_, pipelines_[id]);
    pipelines_[id] = made;
}

void EffectPass::draw(VkCommandBuffer cmd, int frame, uint32_t id, Target target, int from, uint32_t settings) const {
    const VkDescriptorSet sets[] = {lighting_.set(frame), canvas_.set(from)};
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelines_[id][size_t(target)]);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 2, sets, 0, nullptr);
    settings_.bind(cmd, layout_, frame, settings);
    vkCmdDraw(cmd, 3, 1, 0, 0);
}

} // namespace mist
