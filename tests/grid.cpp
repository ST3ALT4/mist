#include "test.h"

#include <mist/grid.h>

#include <random>
#include <set>

using mist::Grid;
using glm::vec3;

TEST(grid_finds_what_a_plain_search_finds) {
    std::mt19937 rng(3);
    for (float cell : {0.3f, 1.0f, 7.0f}) {
        std::uniform_real_distribution<float> place(-20, 20), radius(0, 6);
        Grid<int> grid(cell);
        for (int round = 0; round < 3; ++round) { // cleared and filled again
            grid.clear();
            std::vector<vec3> points;
            for (int i = 0; i < 700; ++i) {
                points.push_back({place(rng), place(rng), place(rng)});
                grid.add(points.back(), i);
            }
            for (int k = 0; k < 200; ++k) {
                const vec3 at(place(rng), 50, place(rng)); // heights do not count
                const float r = radius(rng);
                std::multiset<int> expected, found;
                int nearest = -1;
                float least = r;
                for (int i = 0; i < 700; ++i) {
                    const float d = glm::length(glm::vec2(points[i].x - at.x, points[i].z - at.z));
                    if (d <= r) expected.insert(i);
                    if (d <= least) least = d, nearest = i;
                }
                grid.each(at, r, [&](int i, vec3 p) {
                    CHECK(p == points[i]);
                    found.insert(i);
                });
                CHECK(found == expected);
                const auto* n = grid.nearest(at, r);
                CHECK((n ? n->value : -1) == nearest);
            }
        }
    }
}

TEST(grid_searches_can_be_picky_and_stop) {
    Grid<int> grid;
    CHECK(!grid.nearest({}, 100) && grid.size() == 0);
    for (int i = 0; i < 10; ++i) grid.add({float(i), 0, 0}, i);
    CHECK(grid.nearest({}, 100, [](int i, vec3) { return i > 3; })->value == 4);
    CHECK(!grid.nearest({-5, 0, 0}, 4.9f));
    int calls = 0;
    grid.each({}, 100, [&](int, vec3) { return ++calls == 3; });
    CHECK(calls == 3);
    grid.each({}, -1, [&](int, vec3) { ++calls; });
    CHECK(calls == 3);
    grid.add({0, 0, 0.5f}, 10); // after a search
    CHECK(grid.nearest({0, 0, 1}, 1)->value == 10);
    grid.add({1e30f, 0, -1e30f}, 11);
    grid.each({1e30f, 0, -1e30f}, 1, [&](int i, vec3) { CHECK(i == 11); });
    bool refused = false;
    try {
        Grid<int> bad(0);
    } catch (const std::logic_error&) {
        refused = true;
    }
    CHECK(refused);
}
