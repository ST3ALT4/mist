// Decides who a finger or mouse press belongs to: a button, the touch controls or the game.
#pragma once

#include <mist/mist.h>

#include <vector>

namespace mist {

// The window, measured in UI units.
struct Screen {
    vec2 pixels{1280, 720};
    float unit = 1; // pixels in a UI unit
    vec2 size{1280, 720};
    Rect safe{vec2(0), vec2(1280, 720)};
};
Screen make_screen(vec2 pixels, const Rect& safe_pixels, float scale);
Rect place_rect(const Screen& screen, const Place& place, vec2 size);

class Pointers {
public:
    // Positions are in UI units. `id` is 0 for the mouse. These come as they happen, between frames.
    void down(uint64_t id, vec2 position, const Screen& screen, const TouchControls& controls, Input& input);
    void move(uint64_t id, vec2 position, const Screen& screen, Input& input); // the mouse also moves while up
    void up(uint64_t id, Input& input);
    // The touch or press ends without counting as a click.
    void cancel(uint64_t id, Input& input);
    void cancel_all(Input& input);
    void mouse_left(Input& input); // the window
    void use_keyboard(Input& input); // or a gamepad

    // Lets go of controls that the game has turned off.
    void apply(Input& input);
    vec2 stick(const TouchControls& controls) const; // y is up, length <= 1
    // The engine calls this after each update, so that each update sees a change once.
    static void end_update(Input& input);

    // While a frame is drawn, by Ui. Areas claim touches from the next frame on, since
    // people touch what they see.
    struct Look {
        bool clicked, pressed, hovered;
    };
    Look add_button(uint64_t name, const Rect& rect);
    void add_panel(const Rect& rect) { next_.push_back({0, rect}); }
    void end_frame();

    bool stick_held() const { return find_owner(Owner::Stick) != nullptr; }
    vec2 stick_start() const { return stick_start_; }
    bool on_screen_button_held() const { return find_owner(Owner::OnScreenButton) != nullptr; }

private:
    enum class Owner { Game, Button, Stick, OnScreenButton, Nobody };
    struct Press {
        uint64_t id;
        vec2 position;
        Owner owner;
        uint64_t button;
    };
    struct Area {
        uint64_t button; // 0 for a panel
        Rect rect;
    };
    const Area* hit(vec2 position) const;
    Press* find(uint64_t id);
    const Press* find_owner(Owner owner) const;
    void hide_controls(Input& input);

    std::vector<Press> presses_;
    std::vector<Area> shown_, next_; // topmost last
    std::vector<uint64_t> clicks_;   // buttons whose click has not been asked for
    vec2 stick_start_{0};
    vec2 mouse_{0};
    bool mouse_inside_ = false;
};

// In UI units; the button is a circle in this.
Rect on_screen_button_rect(const Screen& screen, const TouchControls& controls);

} // namespace mist
