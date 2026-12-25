// Entity-component system. An entity is an id; components are plain structs
// attached to it. Each component type lives in its own pool (a sparse set), so
// looping over a type touches only the entities that have it.
#pragma once

#include <algorithm>
#include <cstdint>
#include <deque>
#include <memory>
#include <stdexcept>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include <glm/vec3.hpp>

namespace mist {

// The generation tells a live entity from a dead one whose index was reused.
struct Entity {
    uint32_t index = UINT32_MAX;
    uint32_t generation = 0;
    bool operator==(const Entity&) const = default;
};

// Everything may be changed at any time, including inside each(): new
// components are not visited by loops already running, removed ones are skipped,
// and references stay valid until the outermost each() returns. Outside each(),
// removing a T invalidates references to other T components.
class World {
public:
    World() = default;
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    template <class... Ts>
    Entity create(Ts... components) {
        Entity e;
        if (free_.empty()) {
            e = {uint32_t(generations_.size()), 0};
            generations_.push_back(0);
        } else {
            e = {free_.back(), generations_[free_.back()]};
            free_.pop_back();
        }
        (add(e, std::move(components)), ...);
        return e;
    }

    // Does nothing if the entity is already gone.
    void destroy(Entity e) {
        if (!alive(e)) return;
        for (auto& pool : pools_)
            if (pool) pool->erase(e.index, loops_ > 0);
        ++generations_[e.index];
        free_.push_back(e.index);
    }

    bool alive(Entity e) const { return e.index < generations_.size() && generations_[e.index] == e.generation; }
    size_t count() const { return generations_.size() - free_.size(); }

    // Replaces the component if the entity already has one.
    template <class T>
    T& add(Entity e, T component = {}) {
        if (!alive(e)) throw std::logic_error("component added to a destroyed entity");
        return pool<T>().set(e, std::move(component));
    }

    template <class T>
    void remove(Entity e) {
        if (alive(e))
            if (Pool<T>* p = find<T>()) p->erase(e.index, loops_ > 0);
    }

    // Null if the entity is gone or has no T.
    template <class T>
    T* try_get(Entity e) {
        Pool<T>* p = alive(e) ? find<T>() : nullptr;
        return p && p->has(e.index) ? &p->at(e.index) : nullptr;
    }

    template <class T>
    T& get(Entity e) {
        if (T* c = try_get<T>(e)) return *c;
        throw std::logic_error("entity does not have the requested component");
    }

    template <class T>
    bool has(Entity e) {
        return try_get<T>(e) != nullptr;
    }

    // Calls fn(Entity, Ts&...) or fn(Ts&...) for every entity that has all of Ts.
    template <class... Ts, class Fn>
    void each(Fn&& fn) {
        static_assert(sizeof...(Ts) > 0, "each() needs at least one component type");
        const std::tuple<Pool<std::remove_const_t<Ts>>*...> pools{find<std::remove_const_t<Ts>>()...};
        if (((std::get<Pool<std::remove_const_t<Ts>>*>(pools) == nullptr) || ...)) return;

        // Walk the smallest pool and look the rest up.
        const PoolBase* driver = nullptr;
        for (const PoolBase* p : {static_cast<const PoolBase*>(std::get<Pool<std::remove_const_t<Ts>>*>(pools))...})
            if (!driver || p->owners.size() < driver->owners.size()) driver = p;

        const Loop loop(*this);
        for (size_t i = 0, n = driver->owners.size(); i < n; ++i) {
            const Entity e = driver->owners[i];
            if (e == Entity{} || !(std::get<Pool<std::remove_const_t<Ts>>*>(pools)->has(e.index) && ...)) continue;
            if constexpr (std::is_invocable_v<Fn&, Entity, Ts&...>)
                fn(e, static_cast<Ts&>(std::get<Pool<std::remove_const_t<Ts>>*>(pools)->at(e.index))...);
            else
                fn(static_cast<Ts&>(std::get<Pool<std::remove_const_t<Ts>>*>(pools)->at(e.index))...);
        }
    }

    // Moves an entity somewhere new at once. If only its Transform were changed, it would be
    // seen sliding there. What is attached to it comes along.
    void teleport(Entity e, glm::vec3 position);
    // Where the entity is drawn, for Scene::draw, for example to point the camera at it.
    glm::vec3 drawn_at(Entity e, float alpha);

private:
    static constexpr uint32_t kNone = UINT32_MAX;

    struct PoolBase {
        std::vector<uint32_t> slots; // entity index -> slot, or kNone
        std::vector<Entity> owners;  // slot -> entity; Entity{} marks a hole left during a loop
        bool holes = false;

        virtual ~PoolBase() = default;
        virtual void swap_remove(uint32_t slot) = 0;

        bool has(uint32_t index) const { return index < slots.size() && slots[index] != kNone; }

        void erase(uint32_t index, bool in_loop) {
            if (!has(index)) return;
            const uint32_t slot = std::exchange(slots[index], kNone);
            if (in_loop) {
                owners[slot] = {};
                holes = true;
            } else {
                swap_remove(slot);
            }
        }

        void close_holes() {
            if (!std::exchange(holes, false)) return;
            // Backwards, so the last slot is never itself a hole still to be closed.
            for (uint32_t slot = uint32_t(owners.size()); slot-- > 0;)
                if (owners[slot] == Entity{}) swap_remove(slot);
        }
    };

    template <class T>
    struct Pool final : PoolBase {
        std::deque<T> items; // a deque because growing it does not move what is already there

        T& at(uint32_t index) { return items[slots[index]]; }

        T& set(Entity e, T&& value) {
            if (has(e.index)) return at(e.index) = std::move(value);
            if (e.index >= slots.size()) slots.resize(size_t(e.index) + 1, kNone);
            items.push_back(std::move(value));
            owners.push_back(e);
            slots[e.index] = uint32_t(items.size() - 1);
            return items.back();
        }

        void swap_remove(uint32_t slot) override {
            const uint32_t last = uint32_t(items.size() - 1);
            if (slot != last) {
                items[slot] = std::move(items[last]);
                owners[slot] = owners[last];
                slots[owners[slot].index] = slot;
            }
            items.pop_back();
            owners.pop_back();
        }
    };

    struct Loop {
        World& world;
        explicit Loop(World& w) : world(w) { ++world.loops_; }
        ~Loop() {
            if (--world.loops_ == 0)
                for (auto& pool : world.pools_)
                    if (pool) pool->close_holes();
        }
        Loop(const Loop&) = delete;
        Loop& operator=(const Loop&) = delete;
    };

    inline static size_t next_type_ = 0;
    template <class T>
    static size_t type_id() {
        static const size_t id = next_type_++;
        return id;
    }

    template <class T>
    Pool<T>* find() {
        const size_t id = type_id<T>();
        return id < pools_.size() ? static_cast<Pool<T>*>(pools_[id].get()) : nullptr;
    }

    template <class T>
    Pool<T>& pool() {
        const size_t id = type_id<T>();
        if (id >= pools_.size()) pools_.resize(id + 1);
        if (!pools_[id]) pools_[id] = std::make_unique<Pool<T>>();
        return static_cast<Pool<T>&>(*pools_[id]);
    }

    std::vector<uint32_t> generations_;
    std::vector<uint32_t> free_;
    std::vector<std::unique_ptr<PoolBase>> pools_;
    int loops_ = 0;
};

} // namespace mist
