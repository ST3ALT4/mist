// Times a collision step: 100 characters running about among 2000 static boxes.
// Not part of ctest. Build it in Release for numbers that mean something:
//   cmake -S tests -B build/bench -G Ninja -DCMAKE_BUILD_TYPE=Release
//   cmake --build build/bench --target collision_bench
#include <mist/collision.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

using namespace mist;

int main() {
    using Clock = std::chrono::steady_clock;
    auto microseconds = [](Clock::duration d) { return std::chrono::duration<double, std::micro>(d).count(); };

    for (const int boxes : {0, 2000, 8000}) {
        std::mt19937 rng(1);
        auto random = [&](float low, float high) { return low + (high - low) * float(rng() % 10000) / 10000.0f; };
        const float half = 40; // so 2000 boxes are one to every 3 square metres: a dense level
        World world;
        Collision collision(world);
        world.create(Transform{.position = {0, -1, 0}}, Collider{.size = {half * 2, 2, half * 2}});
        for (int i = 0; i < boxes; ++i) {
            Transform t{.position = {random(-half, half), random(0, 2), random(-half, half)}};
            t.rotation = glm::angleAxis(random(0, 6.28f), vec3(0, 1, 0)) *
                         glm::angleAxis(i % 4 ? 0.0f : random(-0.7f, 0.7f), vec3(0, 0, 1));
            world.create(t, Collider{.size = {random(0.2f, 3), random(0.1f, 1), random(0.2f, 3)}});
        }
        for (int i = 0; i < 100; ++i)
            world.create(Transform{.position = {random(-half, half), 4, random(-half, half)}},
                         Collider::capsule(0.6f, 1.6f), Character{});

        std::vector<double> times;
        for (int step = 0; step < 2000; ++step) {
            world.each<Character>([&](Character& c) {
                if (rng() % 60 == 0) {
                    const float angle = random(0, 6.28f);
                    c.velocity.x = 5 * std::cos(angle);
                    c.velocity.z = 5 * std::sin(angle);
                }
                if (c.grounded && rng() % 120 == 0) c.velocity.y = 7;
            });
            const auto start = Clock::now();
            collision.step(1.0f / 60.0f);
            times.push_back(microseconds(Clock::now() - start));
        }
        auto start = Clock::now();
        for (int i = 0; i < 200; ++i) collision.refresh();
        const double refresh = microseconds(Clock::now() - start) / 200;
        int hits = 0;
        start = Clock::now();
        for (int i = 0; i < 10000; ++i) {
            const float angle = random(0, 6.28f);
            hits += collision.raycast({random(-half, half), 1, random(-half, half)},
                                      {std::cos(angle), 0, std::sin(angle)}, 10).has_value();
        }
        const double ray = microseconds(Clock::now() - start) / 10000;

        std::sort(times.begin(), times.end());
        std::printf("%5d boxes, 100 characters: step median %.0f us, 99%% under %.0f us (of which refresh %.0f us); "
                    "10 m raycast %.2f us (%d%% hit)\n",
                    boxes, times[times.size() / 2], times[times.size() * 99 / 100], refresh, ray, hits / 100);
    }
}
