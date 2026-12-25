// The solid triangles of a model, in a tree that quickly finds the few near a place.
#pragma once

#include "shapes.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace mist {

class TriangleTree {
public:
    // Three corners for each triangle. Those without an area are left out.
    explicit TriangleTree(const std::vector<vec3>& corners);

    bool empty() const { return triangles_.empty(); }
    const Aabb& bounds() const { return nodes_[0].box; } // not if empty

    struct Triangle {
        vec3 a, ab, ac; // a corner, and the ways from it to the others
    };

    // Calls fn(const Triangle&) for each triangle whose bounds overlap `box`.
    template <class Fn>
    void near(const Aabb& box, Fn&& fn) const {
        visit([&](const Aabb& node) { return node.overlaps(box); },
              [&](const Triangle& t) {
                  if (bounds(t).overlaps(box)) fn(t);
              });
    }

    struct RayHit {
        float distance; // in lengths of `direction`
        const Triangle* triangle;
    };
    // The first triangle along the ray, from either side.
    std::optional<RayHit> ray(vec3 origin, vec3 direction, float max_distance) const;

private:
    struct Node {
        Aabb box;
        uint32_t first; // triangle of a leaf, or the second child; the first child is the next node
        uint32_t count; // of triangles, 0 if this is not a leaf
    };
    static Aabb bounds(const Triangle& t) {
        const vec3 b = t.a + t.ab, c = t.a + t.ac;
        return {glm::min(t.a, glm::min(b, c)), glm::max(t.a, glm::max(b, c))};
    }
    void build(uint32_t first, uint32_t count, float margin);

    template <class Enter, class Fn>
    void visit(Enter&& enter, Fn&& fn) const {
        if (nodes_.empty()) return;
        uint32_t stack[64]; // halving 2^32 triangles takes 32 levels
        int size = 0;
        stack[size++] = 0;
        while (size > 0) {
            const uint32_t index = stack[--size];
            const Node& node = nodes_[index];
            if (!enter(node.box)) continue;
            if (node.count) {
                for (uint32_t i = 0; i < node.count; ++i) fn(triangles_[node.first + i]);
            } else {
                stack[size++] = node.first;
                stack[size++] = index + 1;
            }
        }
    }

    std::vector<Node> nodes_;
    std::vector<Triangle> triangles_;
};

} // namespace mist
