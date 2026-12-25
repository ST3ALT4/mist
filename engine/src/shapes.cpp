#include "shapes.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace mist {

Solid place(const Transform& t, const Collider& c) {
    const quat rotation = glm::normalize(t.rotation);
    const vec3 size = glm::abs(c.size * t.scale);
    Solid s;
    s.shape = c.shape;
    s.center = t.position + rotation * (c.offset * t.scale);
    if (c.shape == Shape::Box) {
        s.half = size * 0.5f;
        s.axes = glm::mat3_cast(rotation);
    } else {
        s.radius = std::abs(c.size.x) * std::max(std::abs(t.scale.x), std::abs(t.scale.z)) * 0.5f;
        s.half.y = std::max(size.y * 0.5f - s.radius, 0.0f);
    }
    return s;
}

Aabb bounds(const Solid& s) {
    vec3 extent = s.half + s.radius;
    if (s.shape == Shape::Box)
        extent = glm::abs(s.axes[0]) * s.half.x + glm::abs(s.axes[1]) * s.half.y + glm::abs(s.axes[2]) * s.half.z;
    return {s.center - extent, s.center + extent};
}

namespace {

vec3 to_local(const Solid& box, vec3 v) { return v * box.axes; } // the transpose, so the inverse turn

// The core line passes through the box: the shortest way to pull it out, by the
// separating axes of a line and a box.
Contact deep_contact(const Solid& box, const Solid& capsule, vec3 middle, vec3 reach) {
    float least = std::numeric_limits<float>::max();
    vec3 normal(0, 1, 0);
    auto consider = [&](vec3 axis, float extent) {
        const float offset = glm::dot(axis, middle);
        const float depth = extent + std::abs(glm::dot(axis, reach)) - std::abs(offset);
        if (depth >= least - 1e-5f) return; // near ties go to the earlier axis, so that rounding does not decide
        least = depth;
        normal = offset < 0 ? -axis : axis;
    };
    for (int i : {1, 0, 2}) {
        vec3 axis(0);
        axis[i] = 1;
        consider(axis, box.half[i]);
    }
    for (int i = 0; i < 3; ++i) {
        vec3 edge(0);
        edge[i] = 1;
        const vec3 axis = glm::cross(reach, edge);
        const float length = glm::length(axis);
        if (length > 1e-4f) consider(axis / length, glm::dot(glm::abs(axis / length), box.half));
    }
    const vec3 world = box.axes * normal;
    return {-least - capsule.radius, world, capsule.center + world * least};
}

Contact box_contact(const Solid& box, const Solid& capsule) {
    const vec3 middle = to_local(box, capsule.center - box.center);
    const vec3 reach = to_local(box, vec3(0, capsule.half.y, 0));
    const vec3 bottom = middle - reach, line = reach * 2.0f;

    // The squared distance from the box to the point at `t` on the core line is
    // convex and changes form only where the line crosses a face's plane. Its
    // slope tells which side of a crossing the minimum is on.
    auto slope = [&](float t) {
        const vec3 p = bottom + line * t;
        return glm::dot(line, p - glm::clamp(p, -box.half, box.half));
    };
    float low = 0, high = 1;
    float t = 0;
    const float slope_low = slope(0), slope_high = slope(1);
    if (slope_low < 0 && slope_high <= 0) {
        t = 1;
    } else if (slope_low < 0) {
        for (int i = 0; i < 3; ++i) {
            if (std::abs(line[i]) < 1e-9f) continue;
            for (const float face : {-box.half[i], box.half[i]}) {
                const float crossing = (face - bottom[i]) / line[i];
                if (crossing <= low || crossing >= high) continue;
                (slope(crossing) < 0 ? low : high) = crossing;
            }
        }
        const float a = slope(low), b = slope(high);
        t = b > a ? low + (high - low) * std::clamp(-a / (b - a), 0.0f, 1.0f) : low;
    }

    const vec3 p = bottom + line * t;
    const vec3 q = glm::clamp(p, -box.half, box.half);
    const float distance = glm::length(p - q);
    if (distance < 1e-6f) return deep_contact(box, capsule, middle, reach);
    return {distance - capsule.radius, box.axes * ((p - q) / distance), box.center + box.axes * q};
}

Contact capsule_contact(const Solid& solid, const Solid& capsule) {
    const vec3 between = capsule.center - solid.center;
    const float reach = solid.half.y + capsule.half.y;
    // Level with each other unless one core line is wholly above the other.
    const vec3 gap(between.x, between.y - std::clamp(between.y, -reach, reach), between.z);
    const float distance = glm::length(gap);
    const vec3 normal = distance > 1e-6f ? gap / distance : vec3(1, 0, 0);
    const float y = std::clamp(capsule.center.y - capsule.half.y, solid.center.y - solid.half.y,
                               solid.center.y + solid.half.y);
    return {distance - solid.radius - capsule.radius, normal,
            vec3(solid.center.x, y, solid.center.z) + normal * solid.radius};
}

std::optional<SurfaceHit> ray_box(const Solid& box, vec3 origin, vec3 direction, float max_distance) {
    const vec3 o = to_local(box, origin - box.center), d = to_local(box, direction);
    float enter = 0, leave = max_distance;
    int axis = -1;
    for (int i = 0; i < 3; ++i) {
        if (std::abs(d[i]) < 1e-9f) {
            if (std::abs(o[i]) > box.half[i]) return {};
            continue;
        }
        const float towards = d[i] > 0 ? 1.0f : -1.0f;
        const float in = (-towards * box.half[i] - o[i]) / d[i], out = (towards * box.half[i] - o[i]) / d[i];
        if (in > enter) {
            enter = in;
            axis = i;
        }
        leave = std::min(leave, out);
    }
    if (enter > leave) return {};
    if (axis < 0) return SurfaceHit{0, -direction};
    return SurfaceHit{enter, d[axis] > 0 ? -box.axes[axis] : box.axes[axis]};
}

std::optional<SurfaceHit> ray_capsule(const Solid& capsule, vec3 origin, vec3 direction, float max_distance) {
    const vec3 o = origin - capsule.center;
    auto from_core = [&](vec3 p) { return p - vec3(0, std::clamp(p.y, -capsule.half.y, capsule.half.y), 0); };
    if (glm::length(from_core(o)) <= capsule.radius) return SurfaceHit{0, -direction};

    // The surface is a tube and two balls. Each entry point is a root of a quadratic.
    float nearest = std::numeric_limits<float>::infinity();
    auto entry = [&](vec3 from, vec3 along, bool tube) {
        const float a = glm::dot(along, along);
        if (a < 1e-12f) return;
        // Measured from the point nearest the axis, which keeps far away hits precise.
        const float middle = -glm::dot(from, along) / a;
        const vec3 miss = from + along * middle;
        const float inside = capsule.radius * capsule.radius - glm::dot(miss, miss);
        if (inside < 0) return;
        const float t = middle - std::sqrt(inside / a);
        if (t < 0 || (tube && std::abs(o.y + direction.y * t) > capsule.half.y)) return;
        nearest = std::min(nearest, t);
    };
    entry({o.x, 0, o.z}, {direction.x, 0, direction.z}, true);
    entry(o - vec3(0, capsule.half.y, 0), direction, false);
    entry(o + vec3(0, capsule.half.y, 0), direction, false);
    if (!(nearest <= max_distance)) return {};
    const vec3 out = from_core(o + direction * nearest);
    const float length = glm::length(out);
    return SurfaceHit{nearest, length > 0 ? out / length : -direction};
}

// Separating axes: the faces of both boxes, and the cross products of their edges.
bool boxes_overlap(const Solid& a, const Solid& b) {
    const vec3 between = b.center - a.center;
    auto apart = [&](vec3 axis) {
        const float length = glm::length(axis);
        if (length < 1e-4f) return false; // parallel edges: the faces decide
        const float reach = glm::dot(glm::abs(axis * a.axes), a.half) + glm::dot(glm::abs(axis * b.axes), b.half);
        return std::abs(glm::dot(between, axis)) >= reach;
    };
    for (int i = 0; i < 3; ++i) {
        if (apart(a.axes[i]) || apart(b.axes[i])) return false;
        for (int j = 0; j < 3; ++j)
            if (apart(glm::cross(a.axes[i], b.axes[j]))) return false;
    }
    return true;
}

} // namespace

Contact contact(const Solid& solid, const Solid& capsule) {
    return solid.shape == Shape::Box ? box_contact(solid, capsule) : capsule_contact(solid, capsule);
}

std::optional<SurfaceHit> ray_hit(const Solid& solid, vec3 origin, vec3 direction, float max_distance) {
    return solid.shape == Shape::Box ? ray_box(solid, origin, direction, max_distance)
                                     : ray_capsule(solid, origin, direction, max_distance);
}

bool overlaps(const Solid& a, const Solid& b) {
    if (b.shape == Shape::Capsule) return contact(a, b).distance < 0;
    if (a.shape == Shape::Capsule) return contact(b, a).distance < 0;
    return boxes_overlap(a, b);
}

} // namespace mist
