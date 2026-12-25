#include <mist/mist.h>

#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

namespace mist {

vec3 Camera::forward() const {
    return -vec3(std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw));
}

mat4 Camera::view_proj(float aspect) const {
    const vec3 eye = target - forward() * distance;
    mat4 proj = glm::perspective(fov, aspect, 0.1f, 500.0f);
    proj[1][1] = -proj[1][1]; // Vulkan's clip space points Y down
    return proj * glm::lookAt(eye, target, vec3(0, 1, 0));
}

std::optional<vec2> Camera::to_screen(vec3 point, vec2 size) const {
    const vec4 clip = view_proj(size.x / size.y) * vec4(point, 1);
    if (clip.w < 0.1f) return std::nullopt; // nearer than the near plane, or behind
    return (vec2(clip) / clip.w * 0.5f + 0.5f) * size;
}

} // namespace mist
