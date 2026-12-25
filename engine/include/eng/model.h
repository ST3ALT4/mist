// 3D models: static meshes loaded from glTF files.
#pragma once

#include <eng/components.h>

namespace eng {

// Handle to a loaded model, from Engine::load_model. The default handle is invalid.
struct Model {
    uint32_t id = UINT32_MAX;
};

// Draws a model at the entity's Transform.
struct Mesh {
    Model model{};
    vec4 color{1}; // linear RGB, multiplied with the model's own colours; alpha only matters to masked materials
};

} // namespace eng
