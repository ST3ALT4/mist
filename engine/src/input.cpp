#include "input.h"

#include "internal.h"
#include "log.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <optional>
#include <string>

namespace mist {

namespace {

void finger(Engine& engine, const SDL_Event& e) {
    const SDL_TouchFingerEvent& f = e.tfinger;
    // The fingers on a touchpad are not on the screen.
    const SDL_TouchDeviceType type = SDL_GetTouchDeviceType(f.touchID);
    if (type == SDL_TOUCH_DEVICE_INDIRECT_ABSOLUTE || type == SDL_TOUCH_DEVICE_INDIRECT_RELATIVE) return;

    auto& ui = Internal::of(engine.ui);
    const vec2 position = vec2(f.x, f.y) * ui.screen.size;
    switch (e.type) {
    case SDL_EVENT_FINGER_DOWN:
        ui.pointers.down(f.fingerID, position, ui.screen, engine.controls, engine.input);
        break;
    case SDL_EVENT_FINGER_MOTION:
        ui.pointers.move(f.fingerID, position, ui.screen, engine.input);
        break;
    case SDL_EVENT_FINGER_UP:
        ui.pointers.move(f.fingerID, position, ui.screen, engine.input);
        ui.pointers.up(f.fingerID, engine.input);
        break;
    default:
        ui.pointers.cancel(f.fingerID, engine.input);
    }
}

// `x` and `y` are in the window's coordinates, which are not pixels on every system.
vec2 mouse_position(Engine& engine, SDL_Window* window, float x, float y) {
    int w = 1, h = 1;
    SDL_GetWindowSize(window, &w, &h);
    return vec2(x, y) / vec2(std::max(w, 1), std::max(h, 1)) * engine.ui.size();
}

// In the order of Key.
constexpr SDL_Scancode kKeys[] = {
    SDL_SCANCODE_A, SDL_SCANCODE_B, SDL_SCANCODE_C, SDL_SCANCODE_D, SDL_SCANCODE_E, SDL_SCANCODE_F, SDL_SCANCODE_G,
    SDL_SCANCODE_H, SDL_SCANCODE_I, SDL_SCANCODE_J, SDL_SCANCODE_K, SDL_SCANCODE_L, SDL_SCANCODE_M, SDL_SCANCODE_N,
    SDL_SCANCODE_O, SDL_SCANCODE_P, SDL_SCANCODE_Q, SDL_SCANCODE_R, SDL_SCANCODE_S, SDL_SCANCODE_T, SDL_SCANCODE_U,
    SDL_SCANCODE_V, SDL_SCANCODE_W, SDL_SCANCODE_X, SDL_SCANCODE_Y, SDL_SCANCODE_Z,
    SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3, SDL_SCANCODE_4, SDL_SCANCODE_5, SDL_SCANCODE_6, SDL_SCANCODE_7,
    SDL_SCANCODE_8, SDL_SCANCODE_9, SDL_SCANCODE_0,
    SDL_SCANCODE_RETURN, SDL_SCANCODE_ESCAPE, SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_TAB, SDL_SCANCODE_SPACE,
    SDL_SCANCODE_MINUS, SDL_SCANCODE_EQUALS, SDL_SCANCODE_LEFTBRACKET, SDL_SCANCODE_RIGHTBRACKET,
    SDL_SCANCODE_BACKSLASH, SDL_SCANCODE_SEMICOLON, SDL_SCANCODE_APOSTROPHE, SDL_SCANCODE_GRAVE, SDL_SCANCODE_COMMA,
    SDL_SCANCODE_PERIOD, SDL_SCANCODE_SLASH,
    SDL_SCANCODE_F1, SDL_SCANCODE_F2, SDL_SCANCODE_F3, SDL_SCANCODE_F4, SDL_SCANCODE_F5, SDL_SCANCODE_F6,
    SDL_SCANCODE_F7, SDL_SCANCODE_F8, SDL_SCANCODE_F9, SDL_SCANCODE_F10, SDL_SCANCODE_F11, SDL_SCANCODE_F12,
    SDL_SCANCODE_INSERT, SDL_SCANCODE_HOME, SDL_SCANCODE_PAGEUP, SDL_SCANCODE_DELETE, SDL_SCANCODE_END,
    SDL_SCANCODE_PAGEDOWN,
    SDL_SCANCODE_RIGHT, SDL_SCANCODE_LEFT, SDL_SCANCODE_DOWN, SDL_SCANCODE_UP,
    SDL_SCANCODE_LCTRL, SDL_SCANCODE_LSHIFT, SDL_SCANCODE_LALT, SDL_SCANCODE_RCTRL, SDL_SCANCODE_RSHIFT,
    SDL_SCANCODE_RALT,
};
static_assert(std::size(kKeys) == Internal::InputState::kKeys);
static_assert(kKeys[size_t(Key::Space)] == SDL_SCANCODE_SPACE && kKeys[size_t(Key::Slash)] == SDL_SCANCODE_SLASH &&
              kKeys[size_t(Key::F12)] == SDL_SCANCODE_F12 && kKeys[size_t(Key::Up)] == SDL_SCANCODE_UP &&
              kKeys[size_t(Key::RightAlt)] == SDL_SCANCODE_RALT);

// What a key does in menus.
// True if the key was for a menu, and not for the game.
bool navigate(Pointers& pointers, const SDL_KeyboardEvent& e) {
    switch (e.scancode) {
    case SDL_SCANCODE_UP: case SDL_SCANCODE_W: pointers.go({0, -1}); return false;
    case SDL_SCANCODE_DOWN: case SDL_SCANCODE_S: pointers.go({0, 1}); return false;
    case SDL_SCANCODE_LEFT: case SDL_SCANCODE_A: pointers.go({-1, 0}); return false;
    case SDL_SCANCODE_RIGHT: case SDL_SCANCODE_D: pointers.go({1, 0}); return false;
    case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: case SDL_SCANCODE_SPACE:
        return !e.repeat && pointers.confirm();
    default: return false;
    }
}

// The direction that gamepads hold, for menus: one of four, or none.
vec2 held_direction(const Internal::InputState& state) {
    auto held = [&](Pad p) {
        const auto& b = state.pad[size_t(p)];
        return float(b.down || b.pressed);
    };
    vec2 d(held(Pad::Right) - held(Pad::Left), held(Pad::Down) - held(Pad::Up));
    if (d == vec2(0)) {
        d = state.pad_stick(Pad::LeftStick) * vec2(1, -1);
        if (glm::length(d) < 0.5f) return vec2(0);
    }
    if (std::abs(d.x) > std::abs(d.y)) return {d.x > 0 ? 1 : -1, 0};
    return {0, d.y > 0 ? 1 : -1};
}

void key(Engine& engine, const SDL_KeyboardEvent& e) {
    const bool taken = e.down && navigate(Internal::of(engine.ui).pointers, e);
    if (e.repeat) return;
    const auto found = std::find(std::begin(kKeys), std::end(kKeys), e.scancode);
    if (found != std::end(kKeys)) {
        auto& button = Internal::of(engine.input).keys[size_t(found - std::begin(kKeys))];
        button.set(e.down);
        if (taken) button.take();
    }
    // A phone's back button is no sign of a keyboard.
    if (e.down && e.scancode != SDL_SCANCODE_AC_BACK) Internal::of(engine.ui).pointers.use_keyboard(engine.input);
}

std::optional<Pad> pad_button(uint8_t button) {
    switch (button) {
    case SDL_GAMEPAD_BUTTON_SOUTH: return Pad::South;
    case SDL_GAMEPAD_BUTTON_EAST: return Pad::East;
    case SDL_GAMEPAD_BUTTON_WEST: return Pad::West;
    case SDL_GAMEPAD_BUTTON_NORTH: return Pad::North;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return Pad::LeftShoulder;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return Pad::RightShoulder;
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: return Pad::LeftStickPress;
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return Pad::RightStickPress;
    case SDL_GAMEPAD_BUTTON_START: return Pad::Start;
    case SDL_GAMEPAD_BUTTON_BACK: return Pad::Back;
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return Pad::Up;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return Pad::Down;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return Pad::Left;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return Pad::Right;
    default: return {};
    }
}

// True if the player did something with it.
bool gamepad_axis(Internal::InputState& state, const SDL_GamepadAxisEvent& e) {
    const float value = std::max(float(e.value) / 32767, -1.0f);
    if (e.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || e.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
        const Pad trigger = e.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? Pad::LeftTrigger : Pad::RightTrigger;
        // Is let go further out than it is pressed, or it would flutter in between.
        const bool held = state.gamepads[e.which].down[size_t(trigger)];
        return state.set_pad_button(e.which, trigger, value > (held ? 0.35f : 0.5f));
    }
    const bool right = e.axis == SDL_GAMEPAD_AXIS_RIGHTX || e.axis == SDL_GAMEPAD_AXIS_RIGHTY;
    vec2 stick = state.gamepads[e.which].sticks[right];
    if (e.axis == SDL_GAMEPAD_AXIS_LEFTX || e.axis == SDL_GAMEPAD_AXIS_RIGHTX) stick.x = value;
    else stick.y = -value;
    return state.set_pad_stick(e.which, right ? Pad::RightStick : Pad::LeftStick, stick);
}

void gamepad(Engine& engine, const SDL_Event& e) {
    auto& state = Internal::of(engine.input);
    bool used = false;
    switch (e.type) {
    case SDL_EVENT_GAMEPAD_ADDED:
        if (SDL_Gamepad* added = SDL_OpenGamepad(e.gdevice.which)) {
            const char* name = SDL_GetGamepadName(added);
            log(std::string("gamepad: ") + (name ? name : "unknown"));
        }
        break;
    case SDL_EVENT_GAMEPAD_REMOVED:
        state.remove_gamepad(e.gdevice.which);
        SDL_CloseGamepad(SDL_GetGamepadFromID(e.gdevice.which));
        break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        used = gamepad_axis(state, e.gaxis);
        break;
    default:
        if (const std::optional<Pad> button = pad_button(e.gbutton.button))
            used = state.set_pad_button(e.gbutton.which, *button, e.gbutton.down);
    }
    if (!used) return;
    Pointers& pointers = Internal::of(engine.ui).pointers;
    if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH &&
        pointers.confirm())
        state.pad[size_t(Pad::South)].take();
    // Directions wait for the next frame, see begin_ui; the first may only show what is selected.
    if (held_direction(state) == vec2(0)) pointers.use_keyboard(engine.input);
    else pointers.hide_on_screen(engine.input);
}

} // namespace

