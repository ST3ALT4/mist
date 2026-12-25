// Keys, gamepads, fingers and the mouse, and the names a game gives to what they do.
#pragma once

#include <mist/pointer.h>

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace mist {

// By their place on a US keyboard, so that WASD is under the same fingers on every one.
enum class Key : uint8_t {
    A, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9, Num0,
    Enter, Escape, Backspace, Tab, Space,
    Minus, Equals, LeftBracket, RightBracket, Backslash, Semicolon, Apostrophe, Grave, Comma, Period, Slash,
    F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
    Insert, Home, PageUp, Delete, End, PageDown,
    Right, Left, Down, Up,
    LeftCtrl, LeftShift, LeftAlt, RightCtrl, RightShift, RightAlt,
};

// Four keys that work as a stick.
struct Keys {
    Key up, down, left, right;
    static const Keys Wasd, Arrows;
};
inline constexpr Keys Keys::Wasd{Key::W, Key::S, Key::A, Key::D};
inline constexpr Keys Keys::Arrows{Key::Up, Key::Down, Key::Left, Key::Right};

// Of a gamepad. All that are connected act as one.
enum class Pad : uint8_t {
    South, East, West, North, // A, B, X and Y on an Xbox pad; cross, circle, square and triangle on a PlayStation one
    LeftShoulder, RightShoulder, LeftTrigger, RightTrigger,
    LeftStickPress, RightStickPress,
    Start, Back,
    Up, Down, Left, Right, // of the directional pad
    // For Input::stick only:
    LeftStick, RightStick, Dpad,
};

// What the engine shows on touch screens; see TouchControls.
enum class OnScreen : uint8_t { LeftStick, RightStick, Button };

using ButtonInput = std::variant<Key, Pad, OnScreen>;
using StickInput = std::variant<Keys, Pad, OnScreen>;

struct InputOptions {
    std::string group{}; // to turn on and off with Input::enable
};

// A game names what the player can do, once, in Game::init, and asks for it by that name:
//     input.stick("move", {Keys::Wasd, Pad::LeftStick, OnScreen::LeftStick});
//     input.action("jump", {Key::Space, Pad::South, OnScreen::Button});
//     ...
//     if (input.pressed("jump")) ...
// Asking for a name that was never given is an error. Ask in Scene::update.
class Input {
public:
    // Naming the same thing again replaces what it was, for example after the player has
    // chosen other keys.
    void stick(const std::string& name, std::vector<StickInput> inputs, const InputOptions& options = {});
    void action(const std::string& name, std::vector<ButtonInput> inputs, const InputOptions& options = {});

    // Length <= 1; x is right, y is up. See Camera::on_ground.
    vec2 stick(std::string_view name) const;
    bool down(std::string_view action) const;     // is held
    bool pressed(std::string_view action) const;  // went down; true for one update
    bool released(std::string_view action) const; // was let go; true for one update

    // Sticks and actions of a group that is off are as if nobody touched them, and what they
    // have on the screen is hidden. All groups start on.
    void enable(std::string_view group, bool on);

    // Single keys, for tools and shortcuts.
    bool down(Key key) const;
    bool pressed(Key key) const;
    bool released(Key key) const;

    // Fingers and the mouse, without those that started on a button or a touch control:
    // these never get here. The mouse is listed while it is over the window.
    std::vector<Pointer> pointers;
    bool touch = false; // the player last used a finger, not keys, a gamepad or the mouse

    Input();
    ~Input();

private:
    friend struct Internal;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mist
