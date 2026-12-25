// A menu and two levels: collect all the gems and keep away from the slimes. Shows how the
// parts of a game fit together: scenes, what they share, objects, input and menus.
#include "menu.h"

using namespace mist;

class Slimes : public Game {
    Session session_;

public:
    void configure(Config& config) override { config.title = "Slimes"; }

    // Loads what all scenes need, says what the player can do, and shows the first scene.
    void init(Engine& engine) override {
        engine.input.stick("move", {Keys::Wasd, Keys::Arrows, Pad::LeftStick, OnScreen::LeftStick}, {.group = "walking"});
        engine.input.action("jump", {Key::Space, Pad::South, OnScreen::Button}, {.group = "walking"});
        engine.input.action("pause", {Key::Escape, Pad::Start});
        engine.controls.button_label = "Jump";
        engine.ui.theme.font = engine.load_font("DejaVuSans.ttf");
        engine.ui.theme.accent = {0.25f, 0.7f, 0.2f, 1};

        session_.hero = engine.load_texture("hero.png");
        session_.slime = engine.load_texture("slime.png");
        session_.items = engine.load_texture("items.png");
        session_.gem = {session_.items, grid_frames(6, 2, 0, 6), 10};
        session_.pick = engine.load_sound("gem.wav");
        session_.hurt = engine.load_sound("hurt.wav");
        session_.jump = engine.load_sound("jump.wav");
        engine.go_to<Menu>(session_);
    }
};

MIST_GAME(Slimes)
