// Walk around a meadow and collect the coins. Space (or a tap on the right half) jumps.
#include <eng/eng.h>

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

using namespace eng;

namespace {
constexpr float kHalfSize = 12.0f;
}

class Meadow : public Game {
    struct Prop {
        vec3 position;
        float scale;
    };

    Texture hero_, tree_, coin_, grass_, shadow_;
    std::vector<Prop> trees_;
    std::vector<vec3> coins_;
    std::mt19937 rng_{7};

    vec3 position_{0}, previous_{0};
    float velocity_y_ = 0;
    bool facing_left_ = false;
    float time_ = 0;

    vec3 random_spot() {
        std::uniform_real_distribution<float> d(-kHalfSize + 1, kHalfSize - 1);
        const float x = d(rng_);
        return {x, 0, d(rng_)};
    }

    void draw_shadow(Engine& engine, vec3 at, float width) const {
        engine.draw({.position = {at.x, 0.02f, at.z},
                     .size = {width, width * 0.6f},
                     .texture = shadow_,
                     .pivot = {0.5f, 0.5f},
                     .facing = Facing::Ground,
                     .blend = true});
    }

    // A soft round blob, generated rather than loaded.
    static Texture make_shadow(Engine& engine) {
        constexpr int n = 32;
        std::vector<uint8_t> pixels(n * n * 4, 0);
        for (int y = 0; y < n; ++y) {
            for (int x = 0; x < n; ++x) {
                const vec2 p = (vec2(x, y) + 0.5f) / float(n) * 2.0f - 1.0f;
                pixels[size_t(y * n + x) * 4 + 3] = uint8_t(130 * glm::smoothstep(0.0f, 0.6f, 1.0f - glm::length(p)));
            }
        }
        return engine.create_texture(n, n, pixels.data(), Filter::Linear);
    }

public:
    void configure(Config& config) override { config.title = "Meadow"; }

    void init(Engine& engine) override {
        hero_ = engine.load_texture("hero.png");
        tree_ = engine.load_texture("tree.png");
        coin_ = engine.load_texture("coin.png");
        grass_ = engine.load_texture("grass.png");
        shadow_ = make_shadow(engine);
        engine.camera.distance = 15.0f;

        std::uniform_real_distribution<float> scale(0.8f, 1.3f);
        while (trees_.size() < 22) {
            const vec3 p = random_spot();
            if (glm::length(p) > 4.0f) trees_.push_back({p, scale(rng_)});
        }
        for (int i = 0; i < 12; ++i) coins_.push_back(random_spot());
    }

    void update(Engine& engine) override {
        time_ += dt;
        previous_ = position_;

        const vec2 move = engine.input.move;
        position_ += vec3(move.x, 0, -move.y) * 5.0f * dt;
        position_.x = std::clamp(position_.x, -kHalfSize, kHalfSize);
        position_.z = std::clamp(position_.z, -kHalfSize, kHalfSize);
        if (move.x != 0) facing_left_ = move.x < 0;

        if (position_.y == 0 && engine.input.action) velocity_y_ = 6.0f;
        velocity_y_ -= 18.0f * dt;
        position_.y += velocity_y_ * dt;
        if (position_.y <= 0) position_.y = velocity_y_ = 0;

        std::erase_if(coins_, [&](vec3 c) { return glm::distance(c, position_) < 0.8f; });
        if (engine.input.pressed(SDL_SCANCODE_ESCAPE)) engine.quit();
    }

    void draw(Engine& engine, float alpha) override {
        const vec3 hero = glm::mix(previous_, position_, alpha);
        engine.camera.target = {hero.x, 0.8f, hero.z};

        const float size = kHalfSize * 2 + 2;
        engine.draw({.size = {size, size}, .texture = grass_, .uv = {0, 0, size / 2, size / 2},
                     .pivot = {0.5f, 0.5f}, .facing = Facing::Ground});

        for (const Prop& t : trees_) {
            draw_shadow(engine, t.position, 1.8f * t.scale);
            engine.draw({.position = t.position, .size = vec2(2, 3) * t.scale, .texture = tree_});
        }
        for (const vec3& c : coins_) {
            const float t = time_ * 3 + c.x;
            draw_shadow(engine, c, 0.6f);
            engine.draw({.position = c + vec3(0, 0.35f + 0.1f * std::sin(t), 0),
                         .size = {0.6f * std::max(std::abs(std::cos(t)), 0.15f), 0.6f},
                         .texture = coin_});
        }
        draw_shadow(engine, hero, 1.0f);
        engine.draw({.position = hero, .size = {1, 1.5f}, .texture = hero_,
                     .uv = facing_left_ ? vec4(1, 0, 0, 1) : vec4(0, 0, 1, 1)});
    }
};

ENG_GAME(Meadow)
