#include <mist/collision.h>

#include "shapes.h"
#include "triangles.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <tuple>

namespace mist {

namespace {

constexpr vec3 kUp{0, 1, 0};
constexpr float kTouch = 5e-4f;  // closer than this is touching; large enough for rounding 2 km from the origin
constexpr float kGraze = 3e-4f;  // moving into a surface by less than this share of the way is moving along it
constexpr float kMaxFall = 60.0f;
constexpr float kCell = 2.0f;    // of the grid, in metres
constexpr int kLargeCells = 64;  // colliders covering more cells than this stay out of the grid
constexpr float kFarCell = 1e6f; // so do those further away than this many cells

struct Body {
    Entity entity;
    Solid solid;
    Aabb box;
    uint32_t layer = 1, mask = ~0u;
    bool trigger = false;
    Transform* transform = nullptr; // these two are for characters, and valid only during step()
    Character* character = nullptr;

    // Of a mesh, whose triangles are `solid` one at a time; see for_each_solid.
    const TriangleTree* mesh = nullptr;
    vec3 origin{0};
    glm::mat3 to_world{1}, to_mesh{1};
};

struct CellRange {
    int x0, z0, x1, z1;
};

// One cell that a body covers.
struct Entry {
    int x, z;
    uint32_t body;
};

struct Hit {
    float time; // share of the way travelled, 0 to 1
    Contact contact;
    const Body* body;
};

auto as_tuple(vec3 v) { return std::tuple(v.x, v.y, v.z); }

// Orders bodies by where they are, so that results do not depend on the order
// in which entities were created. Only exact copies fall back to that.
bool before(const Body& a, const Body& b) {
    auto key = [](const Body& body) {
        return std::tuple_cat(as_tuple(body.box.min), as_tuple(body.box.max), std::tuple(body.entity.index));
    };
    return key(a) < key(b);
}

bool finite(vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

// Calls fn(const Solid&) for each convex part of `body` that may be in `box`: all of
// it, or triangles of its mesh.
template <class Fn>
void for_each_solid(const Body& body, const Aabb& box, Fn&& fn) {
    if (!body.mesh) return fn(body.solid);
    const vec3 middle = body.to_mesh * ((box.min + box.max) * 0.5f - body.origin), half = (box.max - box.min) * 0.5f;
    vec3 reach(0);
    for (int i = 0; i < 3; ++i) reach += glm::abs(body.to_mesh[i]) * half[i];
    body.mesh->near({middle - reach, middle + reach}, [&](const TriangleTree::Triangle& t) {
        const vec3 ab = body.to_world * t.ab, ac = body.to_world * t.ac;
        if (glm::cross(ab, ac) != vec3(0)) fn(triangle(body.origin + body.to_world * t.a, ab, ac));
    });
}

std::optional<SurfaceHit> ray_hit(const Body& body, vec3 origin, vec3 unit_direction, float max_distance) {
    if (!body.mesh) return ray_hit(body.solid, origin, unit_direction, max_distance);
    const auto hit = body.mesh->ray(body.to_mesh * (origin - body.origin), body.to_mesh * unit_direction, max_distance);
    if (!hit) return {};
    const vec3 ab = body.to_world * hit->triangle->ab, ac = body.to_world * hit->triangle->ac;
    const vec3 normal = glm::normalize(glm::cross(ab, ac));
    return SurfaceHit{hit->distance, glm::dot(normal, unit_direction) > 0 ? -normal : normal};
}

CellRange cells(const Aabb& box) {
    auto cell = [](float v) { return int(std::floor(std::clamp(v / kCell, -kFarCell, kFarCell))); };
    return {cell(box.min.x), cell(box.min.z), cell(box.max.x), cell(box.max.z)};
}

int64_t cell_count(const CellRange& r) { return (int64_t(r.x1) - r.x0 + 1) * (int64_t(r.z1) - r.z0 + 1); }

// The part of `wanted` that does not go into any of the planes: all of it, or
// along one plane, or along the line where two meet, or nothing. `normals` are
// unit length; flat walls and a flat `wanted` give a flat result.
vec3 clip(vec3 wanted, const vec3* normals, int count) {
    const float slack = -1e-4f * glm::length(wanted);
    auto allowed = [&](vec3 v) {
        for (int i = 0; i < count; ++i)
            if (glm::dot(v, normals[i]) < slack) return false;
        return true;
    };
    if (allowed(wanted)) return wanted;
    vec3 best(0);
    auto consider = [&](vec3 v) {
        if (glm::dot(v, wanted) > glm::dot(best, wanted) && allowed(v)) best = v;
    };
    for (int i = 0; i < count; ++i) consider(wanted - normals[i] * std::min(glm::dot(wanted, normals[i]), 0.0f));
    if (best != vec3(0)) return best;
    for (int i = 0; i < count; ++i) {
        for (int j = i + 1; j < count; ++j) {
            const vec3 line = glm::cross(normals[i], normals[j]);
            const float length2 = glm::dot(line, line);
            if (length2 > 1e-6f) consider(line * (glm::dot(line, wanted) / length2));
        }
    }
    return best;
}

} // namespace

struct Collision::Impl {
    struct SolidModel {
        std::vector<vec3> corners; // until the tree is needed
        std::unique_ptr<const TriangleTree> tree;
    };

