#include "menu.h"

#include "level.h"

#include <string>

using namespace mist;

void Menu::init(Engine&) {
    world.create(Transform{}, Mesh{load_model("diorama.glb")});
    camera.target = {0, 1, 0};
    camera.distance = 22;
}

void Menu::update(Engine&) { time_ += dt; }

void Menu::draw(Engine& engine, float alpha) {
    engine.input.enable("walking", false); // no touch controls here; the level turns them on
    camera.yaw = (time_ + alpha * dt) * 0.1f;

    Ui& ui = engine.ui;
    ui.column(Anchor::Center, {.gap = 16}, [&] {
        ui.text("Slimes", {.size = 110, .color = {0.6f, 1, 0.4f, 1}, .outline = 5});
        if (session_.gems) ui.text("Last time: " + std::to_string(session_.gems) + " gems", {.outline = 2.5f});
        ui.space(10);
        if (ui.button("Play")) {
            session_.gems = 0;
            engine.go_to<Level>(session_, 1);
        }
        if (ui.button("Quit")) engine.quit();
    });
}
