// Components the engine understands. Games add their own: any struct will do.
#pragma once

#include <mist/ecs.h>

#include <cstdint>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace mist {

using glm::mat4;
using glm::quat;
using glm::vec2;
using glm::vec3;
using glm::vec4;

struct Transform {
    vec3 position{0};
    quat rotation{1, 0, 0, 0}; // w x y z
    vec3 scale{1};
};

// Where the entity was at the start of the current update. Kept by the engine,
// which draws between this and Transform. Remove it after moving an entity
// somewhere new at once, or it will be seen sliding there.
struct Previous {
    Transform transform;
};

// The transform to draw an entity with; see Scene::draw for `alpha`.
Transform interpolated(World& world, Entity entity, float alpha);

// How a texture looks when enlarged: with hard pixels, or smooth.
enum class Filter { Nearest, Linear };

// Handle to a picture, from Engine::load_texture. The default handle is none: what has it is
// drawn in a plain colour.
struct Texture {
    uint32_t id = 0;
};

enum class Facing {
    Upright,    // stands on the ground, turns about Y to face the camera
    Ground,     // lies flat on the ground
    FaceCamera, // always parallel to the screen (particles, markers)
    Fixed,      // turned by the transform's rotation, the others ignore it (walls, signs)
};

// Drawn at the entity's Transform, whose x and y scale also apply.
struct Sprite {
    Texture texture{};
    vec2 size{1};
    vec4 color{1};           // linear RGBA, multiplied with the texture
    vec4 uv{0, 0, 1, 1};     // u0 v0 u1 v1, top-left origin; swap u0/u1 to mirror
    vec2 pivot{0.5f, 0.0f};  // where the position is in the quad; default bottom centre
    Facing facing = Facing::Upright;
    bool blend = false;      // false: hard edges, casts a shadow. true: soft alpha, casts none
    bool lit = true;         // false: always its own colours, casts no shadow (UI, glowing things)
};

} // namespace mist
