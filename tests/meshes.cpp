#include "level.h"
#include "shapes.h"
#include "test.h"
#include "triangles.h"

#include <random>
#include <stdexcept>

namespace {

struct Random {
    std::mt19937 rng;
    float operator()(float low, float high) { return low + (high - low) * float(rng() % 100000) / 100000.0f; }
    vec3 point(float reach) {
        const float x = (*this)(-reach, reach), y = (*this)(-reach, reach);
        return {x, y, (*this)(-reach, reach)};
    }
};

// Hills over a square, with the height given by `height(x, z)`.
template <class Height>
std::vector<vec3> hills(float half, int squares, Height&& height) {
    std::vector<vec3> out;
    auto corner = [&](int i, int j) {
        const float x = (float(i) / float(squares) * 2 - 1) * half, z = (float(j) / float(squares) * 2 - 1) * half;
        return vec3(x, height(x, z), z);
    };
    for (int i = 0; i < squares; ++i)
        for (int j = 0; j < squares; ++j)
            out.insert(out.end(), {corner(i, j), corner(i, j + 1), corner(i + 1, j), corner(i + 1, j),
                                   corner(i, j + 1), corner(i + 1, j + 1)});
    return out;
}

template <class Fn>
bool refused(Fn&& fn) {
    try {
        fn();
    } catch (const std::logic_error&) {
        return true;
    }
    return false;
}

} // namespace

// The distance from a capsule to a triangle, against the least over many points of both.
TEST(mesh_triangle_contact_is_the_nearest) {
    Random random{std::mt19937(1)};
    int wrong = 0, apart = 0;
    for (int i = 0; i < 400; ++i) {
        const vec3 a = random.point(2), ab = random.point(2), ac = random.point(2);
        if (glm::length(glm::cross(ab, ac)) < 0.05f) continue;
        Solid capsule;
        capsule.shape = Shape::Capsule;
        capsule.center = random.point(2);
        capsule.half.y = i % 5 ? random(0, 1.5f) : 0;
        capsule.radius = 0.3f;
        const Contact c = contact(triangle(a, ab, ac), capsule);
        float least = kInf;
        constexpr int n = 60;
        for (int u = 0; u <= n; ++u) {
            for (int v = 0; u + v <= n; ++v) {
                const vec3 p = a + (ab * float(u) + ac * float(v)) / float(n);
                vec3 way = capsule.center - p;
                way.y -= std::clamp(way.y, -capsule.half.y, capsule.half.y);
                least = std::min(least, glm::length(way));
            }
        }
        if (c.distance < -capsule.radius + 1e-5f) { // the core goes through: moved out, it only touches
            capsule.center -= c.normal * c.distance;
            wrong += contact(triangle(a, ab, ac), capsule).distance < -1e-3f;
            wrong += least > 0.1f;
            continue;
        }
        ++apart;
        const float distance = c.distance + capsule.radius;
        wrong += distance > least + 1e-4f || distance < least - 0.08f;
        wrong += std::abs(glm::length(c.normal) - 1) > 1e-4f;
        // From the contact point along the normal lies the core line.
        vec3 miss = c.point + c.normal * distance - capsule.center;
        miss.y -= std::clamp(miss.y, -capsule.half.y, capsule.half.y);
        wrong += glm::length(miss) > 1e-3f;
    }
    CHECK(wrong == 0);
    CHECK(apart > 200);
}

TEST(mesh_tree_finds_what_brute_force_finds) {
    Random random{std::mt19937(2)};
    std::vector<vec3> corners;
    for (int i = 0; i < 500; ++i) {
        const vec3 at = random.point(20);
        for (int k = 0; k < 3; ++k) corners.push_back(at + random.point(i % 50 ? 1.0f : 15.0f));
    }
    const TriangleTree tree(corners);
    std::vector<TriangleTree> alone;
    for (size_t i = 0; i < corners.size(); i += 3) alone.emplace_back(std::vector(&corners[i], &corners[i] + 3));
    bool rays = true, boxes = true;
    int hits = 0;
    for (int i = 0; i < 1500; ++i) {
        const vec3 from = random.point(25);
        const vec3 direction = i % 3 ? random.point(1) : vec3(0, -1, 0);
        const float reach = i % 2 ? 100.0f : 5.0f;
        float nearest = kInf;
        for (const TriangleTree& one : alone)
            if (const auto hit = one.ray(from, direction, reach)) nearest = std::min(nearest, hit->distance);
        const auto hit = tree.ray(from, direction, reach);
        hits += hit.has_value();
        rays = rays && (hit ? hit->distance : kInf) == nearest;

        const Aabb box{from - 2.0f, from + vec3(1, 2, 3)};
        int expected = 0, found = 0;
        for (const TriangleTree& one : alone) one.near(box, [&](const auto&) { ++expected; });
        tree.near(box, [&](const auto&) { ++found; });
        boxes = boxes && expected == found;
    }
    CHECK(rays);
    CHECK(boxes);
    CHECK(hits > 100);
}