    World& world;
    std::vector<SolidModel> models; // by the model's id
    std::vector<Body> bodies;     // everything but characters
    std::vector<Body> characters; // few and always moving, so they are not in the grid
    std::vector<Touch> touches, old_touches;

    // A uniform grid over the ground plane, hashed so that the world has no
    // edges. The bodies in bucket b are entries[starts[b]] to entries[starts[b + 1]].
    std::vector<CellRange> ranges; // by body
    std::vector<uint32_t> starts, large;
    std::vector<Entry> entries;
    mutable std::vector<Hit> hits; // scratch space of sweep()

    explicit Impl(World& w) : world(w) {}

    size_t bucket(int x, int z) const {
        const uint32_t hash = uint32_t(x) * 73856093u ^ uint32_t(z) * 19349663u;
        return (hash ^ hash >> 15) & (starts.size() - 2);
    }

    void refresh() {
        bodies.clear();
        characters.clear();
        world.each<Transform, Collider>([&](Entity e, Transform& t, Collider& c) {
            Character* character = world.try_get<Character>(e);
            if (character && c.shape != Shape::Capsule) throw std::logic_error("a Character needs a capsule Collider");
            Body body{e, {}, {}, c.layer, c.mask, c.trigger};
            if (c.shape == Shape::Mesh) {
                if (!place_mesh(body, t, c)) return;
            } else {
                body.solid = place(t, c);
                body.box = bounds(body.solid);
            }
            if (!finite(body.box.min) || !finite(body.box.max)) return; // nowhere to put it
            if (character) {
                body.transform = &t;
                body.character = character;
                characters.push_back(body);
            } else {
                bodies.push_back(body);
            }
        });
        // The order in which characters move decides who gets past whom.
        std::sort(characters.begin(), characters.end(), before);
        build_grid();
    }

    // Models that never become solid cost no more than their corners.
    const TriangleTree& tree_of(Model model) {
        if (model.id >= models.size()) throw std::logic_error("a mesh Collider needs a model from Engine::load_model");
        SolidModel& m = models[model.id];
        if (!m.tree) {
            m.tree = std::make_unique<TriangleTree>(m.corners);
            m.corners = {};
        }
        return *m.tree;
    }

