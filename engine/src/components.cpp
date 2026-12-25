#include <mist/components.h>

namespace mist {

Transform interpolated(World& world, Entity entity, float alpha) {
    const Transform& now = world.get<Transform>(entity);
    const Previous* previous = world.try_get<Previous>(entity);
    if (!previous) return now;
    const Transform& then = previous->transform;
    return {glm::mix(then.position, now.position, alpha), glm::slerp(then.rotation, now.rotation, alpha),
            glm::mix(then.scale, now.scale, alpha)};
}

} // namespace mist