void handle_input(Engine& engine, SDL_Window* window, const SDL_Event& e) {
    auto& ui = Internal::of(engine.ui);
    switch (e.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        key(engine, e.key);
        break;
    case SDL_EVENT_GAMEPAD_ADDED:
    case SDL_EVENT_GAMEPAD_REMOVED:
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        gamepad(engine, e);
        break;
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
        finger(engine, e);
        break;
    // With --touch the mouse arrives as a finger, and once is enough.
    case SDL_EVENT_MOUSE_MOTION:
        if (!SDL_GetHintBoolean(SDL_HINT_MOUSE_TOUCH_EVENTS, false))
            ui.pointers.move(0, mouse_position(engine, window, e.motion.x, e.motion.y), ui.screen, engine.input);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (e.button.button != SDL_BUTTON_LEFT || SDL_GetHintBoolean(SDL_HINT_MOUSE_TOUCH_EVENTS, false)) break;
        ui.pointers.move(0, mouse_position(engine, window, e.button.x, e.button.y), ui.screen, engine.input);
        if (e.button.down)
            ui.pointers.down(0, mouse_position(engine, window, e.button.x, e.button.y), ui.screen, engine.controls,
                             engine.input);
        else ui.pointers.up(0, engine.input);
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        ui.pointers.wheel((e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.0f : 1.0f) * e.wheel.y * 60);
        break;
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        ui.pointers.mouse_left(engine.input);
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        release_input(engine);
        break;
    }
}

