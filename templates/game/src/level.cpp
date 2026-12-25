#include "level.h"

using namespace mist;

void Level::init(Engine&) {
    world.create(Transform{}, Sprite{.size = {10, 10},
                                     .color = {0.15f, 0.40f, 0.12f, 1},
                                     .pivot = {0.5f, 0.5f},
                                     .facing = Facing::Ground});
    hero_ = world.create(Transform{}, Sprite{.texture = load_texture("hero.png"), .size = {1, 1.5f}});
}

void Level::update(Engine& engine) {
    world.get<Transform>(hero_).position += camera.on_ground(engine.input.stick("move")) * 4.0f * dt;
    if (engine.input.pressed("quit")) engine.quit();
}

void Level::draw(Engine& engine, float) {
    engine.ui.text("@NAME@", {Anchor::Top, {0, 24}}, {.size = 40, .outline = 2.5f});
}