    // False if nothing of it is solid.
    bool place_mesh(Body& body, const Transform& t, const Collider& c) {
        if (c.trigger) throw std::logic_error("a trigger cannot be a mesh, use a box or capsule");
        const TriangleTree& tree = tree_of(c.model);
        const vec3 least = glm::abs(t.scale);
        if (tree.empty() || !(std::min({least.x, least.y, least.z}) > 1e-6f)) return false;
        const glm::mat3 rotation = glm::mat3_cast(glm::normalize(t.rotation));
        body.mesh = &tree;
        body.origin = t.position + rotation * (c.offset * t.scale);
        for (int i = 0; i < 3; ++i) {
            body.to_world[i] = rotation[i] * t.scale[i];
            for (int j = 0; j < 3; ++j) body.to_mesh[j][i] = rotation[i][j] / t.scale[i];
        }
        const Aabb& box = tree.bounds();
        const vec3 middle = body.origin + body.to_world * ((box.min + box.max) * 0.5f);
        vec3 reach(0);
        for (int i = 0; i < 3; ++i) reach += glm::abs(body.to_world[i]) * ((box.max - box.min)[i] * 0.5f);
        body.box = {middle - reach, middle + reach};
        return true;
    }

    void build_grid() {
        ranges.clear();
        large.clear();
        size_t total = 0;
        for (uint32_t i = 0; i < bodies.size(); ++i) {
            const CellRange r = cells(bodies[i].box);
            ranges.push_back(r);
            if (is_large(r)) large.push_back(i);
            else total += size_t(cell_count(r));
        }
        size_t buckets = 16;
        while (buckets < total * 2) buckets *= 2;

        // Count what goes into each bucket, turn the counts into the ends of
        // the buckets, then fill each from its end down to its start.
        starts.assign(buckets + 1, 0);
        entries.resize(total);
        auto for_each_cell = [&](auto&& fn) {
            for (uint32_t i = 0; i < bodies.size(); ++i) {
                const CellRange& r = ranges[i];
                if (is_large(r)) continue;
                for (int z = r.z0; z <= r.z1; ++z)
                    for (int x = r.x0; x <= r.x1; ++x) fn(bucket(x, z), Entry{x, z, i});
            }
        };
        for_each_cell([&](size_t b, const Entry&) { ++starts[b]; });
        for (size_t b = 1; b <= buckets; ++b) starts[b] += starts[b - 1];
        for_each_cell([&](size_t b, const Entry& e) { entries[--starts[b]] = e; });
    }

    static bool is_large(const CellRange& r) {
        return cell_count(r) > kLargeCells || r.x0 <= -kFarCell || r.z0 <= -kFarCell || r.x1 >= kFarCell ||
               r.z1 >= kFarCell;
    }

    // Calls fn(const Body&) once for each body whose bounds overlap `box`, in no useful order.
    template <class Fn>
    void near(const Aabb& box, Fn&& fn) const {
        auto visit = [&](const Body& body) {
            if (body.box.overlaps(box)) fn(body);
        };
        const CellRange range = cells(box);
        if (cell_count(range) > int64_t(bodies.size())) {
            for (const Body& body : bodies) visit(body);
        } else {
            for (int z = range.z0; z <= range.z1; ++z) {
                for (int x = range.x0; x <= range.x1; ++x) {
                    const size_t b = bucket(x, z);
                    for (uint32_t i = starts[b]; i < starts[b + 1]; ++i) {
                        const Entry& e = entries[i];
                        if (e.x != x || e.z != z) continue; // a different cell with the same hash
                        // A body in several of these cells is reported from the first only.
                        const CellRange& r = ranges[e.body];
                        if (x == std::max(range.x0, r.x0) && z == std::max(range.z0, r.z0)) visit(bodies[e.body]);
                    }
                }
            }
            for (const uint32_t i : large) visit(bodies[i]);
        }
        for (const Body& body : characters) visit(body);
    }

    static bool notice(const Body& a, const Body& b) {
        return a.entity != b.entity && (a.mask & b.layer) && (b.mask & a.layer);
    }
    static bool blocks(const Body& other, const Body& me) { return !other.trigger && notice(other, me); }

