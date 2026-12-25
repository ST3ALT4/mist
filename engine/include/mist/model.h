// 3D models: static meshes loaded from glTF files.
#pragma once

#include <mist/components.h>

namespace mist {

// Handle to a loaded model, from Engine::load_model. The default handle is none, which is
// neither seen nor solid.
struct Model {
    uint32_t id = 0;
};

// Draws a model at the entity's Transform.
struct Mesh {
    Model model{};
    vec4 color{1}; // linear RGB, multiplied with the model's own colours; alpha only matters to masked materials
};

} // namespace mist
