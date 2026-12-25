// The arithmetic behind lighting. Knows nothing about the GPU.
#pragma once

#include <mist/mist.h>

#include <vector>

namespace mist {

struct SunBasis {
    vec3 to_sun;
    vec3 side;  // horizontal, toward the sun
    vec3 right; // horizontal, across the light
};
SunBasis sun_basis(vec3 direction);

struct ShadowFit {
    mat4 view_proj; // world to the shadow map's clip space
    float texel;    // size of a shadow map pixel in the world
};
// Covers what the camera sees around its target. Its size depends only on the lens
// and distance, and it moves in whole texels, so shadow edges do not crawl.
ShadowFit fit_shadow(const Camera& camera, float aspect, const SunBasis& sun, int map_size);

// Edges, each for a size of 1, of the upright card that casts a standing sprite's shadow.
struct CasterCard {
    vec3 right, up;
};
CasterCard caster_card(const SunBasis& sun, vec3 camera_right);

struct PlacedLight {
    vec3 position;
    PointLight light;
};
// Leaves the kMaxPointLights that matter most at `target`, most important first.
void pick_lights(std::vector<PlacedLight>& lights, vec3 target);

} // namespace mist