    // Where along `way` the character first touches something it moves into.
    //
    // The distance between two convex shapes, one of them moving straight, is a
    // convex function of time. Stepping to where the current contact plane would
    // be reached (Newton's method) therefore never goes past the touch, however
    // fast the movement or thin the wall.
    std::optional<Hit> sweep(const Body& me, vec3 way, Entity ignore = {}) const {
        const float length = glm::length(way);
        if (!(length > 1e-7f)) return {};
        const float same = kTouch / length; // hits closer together than this count as simultaneous
        Aabb box{glm::min(me.box.min, me.box.min + way) - kTouch, glm::max(me.box.max, me.box.max + way) + kTouch};
        hits.clear();
        float first = 1;
        near(box, [&](const Body& body) {
            if (!blocks(body, me) || body.entity == ignore) return;
            for_each_solid(body, box, [&](const Solid& solid) {
                Solid moving = me.solid;
                float time = 0;
                Contact c{};
                for (int i = 0; i < 32; ++i) {
                    moving.center = me.solid.center + way * time;
                    c = contact(solid, moving);
                    const float approach = -glm::dot(way, c.normal);
                    // Head on, stop at a small gap. At a shallow angle use that gap up first: sliding along a
                    // wall or floor made of several boxes or triangles would otherwise catch on every seam.
                    const bool shallow = approach < 0.1f * length;
                    if (c.distance <= (shallow ? kTouch * 0.1f : kTouch)) {
                        if (approach <= kGraze * length) return;
                        break;
                    }
                    if (approach <= 0) return;
                    time += (c.distance - (shallow ? 0 : kTouch * 0.5f)) / approach;
                    if (time > first + same) return;
                }
                first = std::min(first, time);
                hits.push_back({std::min(time, 1.0f), c, &body});
            });
        });

        // Of simultaneous hits, the one most in the way.
        const Hit* best = nullptr;
        auto rank = [&](const Hit& h) { return std::tuple_cat(std::tuple(glm::dot(h.contact.normal, way)),
                                                              as_tuple(h.contact.normal)); };
        for (const Hit& h : hits) {
            if (h.time > first + same) continue;
            if (!best || rank(h) < rank(*best) || (rank(h) == rank(*best) && before(*h.body, *best->body))) best = &h;
        }
        if (!best) return {};
        Hit hit = *best;
        hit.time = std::min(hit.time, first); // going on to a slightly later one would enter the first
        return hit;
    }

    static void move(Body& me, vec3 by) {
        me.solid.center += by;
        me.box = bounds(me.solid);
    }

    // Moves until something is in the way.
    std::optional<Hit> advance(Body& me, vec3 way, Entity ignore = {}) const {
        const auto hit = sweep(me, way, ignore);
        move(me, hit ? way * hit->time : way);
        return hit;
    }

    static float feet(const Body& me) { return me.solid.center.y - me.solid.half.y - me.solid.radius; }

    static float slope_limit(const Character& c) { return std::clamp(c.max_slope, 0.0f, glm::radians(85.0f)); }
    static bool walkable(const Character& c, vec3 normal) { return normal.y >= std::cos(slope_limit(c)) - 1e-4f; }

    // A capsule touching the edge of a step gets a normal between those of the
    // two faces that meet there. This finds the normal of the upper one.
    static vec3 surface_normal(const Hit& hit) {
        const vec3 n = hit.contact.normal;
        const float side = std::sqrt(n.x * n.x + n.z * n.z);
        const vec3 inwards = side > 1e-6f ? vec3(-n.x, 0, -n.z) / side * 0.002f : vec3(0);
        const auto above = ray_hit(*hit.body, hit.contact.point + inwards + kUp * 0.05f, -kUp, 0.1f);
        return above && above->distance > 0 ? above->normal : n;
    }

