#include "level.h"

using namespace mist;

// The game as a whole. Add a class like Level for each part of it, such as a menu, and change
// between them with engine.go_to<Menu>().
class MyGame : public Game {
public:
    void configure(Config& config) override { config.title = "@NAME@"; }

    void init(Engine& engine) override {
        engine.input.stick("move", {Keys::Wasd, Keys::Arrows, Pad::LeftStick, OnScreen::LeftStick});
        engine.input.action("quit", {Key::Escape});
        engine.load_font("DejaVuSans.ttf");
        engine.go_to<Level>();
    }
};

MIST_GAME(MyGame)
