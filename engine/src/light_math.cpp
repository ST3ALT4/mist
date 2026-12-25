#include "light_math.h"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace mist {

SunBasis sun_basis(vec3 direction) {
    const float length = glm::length(direction);
    SunBasis sun;
    sun.to_sun = length > 0 ? -direction / length : vec3(0, 1, 0);
    const vec3 flat(sun.to_sun.x, 0, sun.to_sun.z);
    const float flat_length = glm::length(flat);
    sun.side = flat_length > 1e-4f ? flat / flat_length : vec3(0, 0, 1);
    sun.right = glm::cross(vec3(0, 1, 0), sun.side);
    return sun;
}

ShadowFit fit_shadow(const Camera& camera, float aspect, const SunBasis& sun, int map_size) {
    // The smallest sphere around the view from the eye to a little beyond the
    // target. A sphere, because it stays the same size while the camera turns.
    constexpr float kReach = 2.2f; // in camera distances
    const float reach = std::max(camera.distance * kReach, 1.0f);
    const float tan_y = std::tan(camera.fov * 0.5f);
    const float corner = tan_y * tan_y * (1 + aspect * aspect); // squared slope of the view's corner rays
    const float ahead = reach * std::min((1 + corner) * 0.5f, 1.0f);
    float radius = reach * (corner < 1 ? (1 + corner) * 0.5f : std::sqrt(corner));
    // In steps, so that a slow zoom does not rescale the texels every frame.
    radius = std::exp2(std::ceil(std::log2(radius) * 8) / 8);

    const vec3 eye = camera.target - camera.forward() * camera.distance;
    const vec3 center = eye + camera.forward() * ahead;
    const vec3 up = glm::cross(sun.to_sun, sun.right);
    const float texel = 2 * radius / float(map_size);
    const float x = std::floor(glm::dot(center, sun.right) / texel) * texel;
    const float y = std::floor(glm::dot(center, up) / texel) * texel;
    // Reaches far toward the sun, to catch tall things outside the view.
    const float near = glm::dot(center, sun.to_sun) + 4 * radius;
    const float depth = 5 * radius;

    mat4 m(1);
    for (int i = 0; i < 3; ++i) {
        m[i][0] = sun.right[i] / radius;
        m[i][1] = up[i] / radius;
        m[i][2] = -sun.to_sun[i] / depth;
    }
    m[3] = vec4(-x / radius, -y / radius, near / depth, 1);
    return {m, texel};
}

CasterCard caster_card(const SunBasis& sun, vec3 camera_right) {
    // Under a high sun an upright card would cast a mere line, so lean it back
    // until its shadow is at least this long.
    constexpr float kMinLength = 0.35f;
    const float length = glm::length(vec2(sun.to_sun.x, sun.to_sun.z)) / std::max(sun.to_sun.y, 1e-3f);
    CasterCard card;
    card.up = vec3(0, 1, 0) - sun.side * std::max(kMinLength - length, 0.0f);
    // Keep the sprite's left and right where the camera sees them.
    card.right = glm::dot(sun.right, camera_right) < 0 ? -sun.right : sun.right;
    return card;
}

void pick_lights(std::vector<PlacedLight>& lights, vec3 target) {
    // How large and bright a light looks from the target. Unlike the light that
    // arrives there, this also ranks lights that do not reach it.
    auto weight = [&](const PlacedLight& l) {
        const vec3 d = l.position - target;
        const float brightness = std::max({l.light.color.r, l.light.color.g, l.light.color.b});
        return brightness * l.light.radius * l.light.radius / std::max(glm::dot(d, d), 1.0f);
    };
    std::erase_if(lights, [&](const PlacedLight& l) { return !(l.light.radius > 0 && weight(l) > 0); });
    // Equal weights fall back to position: the order of entities may change.
    auto key = [&](const PlacedLight& l) {
        return std::tuple(-weight(l), l.position.x, l.position.y, l.position.z);
    };
    std::stable_sort(lights.begin(), lights.end(),
                     [&](const PlacedLight& a, const PlacedLight& b) { return key(a) < key(b); });
    if (lights.size() > size_t(kMaxPointLights)) lights.resize(kMaxPointLights);
}

} // namespace mist
