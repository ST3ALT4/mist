#include "internal.h"

#include <stdexcept>

namespace mist {

namespace {

// More than any object has parts one behind the other: they must be in a circle.
constexpr int kDeepest = 100;

const Attached* attached(World& world, Entity e) {
    const Attached* a = world.try_get<Attached>(e);
    return a && a->parent != Entity{} ? a : nullptr;
}

template <class Fn>
Entity climb(World& world, Entity e, Fn&& fn) {
    for (int i = 0; const Attached* a = attached(world, e); ++i) {
        if (i == kDeepest) throw std::logic_error("entities are attached to each other in a circle");
        fn(*a);
        e = a->parent;
    }
    return e;
}

Transform combine(const Transform& parent, const Transform& child) {
    const quat turn = glm::normalize(parent.rotation);
    return {parent.position + turn * (parent.scale * child.position), turn * child.rotation,
            parent.scale * child.scale};
}

} // namespace

Entity root_of(World& world, Entity entity) {
    return climb(world, entity, [](const Attached&) {});
}

bool follow(World& world) {
    bool solid = false;
    world.each<const Attached>([&](Entity e, const Attached& own) {
        if (own.parent == Entity{}) return;
        // From the entity itself up to what is not attached, so the order of the loop does not matter.
        Transform place;
        const Entity root = climb(world, e, [&](const Attached& a) { place = combine(a.offset, place); });
        if (!world.alive(root)) {
            solid = solid || world.has<Collider>(e);
            world.destroy(e);
            return;
        }
        if (const Transform* t = world.try_get<Transform>(root)) place = combine(*t, place);
        Transform* now = world.try_get<Transform>(e);
        if (now && now->position == place.position && now->rotation == place.rotation && now->scale == place.scale)
            return;
        world.add(e, place);
        solid = solid || world.has<Collider>(e);
    });
    return solid;
}

void World::teleport(Entity entity, glm::vec3 position) {
    if (attached(*this, entity))
        throw std::logic_error("teleport() cannot move what is attached: change Attached::offset instead");
    get<Transform>(entity).position = position;
    remove<Previous>(entity); // it did not come from there
    if (Character* c = try_get<Character>(entity)) {
        c->grounded = false;
        c->ground = {};
    }
    each<const Attached>([&](Entity e, const Attached&) {
        if (root_of(*this, e) == entity) remove<Previous>(e);
    });
}

glm::vec3 World::drawn_at(Entity entity, float alpha) { return interpolated(*this, entity, alpha).position; }

} // namespace mist