TEST(mesh_box_overlap) {
    // Against the same box as a mesh: they overlap if the smaller one is not wholly inside.
    Random random{std::mt19937(3)};
    Level solid, surface;
    const Transform t{.rotation = turn(30) * tilt(50)};
    const vec3 size(3, 2, 1);
    solid.w.create(t, Collider{.size = size});
    surface.w.create(t, Collider::mesh(surface.model(box_corners(size))));
    solid.c.refresh();
    surface.c.refresh();
    int wrong = 0, found = 0; // the shapes below are too thick to fit inside
    for (int i = 0; i < 2000; ++i) {
        const Transform at{.position = random.point(3), .rotation = turn(random(0, 360)) * tilt(random(0, 360))};
        for (const Collider& shape : {Collider{.size = {1.5f, 1.5f, 1.5f}}, Collider::capsule(1.2f, 1.8f)}) {
            const bool a = !solid.c.overlap(at, shape).empty(), b = !surface.c.overlap(at, shape).empty();
            wrong += a != b;
            found += a;
        }
    }
    CHECK(wrong == 0);
    CHECK(found > 200);
}

TEST(mesh_raycast) {
    Level l;
    const Entity e = l.w.create(Transform{.position = {5, 0, 0}}, Collider::mesh(l.model(box_corners(vec3(2)))));
    l.c.refresh();
    const auto front = l.c.raycast({0, 0, 0}, {7, 0, 0}, 100);
    CHECK(front && front->entity == e && near(front->distance, 4) && near(front->normal, {-1, 0, 0}));
    CHECK(front && near(front->point, {4, 0, 0}));
    const auto from_inside = l.c.raycast({5, 0, 0}, {0, 1, 0}, 100); // only the surface is there
    CHECK(from_inside && near(from_inside->distance, 1) && near(from_inside->normal, {0, -1, 0}));
    CHECK(!l.c.raycast({0, 0, 0}, {1, 0, 0}, 3.9f));
    CHECK(!l.c.raycast({0, 1.1f, 0}, {1, 0, 0}, 100));

    // No ray slips between the triangles.
    Level h;
    h.w.create(Transform{}, Collider::mesh(h.model(hills(10, 40, [](float x, float z) { return std::sin(x + z); }))));
    h.c.refresh();
    Random random{std::mt19937(4)};
    int missed = 0;
    for (int i = 0; i < 20000; ++i) {
        const float x = float(int(random.rng() % 39) - 19) * 0.5f; // along the seams
        missed += !h.c.raycast({x, 5, random(-9, 9)}, {0, -1, 0}, 100);
        missed += !h.c.raycast({random(-5, 5), 5, random(-5, 5)}, {random(-0.5f, 0.5f), -1, random(-0.5f, 0.5f)}, 100);
    }
    CHECK(missed == 0);
}

TEST(mesh_transform) {
    // Turned, stretched and mirrored like the box beside it.
    Random random{std::mt19937(5)};
    const vec3 size(1, 2, 0.5f);
    for (const vec3 scale : {vec3(1), vec3(2, 0.5f, 3), vec3(-1, 1, 2)}) {
        const Transform t{.position = {3, 1, -2}, .rotation = turn(40) * tilt(25), .scale = scale};
        const vec3 offset(0.5f, 0, 1);
        Level box, mesh;
        box.w.create(t, Collider{.size = size, .offset = offset});
        Collider c = Collider::mesh(mesh.model(box_corners(size)));
        c.offset = offset;
        mesh.w.create(t, c);
        box.c.refresh();
        mesh.c.refresh();
        int wrong = 0, hits = 0;
        for (int i = 0; i < 2000; ++i) {
            const vec3 from = t.position + glm::normalize(random.point(1) + vec3(0, 0, 1e-3f)) * 12.0f;
            const vec3 way = t.position + random.point(2) - from;
            const auto a = box.c.raycast(from, way, 100), b = mesh.c.raycast(from, way, 100);
            hits += a.has_value();
            if (a && b) wrong += !near(a->distance, b->distance) || glm::dot(a->normal, b->normal) < 0.999f;
            else wrong += a.has_value() != b.has_value();
        }
        CHECK(wrong <= 2); // rays that graze an edge
        CHECK(hits > 100);
    }
}

