// Finds what is near a place, for crowds: thousands of enemies, bullets and things to pick up.
// Colliders are for what is solid or has a shape; this only knows points.
#pragma once

#include <algorithm>
#include <cmath>
#include <concepts>
#include <cstdint>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

namespace mist {

// Points on the ground, each with a value such as its Entity. Heights are kept but do not count.
// It does not follow what moves: fill it anew in each update, which is cheap.
//
//     Grid<Entity> enemies{1.0f};
//     ...
//     enemies.clear();
//     world.each<const Transform, const Enemy>([&](Entity e, const Transform& t, const Enemy&) {
//         enemies.add(t.position, e);
//     });
//     enemies.each(bomb, 3, [&](Entity e, vec3 at) { hurt(e); });
//     if (const auto* target = enemies.nearest(hero, 10)) shoot(target->position);
//
// Results come in the same order for the same points, added in the same order.
template <class T>
class Grid {
public:
    struct Item {
        glm::vec3 position;
        T value;
    };

    // `cell` is in metres. Best is about the radius that is asked for most often.
    explicit Grid(float cell = 1) : cell_(cell) {
        if (!(cell > 0)) throw std::logic_error("the cells of a Grid need a size above 0");
    }

    void clear() {
        items_.clear();
        sorted_ = true;
        starts_.assign(1, 0);
    }
    // Not from inside each() or nearest().
    void add(glm::vec3 position, T value) {
        items_.push_back({{position, std::move(value)}, cell_of(position.x), cell_of(position.z)});
        sorted_ = false;
    }
    size_t size() const { return items_.size(); }

    // Calls fn(value, position) for all that are at most `radius` away. If fn returns a bool,
    // true ends the search.
    template <class Fn>
    void each(glm::vec3 at, float radius, Fn&& fn) {
        search(at, radius, [&](const Entry& e, float) {
            if constexpr (std::same_as<std::invoke_result_t<Fn&, const T&, glm::vec3>, bool>)
                return fn(e.item.value, e.item.position);
            else return fn(e.item.value, e.item.position), false;
        });
    }

    // The nearest one, at most `radius` away, for which accept(value, position) is true.
    // Null if there is none. Valid until the next clear() or add().
    template <class Accept>
    const Item* nearest(glm::vec3 at, float radius, Accept&& accept) {
        const Item* best = nullptr;
        float least = 0;
        search(at, radius, [&](const Entry& e, float distance2) {
            if ((!best || distance2 < least) && accept(e.item.value, e.item.position))
                best = &e.item, least = distance2;
            return false;
        });
        return best;
    }
    const Item* nearest(glm::vec3 at, float radius) {
        return nearest(at, radius, [](const T&, glm::vec3) { return true; });
    }

private:
    struct Entry {
        Item item;
        int x, z;
    };

    // Far away places share the outermost cells, so that no number is too large.
    int cell_of(float v) const { return int(std::clamp(std::floor(v / cell_), -1e6f, 1e6f)); }
    size_t bucket(int x, int z) const {
        return (uint32_t(x) * 73856093u ^ uint32_t(z) * 19349663u) & (starts_.size() - 2);
    }

    // Puts what is in the same cell side by side. Several cells may share a bucket.
    void sort() {
        if (std::exchange(sorted_, true)) return;
        size_t buckets = 16;
        while (buckets < items_.size()) buckets *= 2;
        starts_.assign(buckets + 1, 0);
        for (const Entry& e : items_) ++starts_[bucket(e.x, e.z) + 1];
        for (size_t i = 1; i <= buckets; ++i) starts_[i] += starts_[i - 1];
        next_.assign(starts_.begin(), starts_.end() - 1);
        order_.resize(items_.size());
        for (uint32_t i = 0; i < items_.size(); ++i) order_[next_[bucket(items_[i].x, items_[i].z)]++] = i;
        sorted_items_.clear();
        for (uint32_t i : order_) sorted_items_.push_back(std::move(items_[i]));
        items_.swap(sorted_items_);
    }

    template <class Fn>
    void search(glm::vec3 at, float radius, Fn&& fn) {
        if (items_.empty() || !(radius >= 0)) return;
        sort();
        auto visit = [&](const Entry& e) {
            const float x = e.item.position.x - at.x, z = e.item.position.z - at.z, d = x * x + z * z;
            return d <= radius * radius && fn(e, d);
        };
        const int x0 = cell_of(at.x - radius), x1 = cell_of(at.x + radius);
        const int z0 = cell_of(at.z - radius), z1 = cell_of(at.z + radius);
        if (int64_t(x1 - x0 + 1) * (z1 - z0 + 1) >= int64_t(items_.size())) {
            for (const Entry& e : items_)
                if (visit(e)) return;
            return;
        }
        for (int z = z0; z <= z1; ++z) {
            for (int x = x0; x <= x1; ++x) {
                const size_t b = bucket(x, z);
                for (uint32_t i = starts_[b]; i < starts_[b + 1]; ++i)
                    if (items_[i].x == x && items_[i].z == z && visit(items_[i])) return;
            }
        }
    }

    float cell_;
    bool sorted_ = true;
    std::vector<Entry> items_, sorted_items_;
    std::vector<uint32_t> starts_{0}, next_, order_;
};

} // namespace mist
