// Keeps the loaded models and draws them.
#pragma once

#include "gltf.h"
#include "lighting.h"
#include "pipeline.h"
#include "settings_buffer.h"
#include "textures.h"

#include <span>
#include <vector>

namespace mist {

class MeshPass {
public:
    MeshPass(Gpu& gpu, Textures& textures, const Lighting& lighting, const SettingsBuffer& settings);
    ~MeshPass();
    MeshPass(const MeshPass&) = delete;
    MeshPass& operator=(const MeshPass&) = delete;

    // A compiled surface shader. Replaces the one with this id if there is one; the GPU
    // must be idle then. Otherwise `id` must be the next one.
    void set_shader(uint32_t id, std::span<const uint32_t> spirv);

    Model create(const ModelData& data);
    void destroy(Model model); // the GPU must be idle

    void submit(const Transform& transform, const Mesh& mesh);
    void clear() { items_.clear(); }

    // `settings` is a block of the SettingsBuffer.
    void draw(VkCommandBuffer cmd, int frame, uint32_t shader, Target target, uint32_t settings) const;
    void draw_shadows(VkCommandBuffer cmd, int frame) const { draw(cmd, frame, shadow_opaque_, shadow_masked_); }

private:
    struct Shader {
        PerTarget opaque{}, masked{};
    };
    struct Part {
        uint32_t first_index, index_count;
        VkDescriptorSet texture;
        vec4 color;
        float alpha_cutoff;
        bool double_sided;
    };
    struct Entry {
        Buffer vertices, indices;
        std::vector<Part> parts;
        std::vector<Texture> textures;
    };
    struct Item {
        mat4 transform;
        vec4 color;
        Model model;
        bool mirrored;
    };
    PipelineDesc describe() const; // what all pipelines of this pass share
    void draw(VkCommandBuffer cmd, int frame, VkPipeline opaque, VkPipeline masked) const;

    Gpu& gpu_;
    Textures& textures_;
    const Lighting& lighting_;
    const SettingsBuffer& settings_;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    std::vector<Shader> shaders_;
    VkPipeline shadow_opaque_ = VK_NULL_HANDLE;
    VkPipeline shadow_masked_ = VK_NULL_HANDLE;
    Slots<Entry> models_;
    std::vector<Item> items_;
};

} // namespace mist
