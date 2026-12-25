// Where the scene is seen from.
#pragma once

#include <mist/components.h>

#include <optional>

namespace mist {

// Orbits `target`.
struct Camera {
    vec3 target{0};
    float distance = 12.0f;
    float yaw = 0.0f;                   // radians
    float pitch = glm::radians(35.0f);  // radians above the ground
    float fov = glm::radians(40.0f);    // vertical
    static constexpr float near = 0.1f, far = 500.0f; // what is nearer or further is not drawn

    vec3 forward() const;
    mat4 view_proj(float aspect) const;
    // Where a point in the world is on a screen of this size, from its top left. That may
    // be off the screen. Nothing if the point is behind the camera.
    std::optional<vec2> to_screen(vec3 point, vec2 size) const;
    // The direction on the ground that a stick means, as seen on the screen: up is away from
    // the camera. As long as `stick`.
    vec3 on_ground(vec2 stick) const;
};

} // namespace mist
