#include "mesh_pass.h"

#include "pipeline.h"

#include <cstddef>
#include <stdexcept>

#include <glm/gtc/matrix_transform.hpp>

#include "lit_mesh.spv.h"

namespace mist {
namespace {

// Must match shaders/mesh.slang.
struct Push {
    mat4 model;
    vec4 color;
    float alpha_cutoff;
};
static_assert(sizeof(Push) <= 128); // all that every phone offers
constexpr VkShaderStageFlags kPushStages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

} // namespace

MeshPass::MeshPass(Gpu& gpu, Textures& textures, const Lighting& lighting, const SettingsBuffer& settings)
    : gpu_(gpu), textures_(textures), lighting_(lighting), settings_(settings) {
    layout_ = create_pipeline_layout(gpu_, {lighting_.layout(), textures_.layout(), settings_.layout()}, kPushStages,
                                     sizeof(Push));

    PipelineDesc desc = describe();
    desc.module = create_shader(gpu_, reinterpret_cast<const uint32_t*>(lit_mesh_spv), sizeof(lit_mesh_spv));
    desc.depth_format = Lighting::kShadowFormat;
    desc.vertex = "vs_shadow";
    desc.fragment = "fs_shadow_masked";
    shadow_masked_ = create_pipeline(gpu_, desc);
    desc.attributes.resize(1); // the position is enough
    desc.vertex = "vs_shadow_opaque";
    desc.fragment = "fs_shadow_opaque";
    shadow_opaque_ = create_pipeline(gpu_, desc);
    vkDestroyShaderModule(gpu_.device, desc.module, nullptr);
}

MeshPass::~MeshPass() {
    for (Entry& m : models_) {
        gpu_.destroy(m.vertices);
        gpu_.destroy(m.indices);
    }
    for (Shader& s : shaders_)
        for (PerTarget* p : {&s.opaque, &s.masked}) destroy(gpu_, *p);
    for (VkPipeline p : {shadow_opaque_, shadow_masked_}) vkDestroyPipeline(gpu_.device, p, nullptr);
    vkDestroyPipelineLayout(gpu_.device, layout_, nullptr);
}

PipelineDesc MeshPass::describe() const {
    using Vertex = ModelData::Vertex;
    PipelineDesc desc;
    desc.layout = layout_;
    desc.binding = {0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
    desc.attributes = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, position)},
                       {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, normal)},
                       {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, uv)}};
    desc.dynamic_cull = true;
    return desc;
}

void MeshPass::set_shader(uint32_t id, std::span<const uint32_t> spirv) {
    PipelineDesc desc = describe();
    desc.module = create_shader(gpu_, spirv.data(), spirv.size_bytes());
    desc.depth_format = gpu_.depth_format;
    desc.vertex = "vs_main";
    Shader made;
    desc.fragment = "fs_opaque";
    made.opaque = create_per_target(gpu_, desc);
    desc.fragment = "fs_masked";
    made.masked = create_per_target(gpu_, desc);
    vkDestroyShaderModule(gpu_.device, desc.module, nullptr);
    if (id == shaders_.size()) shaders_.emplace_back();
    destroy(gpu_, shaders_[id].opaque);
    destroy(gpu_, shaders_[id].masked);
    shaders_[id] = made;
}

Model MeshPass::create(const ModelData& data) {
    Entry entry;
    std::vector<uint32_t> indices;
    std::vector<int> texture_ids(data.images.size() * 2, -1); // per image and filter
    for (const ModelData::Part& part : data.parts) {
        Texture texture;
        if (part.image >= 0) {
            int& id = texture_ids[size_t(part.image) * 2 + size_t(part.filter)];
            const Pixels& image = data.images[part.image];
            if (id < 0) id = int(textures_.create(image.width, image.height, image.rgba.data(), part.filter).id);
            texture.id = uint32_t(id);
        }
        entry.parts.push_back({uint32_t(indices.size()), uint32_t(part.indices.size()), textures_.set(texture),
                               part.color, part.alpha_cutoff, part.double_sided});
        indices.insert(indices.end(), part.indices.begin(), part.indices.end());
    }
    entry.vertices = gpu_.create_static_buffer(data.vertices.data(), data.vertices.size() * sizeof(data.vertices[0]),
                                               VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    entry.indices = gpu_.create_static_buffer(indices.data(), indices.size() * sizeof(indices[0]),
                                              VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
    models_.push_back(std::move(entry));
    return Model{uint32_t(models_.size() - 1)};
}

void MeshPass::submit(const Transform& t, const Mesh& mesh) {
    if (mesh.model.id >= models_.size()) throw std::runtime_error("invalid model handle");
    const mat4 world = glm::scale(glm::translate(mat4(1), t.position) * glm::mat4_cast(t.rotation), t.scale);
    items_.push_back({world, mesh.color, mesh.model.id, t.scale.x * t.scale.y * t.scale.z < 0});
}

void MeshPass::draw(VkCommandBuffer cmd, int frame, uint32_t shader, Target target, uint32_t settings) const {
    settings_.bind(cmd, layout_, frame, settings);
    draw(cmd, frame, shaders_[shader].opaque[size_t(target)], shaders_[shader].masked[size_t(target)]);
}

void MeshPass::draw(VkCommandBuffer cmd, int frame, VkPipeline opaque, VkPipeline masked) const {
    const VkDescriptorSet lighting = lighting_.set(frame);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &lighting, 0, nullptr);
    // Opaque parts first: they hide what is behind them at the lowest cost.
    for (const bool mask : {false, true}) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mask ? masked : opaque);
        for (const Item& item : items_) {
            const Entry& model = models_[item.model];
            bool bound = false;
            for (const Part& part : model.parts) {
                if ((part.alpha_cutoff > 0) != mask) continue;
                if (!bound) {
                    const VkDeviceSize offset = 0;
                    vkCmdBindVertexBuffers(cmd, 0, 1, &model.vertices.handle, &offset);
                    vkCmdBindIndexBuffer(cmd, model.indices.handle, 0, VK_INDEX_TYPE_UINT32);
                    vkCmdSetFrontFace(cmd, item.mirrored ? VK_FRONT_FACE_CLOCKWISE : VK_FRONT_FACE_COUNTER_CLOCKWISE);
                    bound = true;
                }
                const Push push{item.transform, item.color * part.color, part.alpha_cutoff};
                vkCmdSetCullMode(cmd, part.double_sided ? VK_CULL_MODE_NONE : VK_CULL_MODE_BACK_BIT);
                vkCmdPushConstants(cmd, layout_, kPushStages, 0, sizeof push, &push);
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &part.texture, 0, nullptr);
                vkCmdDrawIndexed(cmd, part.index_count, 1, part.first_index, 0, 0);
            }
        }
    }
}

} // namespace mist
