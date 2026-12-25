#include <eng/eng.h>

using namespace eng;

class MyGame : public Game {
    Texture hero_;
    vec3 position_{0}, previous_{0};

public:
    void configure(Config& config) override { config.title = "@NAME@"; }

    void init(Engine& engine) override { hero_ = engine.load_texture("hero.png"); }

    void update(Engine& engine) override {
        previous_ = position_;
        const vec2 move = engine.input.move;
        position_ += vec3(move.x, 0, -move.y) * 4.0f * dt;
        if (engine.input.pressed(SDL_SCANCODE_ESCAPE)) engine.quit();
    }

    void draw(Engine& engine, float alpha) override {
        engine.draw({.size = {10, 10}, .color = {0.15f, 0.40f, 0.12f, 1}, .pivot = {0.5f, 0.5f}, .facing = Facing::Ground});
        engine.draw({.position = glm::mix(previous_, position_, alpha), .size = {1, 1.5f}, .texture = hero_});
    }
};

ENG_GAME(MyGame)
