#include "internal.h"
#include "test.h"

#include <cmath>
#include <stdexcept>
#include <string>

using namespace mist;

namespace {

struct Rig {
    Input input;
    Internal::InputState& state = Internal::of(input);
    void key(Key k, bool down) { state.keys[size_t(k)].set(down); }
};

template <class F>
std::string error_of(F&& f) {
    try {
        f();
    } catch (const std::logic_error& e) {
        return e.what();
    }
    return "";
}

bool near(vec2 a, vec2 b) { return glm::distance(a, b) < 0.001f; }

} // namespace

TEST(actions_hear_all_their_inputs) {
    Rig r;
    r.input.action("jump", {Key::Space, Key::J, Pad::South});
    r.key(Key::J, true);
    CHECK(r.input.pressed("jump") && r.input.down("jump") && !r.input.released("jump"));
    r.state.end_update();
    CHECK(!r.input.pressed("jump") && r.input.down("jump"));
    r.key(Key::J, false);
    CHECK(r.input.released("jump") && !r.input.down("jump"));
    r.state.end_update();
    r.key(Key::Space, true); // all between two updates
    r.key(Key::Space, false);
    CHECK(r.input.pressed("jump") && r.input.released("jump") && !r.input.down("jump"));
    r.state.end_update();
    r.state.set_pad_button(3, Pad::South, true);
    CHECK(r.input.pressed("jump"));
    r.state.drop_all(); // the window lost the keyboard: nobody let go
    CHECK(!r.input.down("jump") && !r.input.released("jump"));
}

TEST(sticks_add_up_to_no_more_than_one) {
    Rig r;
    r.input.stick("move", {Keys::Wasd, Keys::Arrows, Keys{Key::I, Key::K, Key::J, Key::L}, Pad::LeftStick, Pad::Dpad});
    CHECK(r.input.stick("move") == vec2(0));
    r.key(Key::W, true);
    r.key(Key::Up, true);
    CHECK(near(r.input.stick("move"), {0, 1}));
    r.key(Key::L, true);
    CHECK(near(vec2(glm::length(r.input.stick("move"))), vec2(1)));
    r.state.drop_all();
    r.state.set_pad_button(1, Pad::Left, true);
    CHECK(near(r.input.stick("move"), {-1, 0}));
    r.key(Key::D, true);
    CHECK(near(r.input.stick("move"), {0, 0}));
}

TEST(gamepad_sticks_have_a_dead_zone) {
    Rig r;
    r.input.stick("move", {Pad::LeftStick});
    r.input.stick("look", {Pad::RightStick});
    CHECK(!r.state.set_pad_stick(1, Pad::LeftStick, {0.15f, -0.1f}));
    CHECK(r.input.stick("move") == vec2(0));
    CHECK(r.state.set_pad_stick(1, Pad::LeftStick, {0.21f, 0}));
    CHECK(r.input.stick("move").x > 0 && r.input.stick("move").x < 0.02f); // begins gently
    r.state.set_pad_stick(1, Pad::LeftStick, {1, 1}); // the corner of a square one
    CHECK(near(r.input.stick("move"), vec2(std::sqrt(0.5f))));
    CHECK(r.input.stick("look") == vec2(0));
    r.state.set_pad_stick(1, Pad::LeftStick, {NAN, 0});
    CHECK(r.input.stick("move") == vec2(0));
    r.state.set_pad_stick(2, Pad::LeftStick, {0, -1}); // of several, the one that is used
    r.state.set_pad_stick(1, Pad::LeftStick, {0.3f, 0});
    CHECK(near(r.input.stick("move"), {0, -1}));
    r.state.remove_gamepad(2);
    CHECK(r.input.stick("move").x > 0);
}

TEST(two_gamepads_hold_one_button) {
    Rig r;
    r.input.action("jump", {Pad::South});
    r.state.set_pad_button(1, Pad::South, true);
    r.state.set_pad_button(2, Pad::South, true);
    r.state.end_update();
    r.state.set_pad_button(1, Pad::South, false);
    CHECK(r.input.down("jump") && !r.input.released("jump"));
    r.state.remove_gamepad(2);
    CHECK(!r.input.down("jump"));
}

TEST(groups_turn_off) {
    Rig r;
    r.input.action("jump", {Key::Space, OnScreen::Button}, {.group = "walking"});
    r.input.stick("move", {Keys::Wasd, OnScreen::LeftStick}, {.group = "walking"});
    r.input.action("menu", {Key::Escape});
    CHECK(r.state.uses(OnScreen::Button) && r.state.uses(OnScreen::LeftStick));
    r.input.enable("walking", false);
    for (const Key k : {Key::Space, Key::W, Key::Escape}) r.key(k, true);
    CHECK(!r.input.pressed("jump") && r.input.stick("move") == vec2(0) && r.input.pressed("menu"));
    CHECK(!r.state.uses(OnScreen::Button) && !r.state.uses(OnScreen::LeftStick));
    r.state.end_update();
    r.input.enable("walking", true);
    CHECK(!r.input.pressed("jump") && r.input.down("jump")); // was pressed for something else
}

TEST(names_can_be_given_other_inputs) {
    Rig r;
    r.input.action("jump", {Key::Space});
    r.input.action("jump", {Key::Enter});
    r.key(Key::Space, true);
    CHECK(!r.input.pressed("jump"));
    r.key(Key::Enter, true);
    CHECK(r.input.pressed("jump"));
}

TEST(wrong_names_and_inputs_are_errors) {
    Rig r;
    CHECK(error_of([&] { r.input.pressed("jump"); }).find("none") != std::string::npos);
    r.input.action("jump", {Key::Space});
    r.input.action("shoot", {Key::X});
    const std::string error = error_of([&] { r.input.pressed("jmup"); });
    CHECK(error.find("'jmup'") != std::string::npos && error.find("jump, shoot") != std::string::npos);
    CHECK(!error_of([&] { r.input.stick("jump"); }).empty());
    CHECK(!error_of([&] { r.input.enable("walking", false); }).empty());
    CHECK(!error_of([&] { r.input.action("a", {Pad::LeftStick}); }).empty());
    CHECK(!error_of([&] { r.input.action("a", {OnScreen::LeftStick}); }).empty());
    CHECK(!error_of([&] { r.input.stick("a", {Pad::South}); }).empty());
    CHECK(!error_of([&] { r.input.stick("a", {OnScreen::Button}); }).empty());
    CHECK(!error_of([&] { r.input.action("a", {OnScreen::RightStick}); }).empty());
    r.input.stick("left", {OnScreen::LeftStick});
    r.input.stick("right", {OnScreen::RightStick});
    r.state.on_screen_sticks = {vec2(1, 0), vec2(0, 1)};
    CHECK(near(r.input.stick("left"), {1, 0}) && near(r.input.stick("right"), {0, 1}));
}
