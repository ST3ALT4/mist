// The inside of Input: what is held, and what it is called. Knows nothing of the system.
#pragma once

#include <mist/input.h>

#include <array>
#include <functional>
#include <map>
#include <set>

namespace mist {

struct Input::Impl {
    static constexpr size_t kKeys = size_t(Key::RightAlt) + 1, kPadButtons = size_t(Pad::LeftStick);

    struct Button {
        bool down = false, pressed = false, released = false;
        void set(bool on) {
            pressed = pressed || (on && !down);
            released = released || (!on && down);
            down = on;
        }
        // The game does not hear of this press, nor of its end.
        void take() { down = pressed = false; }
    };
    struct Gamepad {
        std::array<bool, kPadButtons> down{};
        std::array<vec2, 2> sticks{}; // left and right as they are, y up
    };
    template <class T>
    struct Named {
        std::vector<T> inputs;
        std::string group;
    };
    using Sticks = std::map<std::string, Named<StickInput>, std::less<>>;
    using Actions = std::map<std::string, Named<ButtonInput>, std::less<>>;

    std::array<Button, kKeys> keys;
    std::array<Button, kPadButtons> pad; // all gamepads together
    std::map<uint32_t, Gamepad> gamepads;
    Button on_screen;
    std::array<vec2, 2> on_screen_sticks{}; // left and right
    Sticks sticks;
    Actions actions;
    std::set<std::string, std::less<>> groups, off;

    // True if the player did something, not just rested a thumb on a stick.
    bool set_pad_button(uint32_t gamepad, Pad button, bool down);
    bool set_pad_stick(uint32_t gamepad, Pad stick, vec2 value);
    void remove_gamepad(uint32_t gamepad);
    vec2 pad_stick(Pad stick) const;

    const Button& button(const ButtonInput& input) const;
    bool any(std::string_view action, bool Button::* what) const;
    // Something that is on needs this control.
    bool uses(OnScreen control) const;

    void end_update();
    // As if nothing were held. Does not count as letting go.
    void drop_all();
};

} // namespace mist
