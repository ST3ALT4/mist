#include <mist/mist.h>

using namespace mist;

class Level : public Scene {
    Entity hero_;

public:
    void init(Engine&) override {
        world.create(Transform{}, Sprite{.size = {10, 10},
                                         .color = {0.15f, 0.40f, 0.12f, 1},
                                         .pivot = {0.5f, 0.5f},
                                         .facing = Facing::Ground});
        hero_ = world.create(Transform{}, Sprite{.texture = load_texture("hero.png"), .size = {1, 1.5f}});
    }

    void update(Engine& engine) override {
        world.get<Transform>(hero_).position += camera.on_ground(engine.input.stick("move")) * 4.0f * dt;
        if (engine.input.pressed(Key::Escape)) engine.quit();
    }

    void draw(Engine& engine, float) override {
        engine.ui.text("@NAME@", {Anchor::Top, {0, 24}}, {.size = 40, .outline = 2.5f});
    }
};

class MyGame : public Game {
public:
    void configure(Config& config) override { config.title = "@NAME@"; }

    void init(Engine& engine) override {
        engine.input.stick("move", {Keys::Wasd, Keys::Arrows, Pad::LeftStick, OnScreen::Stick});
        engine.load_font("DejaVuSans.ttf");
        engine.go_to<Level>();
    }
};

MIST_GAME(MyGame)
