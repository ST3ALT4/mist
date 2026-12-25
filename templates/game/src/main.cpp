#include <mist/mist.h>

using namespace mist;

class MyGame : public Game {
    Entity hero_;

public:
    void configure(Config& config) override { config.title = "@NAME@"; }

    void init(Engine& engine) override {
        engine.world.create(Transform{}, Sprite{.size = {10, 10},
                                                .color = {0.15f, 0.40f, 0.12f, 1},
                                                .pivot = {0.5f, 0.5f},
                                                .facing = Facing::Ground});
        engine.load_font("DejaVuSans.ttf");
        hero_ = engine.world.create(Transform{}, Sprite{.texture = engine.load_texture("hero.png"), .size = {1, 1.5f}});
    }

    void update(Engine& engine) override {
        const vec2 move = engine.input.move;
        engine.world.get<Transform>(hero_).position += vec3(move.x, 0, -move.y) * 4.0f * dt;
        if (engine.input.pressed(SDL_SCANCODE_ESCAPE)) engine.quit();
    }

    void draw(Engine& engine, float) override {
        engine.ui.text("@NAME@", {Anchor::Top, {0, 24}}, {.size = 40, .outline = 2.5f});
    }
};

MIST_GAME(MyGame)
