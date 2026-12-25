// A level for testing collision in.
#pragma once

#include "internal.h"
#include "solid_models.h"

#include <mist/collision.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <vector>

using namespace mist;

constexpr float dt = 1.0f / 60.0f;
constexpr float kInf = std::numeric_limits<float>::infinity();
constexpr float kNan = std::numeric_limits<float>::quiet_NaN();

inline quat tilt(float degrees) { return glm::angleAxis(glm::radians(degrees), vec3(0, 0, 1)); } // +X end goes up
inline quat turn(float degrees) { return glm::angleAxis(glm::radians(degrees), vec3(0, 1, 0)); }

// While this is set, every box in a Level is replaced by a mesh of the same shape before
// it is first stepped. The surface is all that characters should notice.
inline bool boxes_as_meshes = false;

// The corners of a box's triangles, each side divided into squares of about `cell` metres.
inline std::vector<vec3> box_corners(vec3 size, float cell = 0.7f) {
    std::vector<vec3> out;
    for (int axis = 0; axis < 3; ++axis) {
        const int u = (axis + 1) % 3, v = (axis + 2) % 3;
        const int nu = std::clamp(int(std::ceil(size[u] / cell)), 1, 24);
        const int nv = std::clamp(int(std::ceil(size[v] / cell)), 1, 24);
        for (const float side : {-0.5f, 0.5f}) {
            auto corner = [&](int i, int j) {
                vec3 p;
                p[axis] = side * size[axis];
                p[u] = (float(i) / float(nu) - 0.5f) * size[u];
                p[v] = (float(j) / float(nv) - 0.5f) * size[v];
                return p;
            };
            for (int i = 0; i < nu; ++i) {
                for (int j = 0; j < nv; ++j) {
                    const vec3 a = corner(i, j), b = corner(i + 1, j), c = corner(i + 1, j + 1), d = corner(i, j + 1);
                    if ((i + j) % 2) out.insert(out.end(), {a, b, c, a, c, d});
                    else out.insert(out.end(), {a, b, d, b, c, d});
                }
            }
        }
    }
    return out;
}

struct Level {
    World w;
    Collision c{w};
    std::shared_ptr<SolidModels> models = std::make_shared<SolidModels>();
    uint32_t last_model = 0;

    Level() { Internal::use(c, models); }

    Model model(std::vector<vec3> corners) {
        models->add({++last_model}, std::move(corners));
        return {last_model};
    }
    void make_meshes() {
        w.each<Collider>([&](Entity e, Collider& collider) {
            if (collider.shape != Shape::Box || collider.trigger || w.has<Character>(e)) return;
            collider.model = model(box_corners(collider.size));
            collider.shape = Shape::Mesh;
        });
    }

    // A box by its corners.
    Entity box(vec3 min, vec3 max) {
        return w.create(Transform{.position = (min + max) * 0.5f}, Collider{.size = max - min});
    }
    Entity floor() { return box({-100, -1, -100}, {100, 0, 100}); }
    // A long ramp whose surface passes through `at`, rising towards +X.
    Entity ramp(vec3 at, float degrees) {
        return w.create(Transform{.position = at - tilt(degrees) * vec3(0, 0.5f, 0), .rotation = tilt(degrees)},
                        Collider{.size = {40, 1, 40}});
    }
    Entity hero(vec3 feet, vec3 velocity = {}) {
        return w.create(Transform{.position = feet}, Collider::capsule(0.6f, 1.6f), Character{.velocity = velocity});
    }
    // As the engine does it; `move` stands for Scene::update.
    void step(int count = 1, const std::function<void()>& move = {}) {
        for (int i = 0; i < count; ++i) {
            w.each<Transform>([&](Entity e, Transform& t) { w.add(e, Previous{t}); });
            if (move) move();
            if (boxes_as_meshes) make_meshes();
            Internal::step(c, dt);
        }
    }
    vec3 at(Entity e) { return w.get<Transform>(e).position; }
    Character& character(Entity e) { return w.get<Character>(e); }
    // Deeper than 2 mm in something that should have blocked it.
    bool inside(Entity e) {
        Collider shape = w.get<Collider>(e);
        shape.size = glm::max(glm::abs(shape.size) - 0.004f, 0.0f);
        for (const Entity other : c.overlap(w.get<Transform>(e), shape, shape.mask))
            if (other != e && !w.get<Collider>(other).trigger) return true;
        return false;
    }
};

inline bool near(float a, float b, float tolerance = 2e-3f) { return std::abs(a - b) <= tolerance; }
inline bool near(vec3 a, vec3 b, float tolerance = 2e-3f) { return glm::distance(a, b) <= tolerance; }
