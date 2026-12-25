// Keeps the loaded models and draws them.
#pragma once

#include "gltf.h"
#include "lighting.h"
#include "textures.h"

#include <vector>

namespace mist {

class MeshPass {
public:
    MeshPass(Gpu& gpu, Textures& textures, const Lighting& lighting);
    ~MeshPass();
    MeshPass(const MeshPass&) = delete;
    MeshPass& operator=(const MeshPass&) = delete;

    Model create(const ModelData& data);

    void submit(const Transform& transform, const Mesh& mesh); // throws if the model handle is invalid
    void clear() { items_.clear(); }

    void draw(VkCommandBuffer cmd, int frame) const { draw(cmd, frame, opaque_, masked_); }
    void draw_shadows(VkCommandBuffer cmd, int frame) const { draw(cmd, frame, shadow_opaque_, shadow_masked_); }

private:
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
    };
    struct Item {
        mat4 transform;
        vec4 color;
        uint32_t model;
        bool mirrored;
    };
    void draw(VkCommandBuffer cmd, int frame, VkPipeline opaque, VkPipeline masked) const;

    Gpu& gpu_;
    Textures& textures_;
    const Lighting& lighting_;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkPipeline opaque_ = VK_NULL_HANDLE;
    VkPipeline masked_ = VK_NULL_HANDLE;
    VkPipeline shadow_opaque_ = VK_NULL_HANDLE;
    VkPipeline shadow_masked_ = VK_NULL_HANDLE;
    std::vector<Entry> models_;
    std::vector<Item> items_;
};

} // namespace mist
