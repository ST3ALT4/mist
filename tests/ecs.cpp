#include <mist/components.h>

#include "test.h"

#include <map>
#include <random>

using namespace mist;

namespace {
struct A { int v = 0; };
struct B { int v = 0; };
} // namespace

TEST(reused_index_is_a_different_entity) {
    World w;
    const Entity old = w.create(A{1});
    w.destroy(old);
    const Entity fresh = w.create(A{2});
    CHECK(old.index == fresh.index);
    CHECK(!w.alive(old));
    CHECK(w.try_get<A>(old) == nullptr);
    w.destroy(old); // must not touch the new owner
    w.remove<A>(old);
    CHECK(w.get<A>(fresh).v == 2);
    CHECK(!w.alive(Entity{}));
}

TEST(misuse_throws) {
    World w;
    const Entity e = w.create();
    bool threw = false;
    try { w.get<A>(e); } catch (const std::logic_error&) { threw = true; }
    CHECK(threw);
    w.destroy(e);
    threw = false;
    try { w.add(e, A{}); } catch (const std::logic_error&) { threw = true; }
    CHECK(threw);
}

TEST(each_needs_all_components) {
    World w;
    w.create(A{1});
    w.create(B{2});
    const Entity both = w.create(A{3}, B{4});
    int calls = 0;
    w.each<A, const B>([&](Entity e, A& a, const B& b) {
        ++calls;
        CHECK(e == both);
        CHECK(a.v == 3 && b.v == 4);
    });
    CHECK(calls == 1);
    w.each<Transform>([](Transform&) { CHECK(false); });
}

TEST(destroy_inside_each) {
    World w;
    std::vector<Entity> all;
    for (int i = 0; i < 10; ++i) all.push_back(w.create(A{i}));
    int visited = 0;
    w.each<A>([&](Entity e, A& a) {
        ++visited;
        if (a.v % 2 == 0) {
            w.destroy(e);
            w.destroy(all[size_t(a.v) + 1]); // not reached yet: must be skipped
        }
    });
    CHECK(visited == 5);
    CHECK(w.count() == 0);
    w.each<A>([](A&) { CHECK(false); });
}

TEST(create_inside_each) {
    World w;
    for (int i = 0; i < 3; ++i) w.create(A{i});
    int visited = 0;
    w.each<A>([&](A& a) {
        const int v = a.v;
        for (int i = 0; i < 1000; ++i) w.create(A{100});
        CHECK(a.v == v); // the reference survives the pool growing
        ++visited;
    });
    CHECK(visited == 3);
    CHECK(w.count() == 3003);
}

TEST(replace_inside_each) {
    World w;
    const Entity e = w.create(A{1});
    int visited = 0;
    w.each<A>([&](A&) {
        ++visited;
        w.remove<A>(e);
        CHECK(!w.has<A>(e));
        w.add(e, A{2});
    });
    CHECK(visited == 1);
    CHECK(w.get<A>(e).v == 2);
}

TEST(exception_leaves_each_clean) {
    World w;
    const Entity e = w.create(A{1});
    w.create(A{2});
    try {
        w.each<A>([&](A&) {
            w.destroy(e);
            throw std::runtime_error("stop");
        });
    } catch (const std::runtime_error&) {
    }
    int visited = 0;
    w.each<A>([&](A& a) { ++visited; CHECK(a.v == 2); });
    CHECK(visited == 1);
}

// Random changes, half of them inside loops, compared with a std::map.
TEST(matches_a_simple_model) {
    World w;
    std::mt19937 rng(1);
    std::map<uint32_t, std::pair<Entity, int>> model; // index -> entity, A
    std::vector<Entity> ever;
    auto change = [&] {
        const int v = int(rng() % 1000);
        if (ever.empty() || (rng() % 2 && w.count() < 200)) {
            const Entity e = w.create(A{v});
            model[e.index] = {e, v};
            ever.push_back(e);
        } else {
            const Entity e = ever[rng() % ever.size()];
            if (w.alive(e)) model.erase(e.index);
            w.destroy(e);
        }
    };
    for (int round = 0; round < 300; ++round) {
        for (int i = 0; i < 5; ++i) change();
        w.each<A>([&](A&) { if (rng() % 8 == 0) change(); });
        size_t seen = 0;
        bool same = true;
        w.each<A>([&](Entity e, A& a) {
            ++seen;
            const auto it = model.find(e.index);
            same = same && it != model.end() && it->second.first == e && it->second.second == a.v;
        });
        CHECK(same);
        CHECK(seen == model.size());
        CHECK(w.count() == model.size());
    }
}

TEST(interpolation) {
    World w;
    const Entity e = w.create(Transform{.position = {4, 0, 0}});
    CHECK(interpolated(w, e, 0.5f).position.x == 4); // new: nowhere to come from
    w.add(e, Previous{{.position = {2, 0, 0}}});
    CHECK(interpolated(w, e, 0.5f).position.x == 3);
}
