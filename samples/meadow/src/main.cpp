// Walk around a meadow and collect the coins. Space (or a tap on the right half) jumps.
#include <mist/mist.h>

#include <algorithm>
#include <cmath>
#include <random>

using namespace mist;

namespace {
constexpr float kHalfSize = 12.0f;
}

struct Coin {
    vec3 home;
};

class Meadow : public Game {
    Entity hero_;
    std::mt19937 rng_{7};
    float velocity_y_ = 0;
    float time_ = 0;

    vec3 random_spot() {
        std::uniform_real_distribution<float> d(-kHalfSize + 1, kHalfSize - 1);
        const float x = d(rng_);
        return {x, 0, d(rng_)};
    }

public:
    void configure(Config& config) override { config.title = "Meadow"; }

    void init(Engine& engine) override {
        World& world = engine.world;
        const Texture tree = engine.load_texture("tree.png");
        const Texture coin = engine.load_texture("coin.png");
        engine.camera.distance = 15.0f;

        const float size = kHalfSize * 2 + 2;
        world.create(Transform{}, Sprite{.texture = engine.load_texture("grass.png"),
                                         .size = {size, size},
                                         .uv = {0, 0, size / 2, size / 2},
                                         .pivot = {0.5f, 0.5f},
                                         .facing = Facing::Ground});

        std::uniform_real_distribution<float> scale(0.8f, 1.3f);
        for (int planted = 0; planted < 22;) {
            const vec3 p = random_spot();
            if (glm::length(p) <= 4.0f) continue;
            const float s = scale(rng_);
            world.create(Transform{.position = p, .scale = vec3(s)}, Sprite{.texture = tree, .size = {2, 3}});
            ++planted;
        }
        for (int i = 0; i < 12; ++i) {
            const vec3 p = random_spot();
            world.create(Transform{.position = p}, Sprite{.texture = coin, .size = {0.6f, 0.6f}}, Coin{p});
        }
        hero_ = world.create(Transform{}, Sprite{.texture = engine.load_texture("hero.png"), .size = {1, 1.5f}});
    }

    void update(Engine& engine) override {
        World& world = engine.world;
        time_ += dt;

        vec3& position = world.get<Transform>(hero_).position;
        const vec2 move = engine.input.move;
        position += vec3(move.x, 0, -move.y) * 5.0f * dt;
        position.x = std::clamp(position.x, -kHalfSize, kHalfSize);
        position.z = std::clamp(position.z, -kHalfSize, kHalfSize);
        if (move.x != 0) world.get<Sprite>(hero_).uv = move.x < 0 ? vec4(1, 0, 0, 1) : vec4(0, 0, 1, 1);

        if (position.y == 0 && engine.input.action) velocity_y_ = 6.0f;
        velocity_y_ -= 18.0f * dt;
        position.y += velocity_y_ * dt;
        if (position.y <= 0) position.y = velocity_y_ = 0;

        world.each<const Coin, Transform>([&](Entity e, const Coin& coin, Transform& t) {
            const float phase = time_ * 3 + coin.home.x;
            t.position.y = 0.35f + 0.1f * std::sin(phase);
            t.scale.x = std::max(std::abs(std::cos(phase)), 0.15f); // spinning
            if (glm::distance(coin.home, position) < 0.8f) world.destroy(e);
        });
        if (engine.input.pressed(SDL_SCANCODE_ESCAPE)) engine.quit();
    }

    void draw(Engine& engine, float alpha) override {
        const vec3 hero = interpolated(engine.world, hero_, alpha).position;
        engine.camera.target = {hero.x, 0.8f, hero.z};
    }
};

MIST_GAME(Meadow)
