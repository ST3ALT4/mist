// Collision: solid shapes, walking characters, triggers and queries. It moves
// characters and answers questions; it does not simulate physics. Units are
// metres and seconds.
#pragma once

#include <mist/components.h>
#include <mist/model.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace mist {

enum class Shape {
    Box,     // turned by the transform's rotation: a tilted box is a ramp
    Capsule, // always upright
    Mesh,    // the surface of a model, which blocks from both sides; not for characters and triggers
};

// Makes an entity with a Transform solid. The transform's scale applies to size
// and offset, as it does to a Sprite's size: a box by axis, a capsule's width by
// the larger of x and z. Two colliders notice each other if the mask of each
// has a bit of the other's layer.
struct Collider {
    Shape shape = Shape::Box;
    vec3 size{1};        // of a capsule: x is the width, y the whole height, z is unused
    vec3 offset{0};      // from the transform to the centre, turned with the transform
    uint32_t layer = 1;  // bits: what this is
    uint32_t mask = ~0u; // bits: what it can touch
    bool trigger = false; // blocks nothing, but is reported in Collision::touches()
    Model model{};        // of a mesh, which does not use `size`

    // Standing on the transform's position, as a sprite with the default pivot does.
    static Collider capsule(float width, float height) {
        return {.shape = Shape::Capsule, .size = {width, height, width}, .offset = {0, height / 2, 0}};
    }
    // The same shape as Mesh{model} at the same Transform, except for the objects in it whose
    // names end in -nocol, which are not solid, and -colonly, which are not seen.
    static Collider mesh(Model model) { return {.shape = Shape::Mesh, .model = model}; }
};

// A body that walks, falls and slides along what it hits. It also needs a
// Transform and a capsule Collider. The game sets the velocity in Scene::update,
// and the engine moves the entity right after that, in the same update.
struct Character {
    // x and z are how fast the game wants it to go; the engine leaves them alone.
    // y belongs to gravity, and is 0 on the ground. Set y to jump:
    //     if (input.pressed("jump") && c.grounded) c.velocity.y = 6;
    vec3 velocity{0};
    float gravity = 20.0f;
    float max_slope = glm::radians(50.0f); // steeper ground is a wall, and is slid down; at most 85 degrees
    float step_height = 0.3f;              // climbs steps up to this high, and follows the ground this far down

    // Sets x and z, and leaves y to gravity.
    void walk(vec3 v) { velocity.x = v.x, velocity.z = v.z; }

    // Results of the last update.
    bool grounded = false;
    vec3 ground_normal{0, 1, 0}; // up when not grounded, and on the edge of a step
    Entity ground{};             // what it stands on; a moving box carries it along
};

struct RayHit {
    Entity entity;
    vec3 point;
    vec3 normal;
    float distance;
};

// `other` was inside `trigger` at the end of the last update.
struct Touch {
    Entity trigger;
    Entity other;
    bool began; // it was not inside in the update before
};

// Queries see the world as the last update left it: what the game creates or
// moves shows up after the next one (or refresh()). Entities destroyed since
// are not reported.
class Collision {
public:
    explicit Collision(World& world);
    ~Collision();

    // The closest solid collider along the ray, triggers left out. A ray that
    // starts inside a box or capsule hits it at distance 0, with the normal facing back.
    // `ignore` leaves out an entity and all that is attached to it.
    std::optional<RayHit> raycast(vec3 origin, vec3 direction, float max_distance, uint32_t mask = ~0u,
                                  Entity ignore = {}) const;

    // Every collider, triggers included, that overlaps `shape` placed at `at`.
    // Only `mask` chooses layers: the shape's own layer and mask are not used. `shape`
    // cannot be a mesh. Something wholly inside a mesh does not overlap its surface.
    std::vector<Entity> overlap(const Transform& at, const Collider& shape, uint32_t mask = ~0u) const;

    // Everything inside a trigger, floors too unless the trigger's mask leaves
    // them out. Triggers do not report each other. The game may destroy entities
    // while it goes through the list, so check World::alive if that matters.
    const std::vector<Touch>& touches() const;

    // Takes in what was created or moved since the last update.
    void refresh();

private:
    friend struct Internal;
    void step(float dt); // refreshes, moves the characters, then finds the touches

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mist