    // Can the character stand on this? Yes on gentle ground. The edge of a step
    // also carries it, however far out it is: that is what being halfway up or
    // down a stair looks like. An edge is a step if the floor in front is not too far down.
    bool supports(const Body& me, const Hit& hit) const {
        const Character& c = *me.character;
        const vec3 n = hit.contact.normal;
        if (walkable(c, n)) return true;
        if (!walkable(c, surface_normal(hit))) return false;
        const vec3 in_front = hit.contact.point + glm::normalize(vec3(n.x, 0, n.z)) * 0.01f + kUp * 0.01f;
        const auto floor = ray(in_front, -kUp, c.step_height + 0.01f + 2 * kTouch,
                               [&](const Body& b) { return blocks(b, me); });
        return floor && walkable(c, floor->normal);
    }

    template <class Filter>
    std::optional<RayHit> ray(vec3 origin, vec3 direction, float max_distance, Filter&& filter) const {
        const vec3 end = origin + direction * max_distance;
        std::optional<RayHit> best;
        const Body* best_body = nullptr;
        near({glm::min(origin, end), glm::max(origin, end)}, [&](const Body& body) {
            if (!filter(body)) return;
            const auto hit = ray_hit(body, origin, direction, max_distance);
            if (!hit || (best && hit->distance > best->distance)) return;
            if (best && hit->distance == best->distance && before(*best_body, body)) return;
            best = RayHit{body.entity, origin + direction * hit->distance, hit->normal, hit->distance};
            best_body = &body;
        });
        return best;
    }

    // Follows a moving floor. Its movement since the start of the update is in Previous.
    void ride(Body& me) const {
        const Entity ground = me.character->ground;
        const Transform* now = world.try_get<Transform>(ground);
        const Previous* previous = world.try_get<Previous>(ground);
        if (!me.character->grounded || !now || !previous || world.has<Character>(ground)) return;
        const Transform& then = previous->transform;
        if (now->position == then.position && now->rotation == then.rotation) return;
        const vec3 at(me.solid.center.x, feet(me), me.solid.center.z);
        const vec3 on_it = glm::inverse(glm::normalize(then.rotation)) * (at - then.position);
        const vec3 way = now->position + glm::normalize(now->rotation) * on_it - at;
        if (finite(way)) advance(me, way, ground);
    }

    std::optional<Hit> deepest(const Body& me, bool among_characters) const {
        std::optional<Hit> worst;
        near(me.box, [&](const Body& body) {
            if (bool(body.character) != among_characters || !blocks(body, me)) return;
            for_each_solid(body, me.box, [&](const Solid& solid) {
                const Contact c = contact(solid, me.solid);
                if (c.distance >= -kTouch) return;
                if (worst && c.distance > worst->contact.distance) return;
                if (worst && c.distance == worst->contact.distance && before(*worst->body, body)) return;
                worst = Hit{0, c, &body};
            });
        });
        return worst;
    }

    // Gets out of whatever it starts inside: placed there by the game, or run
    // into by something that moved.
    void push_out(Body& me) const {
        auto way_out = [](const Hit& h) { return h.contact.normal * (kTouch * 0.5f - h.contact.distance); };
        // Out of other characters first, stopping at walls, so that a crowd cannot push anyone through one.
        for (int i = 0; i < 4; ++i) {
            const auto hit = deepest(me, true);
            if (!hit) break;
            advance(me, way_out(*hit));
        }
        for (int i = 0; i < 8; ++i) {
            const auto hit = deepest(me, false);
            if (!hit) break;
            move(me, way_out(*hit));
        }
    }

    static void stand_on(Body& me, const Hit& hit) {
        Character& c = *me.character;
        c.grounded = true;
        c.ground_normal = walkable(c, hit.contact.normal) ? hit.contact.normal : kUp; // up on the edge of a step
        c.ground = hit.body->entity;
        c.velocity.y = 0;
    }

    // Is this gentle enough to walk onto? The round end of the capsule would
    // also roll over an edge higher than a step, so those count as walls.
    static bool can_walk_onto(const Body& me, const Hit& hit) {
        const Character& c = *me.character;
        if (!walkable(c, hit.contact.normal)) return false;
        return hit.contact.point.y - feet(me) <= c.step_height + 2 * kTouch ||
               glm::dot(surface_normal(hit), hit.contact.normal) > 0.99f;
    }

