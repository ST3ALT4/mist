#include "triangles.h"

#include <algorithm>
#include <cmath>

namespace mist {

TriangleTree::TriangleTree(const std::vector<vec3>& corners) {
    float furthest = 0;
    for (size_t i = 0; i + 2 < corners.size(); i += 3) {
        const Triangle t{corners[i], corners[i + 1] - corners[i], corners[i + 2] - corners[i]};
        const float area = glm::length(glm::cross(t.ab, t.ac));
        const float longest = std::max({glm::length(t.ab), glm::length(t.ac), glm::length(t.ac - t.ab)});
        // Also leaves out what is not a number. A sliver has no direction to speak of.
        if (!(area > 1e-6f * longest * longest) || !std::isfinite(area)) continue;
        triangles_.push_back(t);
        const Aabb box = bounds(t);
        const vec3 far = glm::max(glm::abs(box.min), glm::abs(box.max));
        furthest = std::max({furthest, far.x, far.y, far.z});
    }
    // The margin keeps rays from slipping between two boxes that share a side.
    if (!triangles_.empty()) build(0, uint32_t(triangles_.size()), 1e-6f + furthest * 1e-6f);
}

// Splits at the median along the longest side, so the depth is known.
void TriangleTree::build(uint32_t first, uint32_t count, float margin) {
    const auto begin = triangles_.begin() + first;
    Aabb box = bounds(*begin);
    Aabb middles{begin->a * 3.0f + begin->ab + begin->ac, begin->a * 3.0f + begin->ab + begin->ac};
    for (auto t = begin; t != begin + count; ++t) {
        const Aabb b = bounds(*t);
        const vec3 middle = t->a * 3.0f + t->ab + t->ac; // three times it, which sorts the same
        box = {glm::min(box.min, b.min), glm::max(box.max, b.max)};
        middles = {glm::min(middles.min, middle), glm::max(middles.max, middle)};
    }
    const size_t node = nodes_.size();
    nodes_.push_back({{box.min - margin, box.max + margin}, first, count});
    if (count <= 4) return;

    const vec3 size = middles.max - middles.min;
    const int axis = size.x >= size.y && size.x >= size.z ? 0 : size.y >= size.z ? 1 : 2;
    const uint32_t half = count / 2;
    auto key = [axis](const Triangle& t) { return t.a[axis] * 3 + t.ab[axis] + t.ac[axis]; };
    std::nth_element(begin, begin + half, begin + count,
                     [&](const Triangle& a, const Triangle& b) { return key(a) < key(b); });
    build(first, half, margin);
    nodes_[node].first = uint32_t(nodes_.size());
    nodes_[node].count = 0;
    build(first + half, count - half, margin);
}

std::optional<TriangleTree::RayHit> TriangleTree::ray(vec3 origin, vec3 direction, float max_distance) const {
    std::optional<RayHit> best;
    float reach = max_distance;
    auto enter = [&](const Aabb& box) {
        float in = 0, out = reach;
        for (int i = 0; i < 3; ++i) {
            if (direction[i] == 0) {
                if (origin[i] < box.min[i] || origin[i] > box.max[i]) return false;
                continue;
            }
            const float a = (box.min[i] - origin[i]) / direction[i], b = (box.max[i] - origin[i]) / direction[i];
            in = std::max(in, std::min(a, b));
            out = std::min(out, std::max(a, b));
        }
        return in <= out;
    };
    const float speed = glm::length(direction);
    visit(enter, [&](const Triangle& t) {
        const vec3 normal = glm::cross(t.ab, t.ac);
        const float towards = glm::dot(direction, normal), area = glm::length(normal);
        if (std::abs(towards) <= 1e-7f * area * speed) return; // edge on
        const vec3 from = origin - t.a;
        const float distance = -glm::dot(from, normal) / towards;
        if (!(distance >= 0 && distance <= reach) || (best && distance == reach)) return;
        const vec3 p = from + direction * distance;
        const float v = glm::dot(glm::cross(p, t.ac), normal) / (area * area);
        const float w = glm::dot(glm::cross(t.ab, p), normal) / (area * area);
        constexpr float kSlack = -1e-5f; // no gaps between neighbours
        if (v < kSlack || w < kSlack || v + w > 1 - kSlack) return;
        best = RayHit{distance, &t};
        reach = distance;
    });
    return best;
}

} // namespace mist