TEST(mesh_arch_lets_through) {
    // One mesh with a way through it, which no box or hull round it would leave open.
    std::vector<vec3> arch;
    auto part = [&](vec3 min, vec3 max) {
        for (const vec3 p : box_corners(max - min)) arch.push_back(p + (min + max) * 0.5f);
    };
    part({3, 0, -3}, {4, 3, -1});
    part({3, 0, 1}, {4, 3, 3});
    part({3, 2, -1}, {4, 3, 1});
    Level l;
    l.floor();
    l.w.create(Transform{}, Collider::mesh(l.model(arch)));
    const Entity through = l.hero({0, 0, 0}, {4, 0, 0}), blocked = l.hero({0, 0, 2}, {4, 0, 0});
    l.step(120);
    CHECK(near(l.at(through), {8, 0, 0}, 0.02f));
    CHECK(near(l.at(blocked), {2.7f, 0, 2}));
    l.w.get<Transform>(through).position = {3.5f, 0, 0};
    l.character(through).velocity = {0, 9, 0};
    l.step(5);
    CHECK(l.at(through).y < 0.401f); // its head meets the top of the arch
}

TEST(mesh_hills_are_walked_at_full_speed) {
    auto height = [](float x, float z) { return 0.8f * std::sin(x * 0.5f) + 0.5f * std::cos(z * 0.7f); };
    for (const int squares : {30, 120, 300}) { // of 2 m, 50 cm and 20 cm
        Level l;
        l.w.create(Transform{}, Collider::mesh(l.model(hills(30, squares, height))));
        const Entity e = l.hero({-20, 3, -5}, {0, 0, 0});
        l.step(60);
        l.character(e).velocity = {5, 0, 1};
        bool grounded = true, on_it = true;
        for (int i = 0; i < 480; ++i) {
            l.step();
            grounded = grounded && l.character(e).grounded;
            const vec3 p = l.at(e);
            // The round end touches a slope beside the middle, which is then a little above it.
            const auto below = l.c.raycast(p + vec3(0, 1, 0), {0, -1, 0}, 2, ~0u, e);
            on_it = on_it && below && below->distance > 0.999f && below->distance < 1.06f;
        }
        CHECK(grounded);
        CHECK(on_it);
        CHECK(near(l.at(e).x, 20, 0.2f) && near(l.at(e).z, 3, 0.2f));
    }
}

TEST(mesh_cave_holds_everyone) {
    // A crumpled ball seen from inside, with fast, jumping characters in it.
    for (unsigned seed = 1; seed <= 6; ++seed) {
        Random random{std::mt19937(seed)};
        constexpr int rings = 12, sides = 18;
        std::vector<std::vector<vec3>> points(rings + 1, std::vector<vec3>(sides));
        for (int r = 0; r <= rings; ++r) {
            for (int s = 0; s < sides; ++s) {
                const float up = float(r) / rings * 3.14159265f, round = float(s) / sides * 6.2831853f;
                const float radius = r == 0 || r == rings ? 6.0f : random(4.5f, 7.5f);
                points[size_t(r)][size_t(s)] =
                    vec3(std::sin(up) * std::cos(round), -std::cos(up), std::sin(up) * std::sin(round)) * radius;
            }
        }
        for (int s = 0; s < sides; ++s) points[0][size_t(s)] = {0, -6, 0}, points[rings][size_t(s)] = {0, 6, 0};
        std::vector<vec3> corners;
        for (int r = 0; r < rings; ++r) {
            for (int s = 0; s < sides; ++s) {
                const auto& low = points[size_t(r)];
                const auto& high = points[size_t(r + 1)];
                const size_t i = size_t(s), j = size_t((s + 1) % sides);
                corners.insert(corners.end(), {low[i], low[j], high[i], high[i], low[j], high[j]});
            }
        }
        Level l;
        l.w.create(Transform{}, Collider::mesh(l.model(corners)));
        std::vector<Entity> heroes;
        for (int i = 0; i < 8; ++i) heroes.push_back(l.hero({float(i % 3) - 1, float(i / 3) * 1.7f - 2, 0}));
        int out = 0;
        for (int i = 0; i < 600; ++i) {
            for (const Entity e : heroes) {
                Character& c = l.character(e);
                if (random.rng() % 30 == 0) {
                    const float speed = random.rng() % 8 ? 6.0f : 200.0f, angle = random(0, 6.28f);
                    c.velocity.x = std::cos(angle) * speed;
                    c.velocity.z = std::sin(angle) * speed;
                }
                if (c.grounded && random.rng() % 40 == 0) c.velocity.y = 9;
            }
            l.step();
            for (const Entity e : heroes) out += glm::length(l.at(e) + vec3(0, 0.8f, 0)) > 7.5f || l.inside(e);
        }
        CHECK(out == 0);
    }
}

