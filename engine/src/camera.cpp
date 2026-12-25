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

} // namespace mist