    // Up, forward and down again. Returns the share of `way` covered, 0 if there is no step here.
    float step_up(Body& me, vec3 way) const {
        const Character& c = *me.character;
        const Body start = me;
        const auto ceiling = advance(me, kUp * c.step_height);
        const float raised = c.step_height * (ceiling ? ceiling->time : 1);
        const auto wall = advance(me, way);
        const float share = wall ? wall->time : 1;
        if (share * glm::length(way) > kTouch) {
            const auto floor = advance(me, -kUp * raised);
            if (floor && floor->contact.point.y - feet(start) <= c.step_height + 2 * kTouch && supports(me, *floor))
                return share;
        }
        me = start;
        return 0;
    }

    // Horizontal movement. `along` is worked out in the ground plane, against
    // walls seen from above; its height then follows the ground, so slopes do
    // not change the speed and steep surfaces cannot be climbed.
    void slide(Body& me, vec3 wanted, bool walking) const {
        vec3 ground = walking ? me.character->ground_normal : kUp;
        std::array<vec3, 6> walls;
        int wall_count = 0;
        float left = 1;
        for (size_t i = 0; i < walls.size() && left > 0; ++i) {
            const vec3 along = clip(wanted * left, walls.data(), wall_count);
            const vec3 way = along - kUp * (glm::dot(ground, along) / ground.y);
            const auto hit = advance(me, way);
            if (!hit) return;
            left *= 1 - hit->time;
            if (can_walk_onto(me, *hit)) {
                ground = hit->contact.normal;
                continue;
            }
            if (walking && me.character->step_height > 0) {
                if (const float share = step_up(me, along * (1 - hit->time)); share > 0) {
                    left *= 1 - share;
                    ground = kUp;
                    continue;
                }
            }
            // The direction, seen from above, in which following the ground
            // leads into the surface. Under a low ceiling that depends on the slope.
            const vec3 n = hit->contact.normal;
            const vec3 wall = n - ground * (n.y / ground.y);
            const float length = std::sqrt(wall.x * wall.x + wall.z * wall.z);
            if (length < 1e-3f) return;
            walls[size_t(wall_count++)] = vec3(wall.x, 0, wall.z) / length;
        }
    }

    // Keeps a walking character on ground that drops away. False if it drops too far.
    bool stay_on_ground(Body& me, float walked) const {
        const Character& c = *me.character;
        const float reach = std::max(c.step_height, walked * std::tan(slope_limit(c))) + 2 * kTouch;
        const auto floor = sweep(me, -kUp * reach);
        if (!floor) return false;
        const Body before_drop = me;
        move(me, -kUp * reach * floor->time);
        if (supports(me, *floor)) {
            stand_on(me, *floor);
            return true;
        }
        me = before_drop;
        return false;
    }

    // Vertical movement in the air: lands on gentle ground, slides down steep
    // ground and along slanted ceilings, stops at flat ones.
    void fall(Body& me, float dt) const {
        Character& c = *me.character;
        c.grounded = false;
        c.ground = {};
        c.ground_normal = kUp;
        c.velocity.y = std::max(c.velocity.y - c.gravity * dt, -kMaxFall);
        const vec3 wanted = kUp * (c.velocity.y * dt);
        const float start = me.solid.center.y;
        const bool down = wanted.y < 0;

        std::array<vec3, 4> surfaces;
        int count = 0;
        std::optional<Hit> last;
        float left = 1;
        while (count < int(surfaces.size())) {
            const vec3 way = clip(wanted * left, surfaces.data(), count);
            const auto hit = advance(me, way);
            if (!hit) break;
            last = hit;
            left *= 1 - hit->time;
            const vec3 n = hit->contact.normal;
            if (walkable(c, down ? n : -n)) {
                if (down) stand_on(me, *hit);
                c.velocity.y = 0;
                return;
            }
            surfaces[size_t(count++)] = n;
        }
        // Wedged between steep surfaces: without this it could never jump out.
        if (down && last && start - me.solid.center.y < -wanted.y * 1e-3f) stand_on(me, *last);
    }

