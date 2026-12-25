// Turns a glTF file into plain vertex data. Knows nothing about the GPU.
#pragma once

#include "assets.h"

#include <mist/mist.h>

#include <functional>
#include <string>
#include <vector>

namespace mist {

struct ModelData {
    struct Vertex {
        vec3 position, normal;
        vec2 uv;
    };
    // The triangles that share a material.
    struct Part {
        std::vector<uint32_t> indices;
        vec4 color{1};
        int image = -1; // into images; -1 is plain white
        Filter filter = Filter::Nearest;
        float alpha_cutoff = 0; // 0 is opaque
        bool double_sided = false;
    };
    std::vector<Vertex> vertices;
    std::vector<Part> parts;
    std::vector<Pixels> images;
    std::vector<vec3> solid; // three corners for each triangle to collide with; see Collider::mesh
};

// `path` is the .gltf or .glb file. `read` returns the contents of a file, and is
// called for `path` and for the files it refers to. Throws if anything is missing,
// broken, or would be drawn wrongly because the engine does not support it.
ModelData load_gltf(const std::string& path, const std::function<std::vector<uint8_t>(const std::string&)>& read);

} // namespace mist
