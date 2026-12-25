// Geometry behind Collision. A new kind of shape needs its own case in each of
// these functions; the code that moves characters knows nothing about kinds.
#pragma once

#include <mist/collision.h>

namespace mist {

struct Aabb {
    vec3 min, max;
    bool overlaps(const Aabb& o) const {
        return min.x <= o.max.x && o.min.x <= max.x && min.y <= o.max.y && o.min.y <= max.y && min.z <= o.max.z &&
               o.min.z <= max.z;
    }
};

// A collider placed in the world, or one triangle of a mesh.
struct Solid {
    Shape shape = Shape::Box;
    vec3 center{0};
    vec3 half{0};    // of a capsule: y is half the length of its core line
    float radius = 0; // of a capsule
    glm::mat3 axes{1}; // of a box
    // A triangle has a corner in `center`. Its axes are the ways to the other two corners, and the unit normal.
};

struct Contact {
    float distance; // negative when they overlap
    vec3 normal;    // from the solid towards the capsule
    vec3 point;     // on the solid
};

struct SurfaceHit {
    float distance;
    vec3 normal;
};

Solid place(const Transform& transform, const Collider& collider); // not for a mesh
Solid triangle(vec3 corner, vec3 to_second, vec3 to_third);
Aabb bounds(const Solid& solid);
Contact contact(const Solid& solid, const Solid& capsule);
std::optional<SurfaceHit> ray_hit(const Solid& solid, vec3 origin, vec3 unit_direction, float max_distance);
bool overlaps(const Solid& a, const Solid& b); // not for two triangles

} // namespace mist
