#include "input.h"

#include "internal.h"

#include <algorithm>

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

void key(Engine& engine, const SDL_KeyboardEvent& e) {
    Input& input = engine.input;
    if (e.scancode < 0 || e.scancode >= SDL_SCANCODE_COUNT) return;
    if (!e.down) {
        input.down_[e.scancode] = false;
    } else if (!e.repeat) {
        input.down_[e.scancode] = input.pressed_[e.scancode] = true;
        if (e.scancode == SDL_SCANCODE_SPACE) input.action = true;
        // A phone's back button is no sign of a keyboard.
        if (e.scancode != SDL_SCANCODE_AC_BACK) Internal::of(engine.ui).pointers.use_keyboard(input);
    }
}

} // namespace

void handle_input(Engine& engine, SDL_Window* window, const SDL_Event& e) {
    auto& ui = Internal::of(engine.ui);
    switch (e.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        key(engine, e.key);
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
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        ui.pointers.mouse_left(engine.input);
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        release_input(engine);
        break;
    }
}

void release_input(Engine& engine) {
    Input& input = engine.input;
    Internal::of(engine.ui).pointers.cancel_all(input);
    input.down_.fill(false);
    input.pressed_.fill(false);
    input.action = false;
}

void begin_update(Engine& engine) {
    Input& in = engine.input;
    auto axis = [&](SDL_Scancode a, SDL_Scancode a2, SDL_Scancode b, SDL_Scancode b2) {
        return float(in.down(b) || in.down(b2)) - float(in.down(a) || in.down(a2));
    };
    vec2 move(axis(SDL_SCANCODE_A, SDL_SCANCODE_LEFT, SDL_SCANCODE_D, SDL_SCANCODE_RIGHT),
              axis(SDL_SCANCODE_S, SDL_SCANCODE_DOWN, SDL_SCANCODE_W, SDL_SCANCODE_UP));
    Pointers& pointers = Internal::of(engine.ui).pointers;
    pointers.apply(engine.controls);
    move += pointers.stick(engine.controls);
    const float len = glm::length(move);
    in.move = len > 1.0f ? move / len : move;
}

void end_update(Engine& engine) {
    engine.input.action = false;
    engine.input.pressed_.fill(false);
    Pointers::end_update(engine.input);
}

void begin_ui(Engine& engine, SDL_Window* window) {
    int width = 1, height = 1, pixel_width = 1, pixel_height = 1;
    SDL_GetWindowSize(window, &width, &height);
    SDL_GetWindowSizeInPixels(window, &pixel_width, &pixel_height);
    const vec2 pixels(pixel_width, pixel_height);
    const vec2 density = pixels / glm::max(vec2(width, height), vec2(1));
    SDL_Rect safe{0, 0, width, height};
    SDL_GetWindowSafeArea(window, &safe);
    const Rect safe_pixels{vec2(safe.x, safe.y) * density, vec2(safe.x + safe.w, safe.y + safe.h) * density};
    Internal::of(engine.ui).begin_frame(pixels, safe_pixels, engine.ui.scale);
}

} // namespace mist
