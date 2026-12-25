#include "objects.h"

#include <cmath>
#include <numbers>

using namespace mist;

Entity spawn_hero(World& world, const Session& session, vec3 at) {
    const Entity hero = world.create(Transform{at}, Sprite{.texture = session.hero, .size = {1, 1.5f}}, Character{},
                                     Collider::capsule(0.6f, 1.4f), Health{});
    // A light that follows the hero, and goes when the hero goes.
    world.create(Attached{hero, {.position = {0.4f, 1.2f, 0.6f}}},
                 PointLight{.color = {1.0f, 0.75f, 0.4f}, .radius = 5});
    return hero;
}

Entity spawn_slime(World& world, const Session& session, const Patrol& patrol) {
    return world.create(Transform{patrol.from}, Sprite{.texture = session.slime, .size = {1, 0.94f}}, Slime{}, patrol,
                        Collider{.size = {0.7f, 0.6f, 0.7f}, .offset = {0, 0.4f, 0}, .trigger = true});
}

Entity spawn_gem(World& world, const Session& session, vec3 at) {
    return world.create(Transform{at}, Sprite{.size = {0.7f, 0.7f}}, Animation{.clip = &session.gem}, Gem{},
                        Collider{.size = vec3(0.7f), .offset = {0, 0.35f, 0}, .trigger = true});
}

void patrol(World& world, float time) {
    world.each<Transform, const Patrol>([&](Transform& t, const Patrol& p) {
        const float seconds = glm::distance(p.from, p.to) / p.speed;
        const float phase = time / seconds * std::numbers::pi_v<float>;
        t.position = glm::mix(p.from, p.to, 0.5f - 0.5f * std::cos(phase));
        t.scale.y = 1 + 0.12f * std::sin(time * 9 + p.from.x);
    });
}
