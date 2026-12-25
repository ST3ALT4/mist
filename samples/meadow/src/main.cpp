// Walk around a meadow and collect the coins. Space (or the button on a phone) jumps.
#include <mist/mist.h>

#include <algorithm>
#include <cmath>
#include <random>
#include <string>

using namespace mist;

namespace {
constexpr float kHalfSize = 12.0f;
constexpr int kCoins = 12;
}

struct Coin {
    vec3 home;
};

class Meadow : public Scene {
    Entity hero_;
    std::mt19937 rng_{7};
    float velocity_y_ = 0;
    float time_ = 0;
    Texture coin_;
    int collected_ = 0;

    vec3 random_spot() {
        std::uniform_real_distribution<float> d(-kHalfSize + 1, kHalfSize - 1);
        const float x = d(rng_);
        return {x, 0, d(rng_)};
    }

    // Puts the hero back in the middle and scatters the coins anew.
    void start() {
        world.get<Transform>(hero_).position = vec3(0);
        world.remove<Previous>(hero_); // it did not walk there
        velocity_y_ = 0;
        collected_ = 0;
        for (int i = 0; i < kCoins; ++i) {
            const vec3 p = random_spot();
            world.create(Transform{.position = p}, Sprite{.texture = coin_, .size = {0.6f, 0.6f}}, Coin{p});
        }
    }

public:
    void init(Engine& engine) override {
        const Texture tree = load_texture("tree.png");
        coin_ = load_texture("coin.png");
        camera.distance = 15.0f;

        const float size = kHalfSize * 2 + 2;
        world.create(Transform{}, Sprite{.texture = load_texture("grass.png"),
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
        hero_ = world.create(Transform{}, Sprite{.texture = load_texture("hero.png"), .size = {1, 1.5f}});
        start();
    }

    void update(Engine& engine) override {
        time_ += dt;

        vec3& position = world.get<Transform>(hero_).position;
        const vec2 move = engine.input.stick("move");
        position += vec3(move.x, 0, -move.y) * 5.0f * dt;
        position.x = std::clamp(position.x, -kHalfSize, kHalfSize);
        position.z = std::clamp(position.z, -kHalfSize, kHalfSize);
        if (move.x != 0) world.get<Sprite>(hero_).uv = move.x < 0 ? vec4(1, 0, 0, 1) : vec4(0, 0, 1, 1);

        if (position.y == 0 && engine.input.pressed("jump")) velocity_y_ = 6.0f;
        velocity_y_ -= 18.0f * dt;
        position.y += velocity_y_ * dt;
        if (position.y <= 0) position.y = velocity_y_ = 0;

        world.each<const Coin, Transform>([&](Entity e, const Coin& coin, Transform& t) {
            const float phase = time_ * 3 + coin.home.x;
            t.position.y = 0.35f + 0.1f * std::sin(phase);
            t.scale.x = std::max(std::abs(std::cos(phase)), 0.15f); // spinning
            if (glm::distance(coin.home, position) < 0.8f) {
                world.destroy(e);
                ++collected_;
            }
        });
        if (engine.input.pressed(Key::Escape)) engine.quit();
    }

    void draw(Engine& engine, float alpha) override {
        const vec3 hero = interpolated(world, hero_, alpha).position;
        camera.target = {hero.x, 0.8f, hero.z};

        Ui& ui = engine.ui;
        ui.image(coin_, {Anchor::TopLeft, {24, 20}}, {44, 44});
        ui.text(std::to_string(collected_) + " / " + std::to_string(kCoins), {Anchor::TopLeft, {78, 22}},
                {.size = 34, .outline = 2.5f});
        if (const float fade = std::clamp(4 - time_, 0.0f, 1.0f); fade > 0) {
            ui.text("Meadow", {Anchor::Top, {0, 90}},
                    {.size = 96, .color = {1, 0.95f, 0.75f, fade}, .outline = 4, .outline_color = {0, 0, 0, fade}});
            ui.text("Collect all the coins", {Anchor::Top, {0, 210}},
                    {.size = 32, .color = {1, 1, 1, fade}, .outline = 2.5f, .outline_color = {0, 0, 0, fade}});
        }
        if (collected_ == kCoins) {
            ui.panel(Anchor::Center, {520, 260});
            ui.text("You found them all!", {Anchor::Center, {0, -55}}, {.size = 42});
            if (ui.button("Play again", {Anchor::Center, {0, 55}}, {260, 80})) start();
        }
    }
};

class MeadowGame : public Game {
public:
    void configure(Config& config) override { config.title = "Meadow"; }
    void init(Engine& engine) override {
        engine.input.stick("move", {Keys::Wasd, Keys::Arrows, Pad::LeftStick, OnScreen::Stick});
        engine.input.action("jump", {Key::Space, Pad::South, OnScreen::Button});
        engine.controls.button_label = "Jump";
        engine.load_font("DejaVuSans.ttf");
        engine.go_to<Meadow>();
    }
};

MIST_GAME(MeadowGame)
