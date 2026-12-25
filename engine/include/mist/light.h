// Lights. Colours are linear and may exceed 1.
#pragma once

#include <mist/components.h>

namespace mist {

// Set on Engine. The defaults add up to 1 on flat ground, so that sprites and
// textures in full sunlight show their own colours.
struct Sun {
    vec3 direction{0.5f, -1.0f, -0.4f}; // the way the light travels; any length
    vec3 color{0.75f, 0.70f, 0.62f};    // black turns the sun and its shadows off
    vec3 ambient{0.37f, 0.41f, 0.48f};  // light in the shade
};

// Shines from the entity's Transform, and casts no shadows. Only the
// kMaxPointLights that matter most around the camera's target are used.
struct PointLight {
    vec3 color{1.0f, 0.75f, 0.45f}; // brightness at the centre
    float radius = 5.0f;            // where it has faded to nothing
};

inline constexpr int kMaxPointLights = 8;

} // namespace mist