void release_input(Engine& engine) {
    Internal::of(engine.ui).pointers.cancel_all(engine.input);
    Internal::of(engine.input).drop_all();
}

void begin_update(Engine& engine) {
    Pointers& pointers = Internal::of(engine.ui).pointers;
    pointers.apply(engine.input);
    for (Side side : {Side::Left, Side::Right})
        Internal::of(engine.input).on_screen_sticks[size_t(side)] = pointers.stick(side, engine.controls);
}

void end_update(Engine& engine) {
    Internal::of(engine.input).end_update();
    Pointers::end_update(engine.input);
}

void begin_ui(Engine& engine, SDL_Window* window, float seconds) {
    int width = 1, height = 1, pixel_width = 1, pixel_height = 1;
    SDL_GetWindowSize(window, &width, &height);
    SDL_GetWindowSizeInPixels(window, &pixel_width, &pixel_height);
    const vec2 pixels(pixel_width, pixel_height);
    const vec2 density = pixels / glm::max(vec2(width, height), vec2(1));
    SDL_Rect safe{0, 0, width, height};
    SDL_GetWindowSafeArea(window, &safe);
    const Rect safe_pixels{vec2(safe.x, safe.y) * density, vec2(safe.x + safe.w, safe.y + safe.h) * density};
    auto& ui = Internal::of(engine.ui);
    ui.begin_frame(pixels, safe_pixels, engine.ui.scale, seconds);
    ui.pointers.hold(held_direction(Internal::of(engine.input)), seconds);
}

} // namespace mist
