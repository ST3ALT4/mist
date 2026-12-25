#include <mist/collision.h>

#include "test.h"

#include <algorithm>
#include <functional>
#include <limits>
#include <random>
#include <string>

using namespace mist;

namespace {

constexpr float dt = 1.0f / 60.0f;
constexpr float kInf = std::numeric_limits<float>::infinity();
constexpr float kNan = std::numeric_limits<float>::quiet_NaN();

quat tilt(float degrees) { return glm::angleAxis(glm::radians(degrees), vec3(0, 0, 1)); } // +X end goes up
quat turn(float degrees) { return glm::angleAxis(glm::radians(degrees), vec3(0, 1, 0)); }

struct Level {
    World w;
    Collision c{w};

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
    // As the engine does it; `move` stands for Game::update.
    void step(int count = 1, const std::function<void()>& move = {}) {
        for (int i = 0; i < count; ++i) {
            w.each<Transform>([&](Entity e, Transform& t) { w.add(e, Previous{t}); });
            if (move) move();
            c.step(dt);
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

bool near(float a, float b, float tolerance = 2e-3f) { return std::abs(a - b) <= tolerance; }
bool near(vec3 a, vec3 b, float tolerance = 2e-3f) { return glm::distance(a, b) <= tolerance; }

} // namespace

TEST(rests_on_the_ground) {
    Level l;
    const Entity floor = l.floor();
    const Entity e = l.hero({0, 2, 0});
    l.step(120);
    const vec3 rest = l.at(e);
    CHECK(near(rest, vec3(0)));
    bool still = true;
    for (int i = 0; i < 5000; ++i) {
        l.step();
        still = still && l.at(e) == rest && l.character(e).grounded;
    }
    CHECK(still);
    CHECK(l.character(e).ground == floor);
    CHECK(l.character(e).ground_normal == vec3(0, 1, 0));
    CHECK(l.character(e).velocity.y == 0);
}

TEST(rests_on_a_slope) {
    Level l;
    l.ramp({0, 0, 0}, 40);
    const Entity e = l.hero({0, 1, 0});
    l.step(120);
    const vec3 rest = l.at(e);
    l.step(3000);
    CHECK(l.at(e) == rest);
    CHECK(l.character(e).grounded);
    CHECK(near(l.character(e).ground_normal, tilt(40) * vec3(0, 1, 0)));
}

TEST(walks_at_the_wanted_speed) {
    Level l;
    l.box({-100, -1, -100}, {5, 0, 100}); // two floors with a seam
    l.box({5, -1, -100}, {100, 0, 100});
    const Entity e = l.hero({0, 0, 0}, {5, 0, 0});
    bool level = true;
    for (int i = 0; i < 120; ++i) {
        l.step();
        level = level && l.character(e).grounded && std::abs(l.at(e).y) < 1e-3f;
    }
    CHECK(level);
    CHECK(near(l.at(e).x, 10, 0.01f));
}

TEST(jumps_and_lands) {
    Level l;
    l.floor();
    const Entity e = l.hero({0, 0, 0});
    l.step();
    CHECK(l.character(e).grounded);
    l.character(e).velocity.y = 6;
    l.step();
    CHECK(!l.character(e).grounded); // in the same update
    CHECK(l.at(e).y > 0.05f);
    float top = 0;
    int updates = 1;
    while (!l.character(e).grounded && updates < 100) {
        l.step();
        ++updates;
        top = std::max(top, l.at(e).y);
    }
    CHECK(near(top, 0.85f, 0.03f)); // v^2 / 2g = 0.9, less in whole updates
    CHECK(updates > 30 && updates < 40);
}

TEST(fast_movement_stops_at_thin_walls) {
    for (const float speed : {10.0f, 300.0f, 5000.0f}) {
        for (const float thickness : {0.01f, 0.0f}) {
            Level l;
            l.floor();
            l.box({5, 0, -50}, {5 + thickness, 3, 50});
            const Entity e = l.hero({0, 0, 0}, {speed, 0, 0});
            l.step(60);
            CHECK(near(l.at(e), {4.7f, 0, 0}));
        }
    }
    // Straight down, onto a floor as thin as paper.
    Level l;
    l.box({-5, 0, -5}, {5, 0, 5});
    const Entity e = l.hero({0, 50, 0});
    l.character(e).velocity.y = -1000;
    l.step(120);
    CHECK(near(l.at(e), vec3(0)));
}

TEST(slides_along_walls) {
    Level l;
    l.floor();
    for (int i = 0; i < 20; ++i) l.box({2, 0, float(i)}, {3, 3, float(i + 1)}); // made of pieces
    const Entity e = l.hero({0, 0, 1}, {4, 0, 4});
    l.step(60);
    bool smooth = true;
    for (int i = 0; i < 120; ++i) {
        const vec3 from = l.at(e);
        l.step();
        smooth = smooth && near(l.at(e) - from, {0, 0, 4 * dt}, 5e-4f);
    }
    CHECK(smooth);
    CHECK(near(l.at(e).x, 1.7f));
}

TEST(inner_corners_hold_still) {
    for (const float degrees : {0.0f, 30.0f, -20.0f}) { // square, blunt and sharp corners
        Level l;
        l.floor();
        l.box({2, 0, -20}, {3, 3, 20});
        l.w.create(Transform{.position = {0, 1.5f, 3}, .rotation = turn(degrees)}, Collider{.size = {40, 3, 1}});
        const Entity e = l.hero({0, 0, 0}, {5, 0, degrees == 30 ? 1.0f : 5.0f});
        l.step(200);
        const vec3 corner = l.at(e);
        bool still = true;
        for (int i = 0; i < 1000; ++i) {
            l.step();
            still = still && near(l.at(e), corner, 1e-3f) && l.character(e).grounded;
        }
        CHECK(still);
        CHECK(!l.inside(e));
        CHECK(near(l.at(e).x, 1.7f));
    }
}

TEST(goes_round_outer_corners) {
    Level l;
    l.floor();
    l.box({2, 0, -5}, {6, 3, -0.1f});
    const Entity e = l.hero({0, 0, 0}, {5, 0, 0}); // pushes against the wall, just off its corner
    l.step(120);
    CHECK(l.at(e).x > 7);
    CHECK(near(l.at(e).z, 0.2f, 0.01f));
}

TEST(slope_limit) {
    for (const float degrees : {20.0f, 49.0f, 51.0f, 80.0f}) {
        Level l;
        l.floor();
        l.ramp({2, 0, 0}, degrees);
        const Entity e = l.hero({0, 0, 0}, {3, 0, 0});
        l.step(20);
        bool grounded = true;
        for (int i = 0; i < 120; ++i) {
            l.step();
            grounded = grounded && l.character(e).grounded;
        }
        CHECK(grounded);
        CHECK(!l.inside(e));
        if (degrees < 50) {
            CHECK(near(l.at(e).x, 7, 0.1f)); // no slower than on the flat
            CHECK(l.at(e).y > 4 * std::tan(glm::radians(degrees)));
        } else {
            CHECK(l.at(e).x < 2 && l.at(e).y < 2e-3f);
        }
    }
}

TEST(slides_down_steep_ground) {
    Level l;
    l.floor();
    l.ramp({0, 0, 0}, 60);
    const Entity e = l.hero({5, 9.5f, 0}, {3, 0, 0}); // also trying to walk up it
    float highest = 0;
    l.step(30);
    for (int i = 0; i < 300; ++i) {
        const float y = l.at(e).y;
        l.step();
        highest = std::max(highest, l.at(e).y - y);
    }
    CHECK(highest < 1e-3f); // never back up
    CHECK(near(l.at(e).y, 0));
    CHECK(l.character(e).grounded);
}

TEST(jumping_does_not_climb_steep_ground) {
    Level l;
    l.floor();
    l.ramp({2, 0, 0}, 60);
    const Entity e = l.hero({0, 0, 0}, {4, 0, 0});
    float highest = 0;
    for (int i = 0; i < 1000; ++i) {
        l.step(1, [&] { if (l.character(e).grounded) l.character(e).velocity.y = 5; });
        highest = std::max(highest, l.at(e).y);
    }
    CHECK(highest < 0.7f);
}

TEST(walks_down_slopes) {
    for (const float speed : {1.0f, 5.0f, 15.0f}) {
        Level l;
        l.box({-50, 0, -10}, {0, 1, 10});
        l.w.create(Transform{.position = tilt(-45) * vec3(10, -0.5f, 0) + vec3(0, 1, 0), .rotation = tilt(-45)},
                   Collider{.size = {20, 1, 20}});
        const Entity e = l.hero({-1, 1, 0}, {speed, 0, 0});
        l.character(e).step_height = 0; // following the ground must not depend on it
        l.step();
        bool grounded = true;
        while (l.at(e).x < 10) {
            l.step();
            grounded = grounded && l.character(e).grounded;
        }
        CHECK(grounded);
    }
}

TEST(step_limit) {
    for (const float speed : {0.3f, 3.0f, 8.0f}) {
        for (const float height : {0.05f, 0.15f, 0.29f, 0.31f, 0.6f}) {
            Level l;
            l.floor();
            l.box({2, 0, -5}, {50, height, 5});
            const Entity e = l.hero({1.5f, 0, 0}, {speed, 0, 0});
            l.step();
            bool grounded = true;
            for (int i = 0; i < 300; ++i) {
                l.step();
                grounded = grounded && l.character(e).grounded;
            }
            CHECK(grounded);
            if (height < 0.3f) CHECK(near(l.at(e), {1.5f + speed * 301 * dt, height, 0}, 0.1f));
            else CHECK(l.at(e).x < 1.8f && l.at(e).y < 2e-3f);
        }
    }
    // Without steps, not even an edge low enough to roll over is climbed. Slopes are.
    Level l;
    l.floor();
    l.box({2, 0, -5}, {50, 0.05f, 5});
    l.ramp({-2, 0, 0}, -30);
    const Entity a = l.hero({1, 0, 0}, {3, 0, 0}), b = l.hero({0, 0, 0}, {-3, 0, 0});
    l.character(a).step_height = l.character(b).step_height = 0;
    l.step(120);
    CHECK(l.at(a).x < 2 && l.at(a).y < 2e-3f);
    CHECK(near(l.at(b).x, -6, 0.1f));
}

TEST(stairs_both_ways) {
    for (const float speed : {0.5f, 2.0f, 6.0f}) {
        for (const float depth : {0.25f, 0.5f}) {
            Level l;
            l.floor();
            for (int i = 0; i < 10; ++i) // the last one is a landing
                l.box({float(i) * depth, 0, -2}, {i == 9 ? 50 : float(i + 1) * depth, 0.25f * float(i + 1), 2});
            const Entity e = l.hero({-1, 0, 0}, {speed, 0, 0});
            l.step();
            bool grounded = true;
            int updates = 0;
            while (l.at(e).x < 10 * depth + 1 && ++updates < 5000) {
                l.step();
                grounded = grounded && l.character(e).grounded;
            }
            CHECK(near(l.at(e).y, 2.5f));
            // No more than a tenth slower than on the flat.
            CHECK(float(updates) * speed * dt < (10 * depth + 2) * 1.1f + 0.1f);
            l.character(e).velocity.x = -speed;
            while (l.at(e).x > -1 && ++updates < 10000) {
                l.step();
                grounded = grounded && l.character(e).grounded;
            }
            CHECK(near(l.at(e).y, 0));
            CHECK(grounded);
        }
    }
}

TEST(stops_halfway_up_a_step) {
    Level l;
    l.floor();
    l.box({2, 0, -5}, {50, 0.3f, 5});
    const Entity e = l.hero({1, 0, 0}, {1, 0, 0});
    while (l.at(e).y < 0.05f) l.step();
    l.character(e).velocity.x = 0;
    l.step(2);
    const vec3 rest = l.at(e);
    CHECK(rest.y < 0.29f);
    l.step(600);
    CHECK(l.at(e) == rest);
    CHECK(l.character(e).grounded);
}

TEST(walks_off_ledges) {
    Level l;
    l.floor();
    l.box({-5, 0, -5}, {0, 2, 5});
    const Entity e = l.hero({-1, 2, 0}, {1, 0, 0});
    l.step();
    bool fell = false;
    float slowest_fall = 0;
    for (int i = 0; i < 200; ++i) {
        l.step();
        fell = fell || !l.character(e).grounded;
        if (!fell) CHECK(l.at(e).x < 0.31f); // not standing on air
        slowest_fall = std::min(slowest_fall, l.character(e).velocity.y);
    }
    CHECK(fell);
    CHECK(slowest_fall < -7); // a real fall, not a long step
    CHECK(near(l.at(e).y, 0));
}

TEST(ceilings) {
    Level l;
    l.floor();
    l.box({-5, 2, -5}, {5, 3, 5});
    const Entity e = l.hero({0, 0, 0});
    l.step();
    l.character(e).velocity.y = 10;
    float top = 0;
    int updates = 0;
    do {
        l.step();
        top = std::max(top, l.at(e).y);
    } while (!l.character(e).grounded && ++updates < 100);
    CHECK(near(top, 0.4f));
    CHECK(updates < 20); // falls at once instead of hanging there

    // A gap lower than the character is a wall, also when a ramp leads into it.
    l.box({5, 1.5f, -5}, {9, 3, 5});
    l.character(e).velocity.x = 5;
    l.step(120);
    CHECK(l.at(e).x < 5 && l.character(e).grounded);
    Level r;
    r.ramp({0, 0, 0}, 30);
    r.box({-20, 3, -20}, {20, 4, 20});
    const Entity f = r.hero({0, 0.1f, 0}, {4, 0, 0});
    r.step(120);
    const vec3 stuck = r.at(f);
    r.step(300);
    CHECK(near(r.at(f), stuck, 1e-3f));
    CHECK(r.character(f).grounded && !r.inside(f));
    CHECK(stuck.x > 1 && stuck.x < 2.5f);
}

TEST(jumping_beside_a_wall) {
    Level l;
    l.floor();
    l.w.create(Transform{.position = {2, 0, 0}, .rotation = turn(33)}, Collider{.size = {1, 20, 20}});
    const Entity e = l.hero({0, 0, 0}, {5, 0, 0}), free = l.hero({-10, 0, 0});
    l.step(60);
    l.character(e).velocity.y = l.character(free).velocity.y = 6;
    l.step(15);
    CHECK(near(l.at(e).y, l.at(free).y));
}

TEST(starts_inside_a_wall) {
    Level l;
    l.floor();
    l.box({0, 0, -5}, {2, 3, 5});
    const Entity shallow = l.hero({-0.2f, 0, 0}), deep = l.hero({0.5f, 0, 2}), sunk = l.hero({-3, -0.4f, 0});
    l.step(2);
    CHECK(near(l.at(shallow), {-0.3f, 0, 0}));
    CHECK(near(l.at(deep), {-0.3f, 0, 2}));
    CHECK(near(l.at(sunk), {-3, 0, 0}));
    // Two in the same place come apart.
    const Entity a = l.hero({-9, 0, 0}), b = l.hero({-9, 0, 0});
    l.step(2);
    CHECK(near(glm::distance(l.at(a), l.at(b)), 0.6f));
}

TEST(wedged_between_steep_slopes) {
    Level l;
    l.ramp({0, 0, 0}, 60);
    l.ramp({0, 0, 0}, -60);
    const Entity e = l.hero({0.1f, 1, 0});
    l.step(120);
    bool steady = true;
    const vec3 rest = l.at(e);
    for (int i = 0; i < 300; ++i) {
        l.step();
        steady = steady && l.character(e).grounded && near(l.at(e), rest, 1e-3f);
    }
    CHECK(steady);
    l.character(e).velocity.y = 6;
    l.step(10);
    CHECK(l.at(e).y > rest.y + 0.5f);
}

TEST(rides_moving_boxes) {
    Level l;
    l.floor();
    const Entity lift = l.box({-2, 0, -2}, {2, 0.5f, 2});
    const Entity e = l.hero({1, 0.5f, 0});
    l.step(2);
    const vec3 from = l.at(e);
    bool grounded = true;
    auto check = [&] { grounded = grounded && l.character(e).grounded; };
    for (int i = 0; i < 120; ++i) {
        l.step(1, [&] { l.w.get<Transform>(lift).position += vec3(3, 1, -2) * dt; });
        check();
    }
    CHECK(near(l.at(e), from + vec3(6, 2, -4), 0.01f));
    for (int i = 0; i < 60; ++i) {
        l.step(1, [&] { l.w.get<Transform>(lift).position.y -= 2 * dt; });
        check();
    }
    CHECK(near(l.at(e), from + vec3(6, 0, -4), 0.01f));
    for (int i = 0; i < 90; ++i) { // a quarter turn about the middle of the box
        l.step(1, [&] { l.w.get<Transform>(lift).rotation = turn(float(i + 1)); });
        check();
    }
    CHECK(near(l.at(e), from + vec3(5, 0, -5), 0.01f));
    CHECK(grounded);
    // Carried into a wall it stops there.
    l.box({7, 0, -20}, {8, 9, 20});
    l.step(60, [&] { l.w.get<Transform>(lift).position.x += 2 * dt; });
    CHECK(near(l.at(e).x, 6.7f) && !l.inside(e));
}

TEST(pushed_by_moving_boxes) {
    Level l;
    l.floor();
    const Entity wall = l.box({2, 0, -2}, {3, 2, 2}), e = l.hero({0, 0, 0});
    l.step(60, [&] { l.w.get<Transform>(wall).position.x -= 3 * dt; });
    CHECK(near(l.at(e), {-1.3f, 0, 0}, 0.01f));
    CHECK(l.character(e).grounded);
}

TEST(characters_block_by_layer) {
    Level l;
    l.floor();
    const Entity a = l.hero({0, 0, 0}, {3, 0, 0}), b = l.hero({3, 0, 0});
    l.step(120);
    CHECK(near(l.at(a).x, 2.4f));
    CHECK(near(l.at(b), {3, 0, 0}));
    // It is enough that one of the two does not want to touch the other.
    l.w.get<Collider>(b).layer = 2;
    l.w.get<Collider>(a).mask = ~2u;
    l.step(120);
    CHECK(near(l.at(a).x, 8.4f, 0.01f));

    // A crowd squeezed against a thin wall stays on its side.
    Level crowd;
    crowd.floor();
    crowd.box({5, 0, -50}, {5.01f, 3, 50});
    std::vector<Entity> all;
    for (int i = 0; i < 40; ++i) all.push_back(crowd.hero({float(i % 8) * 0.5f, 0, float(i / 8) * 0.5f}, {6, 0, 0}));
    crowd.step(300);
    for (const Entity e : all) CHECK(crowd.at(e).x < 4.702f && !crowd.inside(e));
}

TEST(raycast_boxes) {
    Level l;
    const Entity near_box = l.box({2, -1, -1}, {3, 1, 1});
    const Entity far_box = l.box({6, -1, -1}, {7, 1, 1});
    l.w.create(Transform{.position = {1, 0, 0}}, Collider{.trigger = true});
    l.c.refresh();
    const auto hit = l.c.raycast({0, 0, 0}, {10, 0, 0}, 100); // the direction need not be unit length
    CHECK(hit && hit->entity == near_box);
    CHECK(hit && near(hit->point, {2, 0, 0}) && near(hit->normal, {-1, 0, 0}) && near(hit->distance, 2));
    const auto past = l.c.raycast({0, 0, 0}, {1, 0, 0}, 100, ~0u, near_box);
    CHECK(past && past->entity == far_box);
    CHECK(!l.c.raycast({0, 0, 0}, {1, 0, 0}, 1.9f));
    CHECK(!l.c.raycast({0, 0, 0}, {-1, 0, 0}, 100));
    CHECK(!l.c.raycast({0, 1.1f, 0}, {1, 0, 0}, kInf));
    CHECK(l.c.raycast({0, 0.9f, 0}, {1, 0, 0}, kInf));
    const auto inside = l.c.raycast({2.5f, 0, 0}, {0, 1, 0}, 100);
    CHECK(inside && inside->distance == 0 && inside->normal == vec3(0, -1, 0) && inside->entity == near_box);
    for (const vec3 bad : {vec3(0), vec3(kNan, 0, 0), vec3(kInf, 0, 0)}) CHECK(!l.c.raycast({0, 0, 0}, bad, 100));
    CHECK(!l.c.raycast({kNan, 0, 0}, {1, 0, 0}, 100));
    CHECK(!l.c.raycast({0, 0, 0}, {1, 0, 0}, kNan));

    // Turned by 45 degrees, a corner points at the ray.
    Level r;
    r.w.create(Transform{.position = {5, 0, 0}, .rotation = turn(45)}, Collider{.size = {2, 2, 2}});
    r.c.refresh();
    const auto corner = r.c.raycast({0, 0, 0.5f}, {1, 0, 0}, 100);
    const float s = std::sqrt(0.5f);
    CHECK(corner && near(corner->distance, 5 - 2 * s + 0.5f) && near(corner->normal, {-s, 0, s}));
    CHECK(!r.c.raycast({0, 0, 1.5f}, {1, 0, 0}, 100));
}

TEST(raycast_capsules) {
    Level l;
    const Entity e = l.w.create(Transform{.position = {200, 0, 0}, .rotation = tilt(70)}, // stays upright
                                Collider{.shape = Shape::Capsule, .size = {1, 3, 0}});
    l.c.refresh();
    const auto side = l.c.raycast({0, 0.9f, 0}, {1, 0, 0}, 1000);
    CHECK(side && side->entity == e && near(side->distance, 199.5f) && near(side->normal, {-1, 0, 0}));
    const auto top = l.c.raycast({200, 5, 0}, {0, -1, 0}, 1000);
    CHECK(top && near(top->distance, 3.5f) && near(top->normal, {0, 1, 0}));
    const auto cap = l.c.raycast({0, 1.3f, 0}, {1, 0, 0}, 1000);
    CHECK(cap && near(cap->point, {199.6f, 1.3f, 0}) && near(cap->normal, {-0.8f, 0.6f, 0}));
    CHECK(!l.c.raycast({0, 1.45f, 0.3f}, {1, 0, 0}, 1000)); // past the round corner
    const auto inside = l.c.raycast({200, 1.4f, 0}, {1, 0, 0}, 1000);
    CHECK(inside && inside->distance == 0);
    CHECK(!l.c.raycast({201, 0, 0}, {1, 0, 0}, 1000));
}

TEST(raycast_layers) {
    Level l;
    const Entity a = l.box({1, -1, -1}, {2, 1, 1}), b = l.box({3, -1, -1}, {4, 1, 1});
    l.w.get<Collider>(a).layer = 4;
    l.c.refresh();
    const auto hit = l.c.raycast({0, 0, 0}, {1, 0, 0}, 9, 1);
    CHECK(hit && hit->entity == b);
    CHECK(!l.c.raycast({0, 0, 0}, {1, 0, 0}, 9, 0));
}

TEST(overlap_queries) {
    Level l;
    const Entity turned = l.w.create(Transform{.rotation = turn(45)}, Collider{.size = {2, 2, 2}});
    const Entity capsule = l.w.create(Transform{.position = {5, 0, 0}}, Collider::capsule(1, 2));
    l.w.get<Collider>(capsule).trigger = true;
    l.w.get<Collider>(capsule).layer = 2;
    l.c.refresh();
    const Collider unit{};
    auto found = [&](vec3 at, const Collider& shape, uint32_t mask = ~0u) {
        return l.c.overlap({.position = at}, shape, mask);
    };
    CHECK(found({1.8f, 0, 0}, unit) == std::vector{turned});
    CHECK(found({1.3f, 0, 1.3f}, unit).empty()); // their bounds overlap, they do not
    CHECK(found({4.1f, 1, 0}, unit) == std::vector{capsule});
    CHECK(found({4.1f, 1, 0}, unit, 1).empty());
    CHECK(found({5.8f, 0, 0}, Collider::capsule(1, 2)) == std::vector{capsule});
    CHECK(found({3, 0, 0}, {.size = {100, 1, 1}}) == std::vector({turned, capsule}));
    CHECK(found({kNan, 0, 0}, unit).empty());

    // Edges crossing in the air, where no face separates the boxes.
    const Collider bar{.size = {10, 1, 1}};
    Level e;
    e.w.create(Transform{.rotation = glm::angleAxis(glm::radians(45.0f), vec3(1, 0, 0))}, bar);
    e.c.refresh();
    const quat across = turn(90) * glm::angleAxis(glm::radians(45.0f), vec3(1, 0, 0));
    CHECK(e.c.overlap({.position = {0, 1.40f, 0}, .rotation = across}, bar).size() == 1);
    CHECK(e.c.overlap({.position = {0, 1.43f, 0}, .rotation = across}, bar).empty());
}

TEST(triggers_report_and_do_not_block) {
    Level l;
    const Entity floor = l.floor();
    const Entity coin = l.w.create(Transform{.position = {2, 0, 0}},
                                   Collider{.size = {1, 1, 1}, .layer = 2, .mask = 4, .trigger = true});
    const Entity zone = l.w.create(Transform{.position = {2, 0, 0}}, Collider{.trigger = true});
    const Entity e = l.hero({0, 0, 0}, {3, 0, 0});
    l.w.get<Collider>(e).layer = 4;
    int began = 0, inside = 0;
    for (int i = 0; i < 90; ++i) {
        l.step();
        for (const Touch& t : l.c.touches()) {
            if (t.trigger != coin) continue;
            CHECK(t.other == e); // the mask leaves the floor out
            ++inside;
            began += t.began;
        }
    }
    CHECK(near(l.at(e).x, 4.5f, 0.01f));
    CHECK(began == 1);
    CHECK(inside > 25 && inside < 35);
    CHECK(l.c.touches().size() == 1); // the zone still sees the floor, and neither trigger sees the other
    CHECK(l.c.touches()[0].trigger == zone && l.c.touches()[0].other == floor && !l.c.touches()[0].began);
    CHECK(!l.c.raycast({0, 0.2f, 0}, {1, 0, 0}, 3));
}

TEST(entities_may_go_at_any_time) {
    Level l;
    const Entity floor = l.floor();
    const Entity e = l.hero({0, 0, 0});
    std::vector<Entity> coins;
    for (int i = 0; i < 5; ++i) coins.push_back(l.w.create(Transform{}, Collider{.mask = 2, .trigger = true}));
    l.w.get<Collider>(e).layer = 2;
    l.step();
    CHECK(l.c.touches().size() == 5);
    for (const Touch& t : l.c.touches()) { // going through the list while everything in it disappears
        l.w.destroy(t.trigger);
        l.w.destroy(coins.back());
    }
    CHECK(l.w.count() == 2);
    CHECK(l.c.overlap({}, {}).size() == 2);
    l.step();
    CHECK(l.c.touches().empty());

    // Inside each(), between the engine's step and a query.
    l.w.each<Collider>([&](Entity other, Collider&) {
        if (other == floor) l.w.destroy(floor);
        CHECK(!l.c.raycast({5, 5, 5}, {0, -1, 0}, 100));
    });
    const Entity reused = l.w.create(Transform{.position = {50, 50, 50}}, Collider{});
    CHECK(reused.index == floor.index);
    CHECK(!l.c.raycast({5, 5, 5}, {0, -1, 0}, 100)); // the old floor is not the new entity
    CHECK(l.character(e).grounded); // news arrives with the next update
    l.step();
    CHECK(!l.character(e).grounded && l.character(e).ground == Entity{});
    l.w.remove<Collider>(e);
    const vec3 left_at = l.at(e);
    l.step();
    CHECK(l.at(e) == left_at); // not solid, so not moved
    l.w.destroy(e);
    l.step();
}

TEST(degenerate_shapes) {
    Level l;
    l.floor();
    for (const vec3 size :
         {vec3(0), vec3(1, 0, 0), vec3(0, 1, 0), vec3(-1, 1, 1), vec3(1e-20f), vec3(kNan), vec3(kInf)})
        for (const Shape shape : {Shape::Box, Shape::Capsule})
            l.w.create(Transform{.position = {2, 0.5f, 0}}, Collider{.shape = shape, .size = size});
    l.w.create(Transform{.position = {2, 0.5f, 0}, .rotation = {0, 0, 0, 0}, .scale = vec3(0)}, Collider{});
    l.w.create(Transform{.position = {2, 0.5f, 0}, .rotation = {kNan, 0, 0, 0}}, Collider{});
    l.w.create(Transform{.position = {kNan, 0, 0}}, Collider{});
    l.w.create(Transform{.position = {1e30f, 0, 0}}, Collider{});
    l.w.create(Transform{.position = {0, 0, -1e9f}}, Collider{});
    std::vector<Entity> all;
    for (const vec3 size : {vec3(0.6f, 1.6f, 0), vec3(0), vec3(1, 0, 0), vec3(0, 1, 0), vec3(0.01f), vec3(-1, -2, 0)}) {
        all.push_back(l.hero({0, 1, 0}, {3, 0, 0}));
        l.w.add(all.back(), Collider{.shape = Shape::Capsule, .size = size, .layer = 2, .mask = 1}); // not each other
    }
    l.step(120);
    for (const Entity e : all) {
        CHECK(std::isfinite(l.at(e).x) && std::isfinite(l.at(e).y));
        CHECK(l.at(e).y > -0.01f && l.at(e).y < 2.5f);
        CHECK(!l.inside(e));
    }
    const Entity mad = l.hero({-5, 0, 0}, {kNan, 0, kInf});
    l.character(mad).max_slope = 100;
    l.step(10);
    CHECK(near(l.at(mad), {-5, 0, 0}));

    bool threw = false;
    l.w.create(Transform{}, Collider{}, Character{});
    try { l.step(); } catch (const std::logic_error&) { threw = true; }
    CHECK(threw);
}

TEST(transform_scale_and_offset) {
    Level l;
    l.w.create(Transform{.position = {5, 0, 0}, .rotation = turn(90), .scale = {2, 1, 4}},
               Collider{.size = {1, 1, 1}, .offset = {0, 0, 1}}); // 4 along x after the turn, 4 further on
    l.c.refresh();
    const auto hit = l.c.raycast({0, 0, 0}, {1, 0, 0}, 100);
    CHECK(hit && near(hit->distance, 7));
    CHECK(l.c.raycast({9, 0, 5}, {0, 0, -1}, 4.1f) && !l.c.raycast({9, 0, 5}, {0, 0, -1}, 3.9f));

    Level c;
    c.floor();
    const Entity giant = c.hero({0, 5, 0});
    c.w.get<Transform>(giant).scale = {-3, 2, 1}; // mirrored: size does not go negative
    c.step(120);
    CHECK(near(c.at(giant).y, 0));
    const auto side = c.c.raycast({-5, 1.6f, 0}, {1, 0, 0}, 10);
    CHECK(side && near(side->distance, 5 - 0.9f));
}

TEST(far_from_the_origin) {
    Level l;
    const vec3 far(1500, 0, -1500);
    l.box(far + vec3(-50, -1, -50), far + vec3(50, 0, 50));
    l.box(far + vec3(5, 0, -5), far + vec3(6, 3, 5));
    l.box(far + vec3(2, 0, -5), far + vec3(5, 0.25f, 5));
    const Entity e = l.hero(far, {4, 0, 0});
    l.step(200);
    CHECK(near(l.at(e), far + vec3(4.7f, 0.25f, 0), 5e-3f));
    CHECK(l.character(e).grounded);
}

namespace {

// A heap of boxes at all angles on a floor, inside walls, and characters
// running about in it. The seed decides everything.
struct Heap : Level {
    std::vector<Entity> heroes;

    Heap(unsigned seed, bool backwards = false) {
        std::mt19937 rng(seed);
        auto random = [&](float low, float high) { return low + (high - low) * float(rng() % 10000) / 10000.0f; };
        std::vector<std::function<void()>> creations;
        creations.push_back([this] { floor(); });
        for (int i = 0; i < 4; ++i) {
            const vec3 side = turn(90.0f * float(i)) * vec3(1, 0, 0);
            creations.push_back([this, side] {
                w.create(Transform{.position = side * 10.05f + vec3(0, 10, 0)},
                         Collider{.size = glm::abs(side) * 0.1f + (vec3(1) - glm::abs(side)) * 20.0f});
            });
        }
        for (int i = 0; i < 60; ++i) {
            Transform t{.position = {random(-10, 10), random(0, 3), random(-10, 10)}};
            const int kind = int(rng() % 3);
            if (kind > 0) t.rotation = turn(random(0, 360));
            if (kind > 1) t.rotation = t.rotation * tilt(random(-90, 90));
            Collider c{.size = {random(0.05f, 4), random(0.05f, 2), random(0.05f, 4)}};
            if (rng() % 6 == 0) c.shape = Shape::Capsule;
            creations.push_back([this, t, c] { w.create(t, c); });
        }
        heroes.resize(12);
        for (size_t i = 0; i < heroes.size(); ++i) {
            const vec3 feet(random(-9, 9), random(8, 14), random(-9, 9));
            creations.push_back([this, i, feet] { heroes[i] = hero(feet); });
        }
        if (backwards) std::reverse(creations.begin(), creations.end());
        for (const auto& create : creations) create();
        steer_.seed(seed);
    }

    void run() {
        for (const Entity e : heroes) {
            Character& c = character(e);
            if (steer_() % 30 == 0) {
                const float speed = steer_() % 10 == 0 ? 200.0f : 6.0f;
                const float angle = float(steer_() % 628) / 100.0f;
                c.velocity.x = std::cos(angle) * speed;
                c.velocity.z = std::sin(angle) * speed;
            }
            if (c.grounded && steer_() % 40 == 0) c.velocity.y = 8;
        }
        step();
    }

private:
    std::mt19937 steer_;
};

} // namespace

TEST(never_inside_anything) {
    int bad = 0, grounded = 0;
    for (unsigned seed = 1; seed <= 20; ++seed) {
        Heap heap(seed);
        for (int i = 0; i < 300; ++i) {
            heap.run();
            for (const Entity e : heap.heroes) {
                const vec3 p = heap.at(e);
                grounded += heap.character(e).grounded;
                if (!heap.inside(e) && std::abs(p.x) < 9.71f && std::abs(p.z) < 9.71f && p.y > -2e-3f) continue;
                if (++bad < 5) std::printf("seed %u update %d at %g %g %g\n", seed, i, p.x, p.y, p.z);
            }
        }
    }
    CHECK(bad == 0);
    CHECK(grounded > 20000);
}

TEST(same_result_in_any_order_of_creation) {
    Heap a(5), b(5), c(5, true);
    bool repeatable = true, independent = true;
    for (int i = 0; i < 600; ++i) {
        a.run();
        b.run();
        c.run();
        for (size_t h = 0; h < a.heroes.size(); ++h) {
            repeatable = repeatable && a.at(a.heroes[h]) == b.at(b.heroes[h]);
            independent = independent && a.at(a.heroes[h]) == c.at(c.heroes[h]);
        }
    }
    CHECK(repeatable);
    CHECK(independent);
}

// The grid must find exactly what going through everything finds.
TEST(queries_match_brute_force) {
    std::mt19937 rng(3);
    auto random = [&](float low, float high) { return low + (high - low) * float(rng() % 10000) / 10000.0f; };
    Level l;
    std::vector<std::pair<Entity, std::unique_ptr<Level>>> alone; // each collider in a level of its own
    for (int i = 0; i < 150; ++i) {
        const float most = i % 20 == 0 ? 40.0f : 3.0f;
        const Transform t{.position = {random(-30, 30), random(-3, 3), random(-30, 30)},
                          .rotation = turn(random(0, 360)) * tilt(random(0, 360))};
        const Collider c{.shape = i % 4 ? Shape::Box : Shape::Capsule,
                         .size = {random(0.1f, most), random(0.1f, 3), random(0.1f, most)}};
        alone.emplace_back(l.w.create(t, c), std::make_unique<Level>());
        alone.back().second->w.create(t, c);
        alone.back().second->c.refresh();
    }
    l.c.refresh();
    bool rays = true, overlaps = true;
    for (int i = 0; i < 300; ++i) {
        const vec3 from(random(-35, 35), random(-3, 3), random(-35, 35));
        const vec3 direction(random(-1, 1), random(-0.3f, 0.3f), random(-1, 1));
        const float reach = i % 2 ? 100.0f : 3.0f;
        const Transform at{.position = from, .rotation = turn(random(0, 360))};
        const Collider shape{.size = {random(0.1f, 5), 1, 1}};
        float nearest = kInf;
        std::vector<Entity> found;
        for (const auto& [e, level] : alone) {
            if (const auto hit = level->c.raycast(from, direction, reach)) nearest = std::min(nearest, hit->distance);
            if (!level->c.overlap(at, shape).empty()) found.push_back(e);
        }
        const auto hit = l.c.raycast(from, direction, reach);
        rays = rays && (hit ? hit->distance : kInf) == nearest;
        overlaps = overlaps && l.c.overlap(at, shape) == found;
    }
    CHECK(rays);
    CHECK(overlaps);
}
