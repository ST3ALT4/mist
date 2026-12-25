// Fingers and the mouse, and the controls that the engine puts on touch screens.
#pragma once

#include <mist/components.h>

#include <cstdint>
#include <string>

namespace mist {

// A finger on the screen, or the mouse. See Input::pointers.
struct Pointer {
    uint64_t id = 0;       // 0 is the mouse. A finger keeps its id until it is lifted
    vec2 position{0};      // in UI units, from the top left of the screen
    vec2 pixel{0};         // the same in pixels
    bool down = false;     // touching, or the left mouse button held
    bool pressed = false;  // went down; true for one update
    bool released = false; // went up; true for one update. Stays false when the system takes a touch away
    bool mouse() const { return id == 0; }
};

// Shown while the game is played by touch, hidden once a key or the mouse is used.
// Set on Engine; changes take effect at once, also while a finger is on a control.
struct TouchControls {
    bool stick = true;  // appears under a thumb in the lower left, and drives Input::move
    bool action = true; // the button at the lower right, for Input::action
    std::string action_label{};       // needs a font
    vec2 action_offset{-50, -50};     // from the lower right corner, in UI units
    float action_size = 140;
    float stick_size = 170;           // the thumb gives full speed at half of this from where it landed
    vec4 color{1, 1, 1, 0.5f};        // of the lines; what is behind them is darkened
};

} // namespace mist
