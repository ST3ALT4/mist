// Decides who a finger, the mouse or a key belongs to: something of the UI, the touch controls
// or the game.
#pragma once

#include <mist/mist.h>

#include <map>
#include <optional>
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

inline constexpr Rect kNoClip{vec2(-1e9f), vec2(1e9f)};
Rect overlap(const Rect& a, const Rect& b);

enum class Side { Left, Right }; // of the screen: which stick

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
    void wheel(float up);          // in UI units
    void use_keyboard(Input& input); // or a gamepad
    void hide_on_screen(Input& input) { hide_controls(input); }

    // Keys and gamepads select one of the areas that `keys` was set for. `direction` is one
    // step right, left, down (y 1) or up (y -1).
    void go(vec2 direction);
    // Presses what is selected. True if there is a menu: then the key was meant for it.
    bool confirm();
    // The same for a direction that a gamepad holds, once per frame: goes on after a moment.
    void hold(vec2 direction, float seconds);

    // Lets go of controls that the game has turned off.
    void apply(Input& input);
    vec2 stick(Side side, const TouchControls& controls) const; // y is up, length <= 1
    // The engine calls this after each update, so that each update sees a change once.
    static void end_update(Input& input);

    // While a frame is drawn, by Ui. Areas claim touches from the next frame on, since
    // people touch what they see.
    enum class Kind { Panel, Button, Slider, Scroll };
    struct Look {
        uint64_t id = 0;
        bool clicked = false, pressed = false, hovered = false, selected = false;
        std::optional<float> drag; // of a slider: how far along it was put, 0 to 1
        int steps = 0;             // of a slider: by keys
    };
    // `scroll` is the id of the scroll area it is in.
    Look add(Kind kind, uint64_t name, const Rect& rect, bool keys = false, uint64_t scroll = 0);
    void end_frame();
    // What was added is moved once a layout knows where it goes. From one count() to another.
    size_t count() const { return next_.size(); }
    void shift(size_t from, size_t to, vec2 by);
    void clip(size_t from, size_t to, const Rect& rect);
    void resize(size_t area, const Rect& rect) { next_[area].rect = rect; }
    std::optional<Rect> selected_rect(size_t from, size_t to) const; // of those just added

    // How far a scroll area was dragged since the last time this was asked, down is above 0.
    float take_scroll(uint64_t scroll);
    bool scrolling(uint64_t scroll) const;

    // Where the thumb on a stick landed; nothing if there is none.
    std::optional<vec2> stick_start(Side side) const;
    bool on_screen_button_held() const { return find_owner(Owner::OnScreenButton) != nullptr; }

private:
    enum class Owner { Game, Area, LeftStick, RightStick, OnScreenButton, Nobody };
    static Owner stick_owner(Side side) { return side == Side::Left ? Owner::LeftStick : Owner::RightStick; }
    struct Area {
        Kind kind;
        uint64_t id;
        Rect rect, clip;
        bool keys;
        uint64_t scroll;
    };
    struct Press {
        uint64_t id;
        vec2 position;
        Owner owner;
        uint64_t area = 0;
        bool slider = false;
        uint64_t scroll = 0; // that it may turn out to drag
        vec2 start{0};
        bool scrolls = false, slides = false;
    };
    const Area* hit(vec2 position) const;
    const Area* shown(uint64_t id) const;
    const Area* selected() const;
    const Area* first() const;
    Press* find(uint64_t id);
    const Press* find_owner(Owner owner) const;
    void hide_controls(Input& input);
    void slide(const Press& press);

    std::vector<Press> presses_;
    std::vector<Area> shown_, next_; // topmost last
    std::vector<uint64_t> clicks_;   // on buttons, not asked for yet
    std::map<uint64_t, float> drags_, scrolls_;
    std::map<uint64_t, int> steps_;
    uint64_t selected_ = 0;
    bool by_keys_ = false; // the player last used keys or a gamepad: the selection shows
    vec2 held_{0};
    float held_for_ = 0;
    vec2 mouse_{0};
    bool mouse_inside_ = false;
};

// In UI units; the button is a circle in this.
Rect on_screen_button_rect(const Screen& screen, const TouchControls& controls);

} // namespace mist