    void move_character(Body& me, float dt) const {
        Character& c = *me.character;
        if (!finite(c.velocity)) c.velocity = vec3(0);
        const vec3 start = me.solid.center;
        ride(me);
        push_out(me);
        const vec3 wanted = vec3(c.velocity.x, 0, c.velocity.z) * dt;
        const bool walking = c.grounded && c.velocity.y <= 0;
        slide(me, wanted, walking);
        if (!walking || !stay_on_ground(me, glm::length(wanted))) fall(me, dt);
        me.transform->position += me.solid.center - start;
    }

    static bool overlaps(const Body& body, const Solid& solid, const Aabb& box) {
        bool found = false;
        for_each_solid(body, box, [&](const Solid& part) { found = found || mist::overlaps(part, solid); });
        return found;
    }

    void find_touches() {
        std::swap(touches, old_touches);
        touches.clear();
        auto key = [](const Touch& t) {
            return std::tuple(t.trigger.index, t.other.index, t.trigger.generation, t.other.generation);
        };
        auto less = [&](const Touch& a, const Touch& b) { return key(a) < key(b); };
        for (const auto* list : {&bodies, &characters}) {
            for (const Body& trigger : *list) {
                if (!trigger.trigger) continue;
                near(trigger.box, [&](const Body& other) {
                    if (!blocks(other, trigger) || !overlaps(other, trigger.solid, trigger.box)) return;
                    Touch t{trigger.entity, other.entity, true};
                    t.began = !std::binary_search(old_touches.begin(), old_touches.end(), t, less);
                    touches.push_back(t);
                });
            }
        }
        std::sort(touches.begin(), touches.end(), less);
    }

    // The entity is still there and still solid.
    bool current(const Body& body) const { return world.has<Collider>(body.entity); }
};

Collision::Collision(World& world) : impl_(std::make_unique<Impl>(world)) { impl_->build_grid(); }
Collision::~Collision() = default;

void Collision::add_model(Model model, std::vector<vec3> corners) {
    if (model.id >= impl_->models.size()) impl_->models.resize(size_t(model.id) + 1);
    impl_->models[model.id] = {std::move(corners), nullptr};
}

void Collision::refresh() { impl_->refresh(); }

void Collision::step(float dt) {
    impl_->refresh();
    for (Body& me : impl_->characters) impl_->move_character(me, dt);
    impl_->find_touches();
}

const std::vector<Touch>& Collision::touches() const { return impl_->touches; }

std::optional<RayHit> Collision::raycast(vec3 origin, vec3 direction, float max_distance, uint32_t mask,
                                         Entity ignore) const {
    const float length = glm::length(direction);
    if (!finite(origin) || !(length > 0) || !std::isfinite(length) || !(max_distance >= 0)) return {};
    // Infinity times a zero component of the direction would not be a number.
    max_distance = std::min(max_distance, 1e9f);
    return impl_->ray(origin, direction / length, max_distance, [&](const Body& b) {
        return !b.trigger && (b.layer & mask) && b.entity != ignore && impl_->current(b);
    });
}

std::vector<Entity> Collision::overlap(const Transform& at, const Collider& shape, uint32_t mask) const {
    if (shape.shape == Shape::Mesh) throw std::logic_error("overlap() cannot look for a mesh");
    std::vector<Entity> found;
    const Solid solid = place(at, shape);
    const Aabb box = bounds(solid);
    if (!finite(box.min) || !finite(box.max)) return found;
    impl_->near(box, [&](const Body& b) {
        if ((b.layer & mask) && impl_->current(b) && Impl::overlaps(b, solid, box)) found.push_back(b.entity);
    });
    std::sort(found.begin(), found.end(), [](Entity a, Entity b) { return a.index < b.index; });
    return found;
}

} // namespace mist