TEST(mesh_rides_and_moves) {
    // A raft of triangles that rises, turns and carries.
    Level l;
    const Entity raft = l.w.create(Transform{}, Collider::mesh(l.model(box_corners({6, 0.4f, 6}))));
    const Entity e = l.hero({1, 0.3f, 0});
    l.step(10);
    for (int i = 0; i < 90; ++i) {
        l.step(1, [&] {
            Transform& t = l.w.get<Transform>(raft);
            t.position += vec3(1, 1, 0) * dt;
            t.rotation = turn(float(i + 1));
        });
    }
    CHECK(l.character(e).grounded && l.character(e).ground == raft);
    CHECK(near(l.at(e), {1.5f, 1.7f, -1}, 0.02f));
}

TEST(mesh_triggers_see_the_surface) {
    Level l;
    const Entity ground = l.w.create(Transform{}, Collider::mesh(l.model(box_corners({20, 1, 20}))));
    const Entity on = l.w.create(Transform{.position = {3, 0.5f, 0}}, Collider{.trigger = true});
    l.w.create(Transform{.position = {3, 5, 0}}, Collider{.trigger = true});
    l.step();
    CHECK(l.c.touches().size() == 1 && l.c.touches()[0].trigger == on && l.c.touches()[0].other == ground);
}

TEST(mesh_wrong_uses_are_refused) {
    Level l;
    const Model box = l.model(box_corners(vec3(1)));
    CHECK(refused([&] { l.c.overlap({}, Collider::mesh(box)); }));
    const Entity e = l.w.create(Transform{}, Collider::mesh({}));
    l.step(); // no model: not solid
    CHECK(!l.c.raycast({0, 5, 0}, {0, -1, 0}, 10));
    l.w.add(e, Collider::mesh({1000}));
    l.step(); // one that is not loaded is only warned about
    CHECK(!l.c.raycast({0, 5, 0}, {0, -1, 0}, 10));
    Collider c = Collider::mesh(box);
    c.trigger = true;
    l.w.add(e, c);
    CHECK(refused([&] { l.step(); }));
    l.w.add(e, Collider::mesh(box));
    l.w.add(e, Character{});
    CHECK(refused([&] { l.step(); }));
    l.w.remove<Character>(e);
    l.step();
}

TEST(mesh_degenerate) {
    Level l;
    std::vector<vec3> bad = {vec3(0),       vec3(0),       vec3(0),        // a point
                             {0, 0, 0},     {1, 0, 0},     {2, 0, 0},      // a line
                             {kNan, 0, 0},  {1, 0, 0},     {0, 0, 1},      // not a number
                             {kInf, 0, 0},  {1, 0, 0},     {0, 0, 1}};
    l.w.create(Transform{}, Collider::mesh(l.model({})));
    l.w.create(Transform{}, Collider::mesh(l.model(bad)));
    for (const vec3 p : box_corners({10, 1, 10})) bad.push_back(p);
    l.w.create(Transform{.position = {0, -0.5f, 0}}, Collider::mesh(l.model(bad)));
    const Model box = l.model(box_corners(vec3(1)));
    for (const vec3 scale : {vec3(0), vec3(1, 0, 1), vec3(kNan), vec3(1e-9f)})
        l.w.create(Transform{.scale = scale}, Collider::mesh(box));
    l.w.create(Transform{.position = {kNan, 0, 0}}, Collider::mesh(box));
    const Entity e = l.hero({0, 1, 0}, {1, 0, 0});
    l.step(120);
    CHECK(near(l.at(e), {2, 0, 0}, 0.01f) && l.character(e).grounded);
}
