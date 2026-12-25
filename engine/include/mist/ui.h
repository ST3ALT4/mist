// Text, images and buttons on top of the scene. There are no widgets to keep: a game draws
// what it wants to see in every Scene::draw, in order, later things over earlier ones.
//
// Sizes are in UI units. The screen is 720 units high whatever its pixels, more in windows
// narrower than 4:3, so that things are as large on a phone as in a 1280x720 window.
// x is right and y is down, from the top left of the screen. Colours are linear RGBA.
#pragma once

#include <mist/font.h>

#include <memory>
#include <string_view>

namespace mist {

enum class Anchor { TopLeft, Top, TopRight, Left, Center, Right, BottomLeft, Bottom, BottomRight };

struct Rect {
    vec2 min{0}, max{0};
    vec2 size() const { return max - min; }
    vec2 center() const { return (min + max) * 0.5f; }
    bool contains(vec2 p) const { return p.x >= min.x && p.y >= min.y && p.x < max.x && p.y < max.y; }
};

// Where something goes.
struct Place {
    // Pinned to an edge, corner or the centre of the safe area, which leaves out the camera
    // cutout and the like. The same point of the thing is put there: with TopRight, its
    // top right corner. The offset is right and down, so away from that corner is {-20, 20}.
    Place(Anchor anchor, vec2 offset = vec2(0)) : anchor(anchor), offset(offset) {}
    // At a point of the screen, such as one from Engine::to_ui. `anchor` is the point of the
    // thing to put there: with Bottom, it stands on the point.
    Place(vec2 point, Anchor anchor) : anchor(anchor), offset(point), pinned(false) {}

    Anchor anchor;
    vec2 offset;
    bool pinned = true;
};

// How everything looks that does not say otherwise: Ui::theme.
struct Theme {
    Font font{};
    float text_size = 28;
    vec4 text{1};
    vec4 control{0.05f, 0.12f, 0.25f, 0.85f}; // buttons and the like: lighter under the mouse, darker while pressed
    vec4 accent{0.95f, 0.45f, 0.10f, 1};      // what is selected, and how far sliders are
    vec4 panel{0, 0, 0, 0.6f};
    float radius = 14; // of rounded corners
    vec2 control_size{320, 64};
    float control_text_size = 30;
    float padding = 28; // between the edge of a panel and what is in it
};

struct ImageStyle {
    vec4 color{1};       // multiplied with the texture
    vec4 uv{0, 0, 1, 1}; // as in Sprite::uv
    float rotation = 0;  // radians, clockwise, about the centre
    float radius = 0;    // of rounded corners
};

struct BoxStyle {
    vec4 color = kThemeColor;
    float radius = -1; // the theme's
    float border = 0;  // above 0: only a frame of this width
};

// Of buttons and toggles.
struct ButtonStyle {
    vec2 size{0}; // the theme's
    vec4 color = kThemeColor;
    Texture texture{}; // multiplied with the colour
    float radius = -1;
    TextStyle text{}; // made smaller if the label does not fit
    // Tells buttons apart from one frame to the next. Give one to a button whose label may
    // change while it is held; otherwise the label is used.
    std::string_view id{};
};

struct SliderStyle {
    float min = 0, max = 1;
    float step = 0; // above 0: only whole steps from `min`, and the value is shown instead of a percentage
    ButtonStyle control{};
};

struct LayoutStyle {
    float gap = 12;              // between things
    bool panel = false;          // with a box behind them, which keeps touches from the game
    Align align = Align::Center; // across: of a column to the left or right, of a row to the top (Left) or bottom
    // Whether keys and gamepads can select what is in it. Turn it off for buttons that show
    // while the game is played, or the keys would do two things at once.
    bool keys = true;
};

// Everything can be put in two ways: at a Place of its own, or, without a Place, in a row or
// column, which finds the place.
class Ui {
public:
    Theme theme; // for what comes after it is set; stays from frame to frame

    void text(std::string_view text, const Place& place, const TextStyle& style = {});
    void image(Texture texture, const Place& place, vec2 size, const ImageStyle& style = {});
    void box(const Place& place, vec2 size, const BoxStyle& style = {});
    // A box that keeps touches on it from the game and the touch controls, as buttons do.
    void panel(const Place& place, vec2 size, const BoxStyle& style = {});
    // How much of something there is, from 0 to 1. The style is that of the full part.
    void progress(float part, const Place& place, vec2 size, const BoxStyle& style = {});

    // True once for each click: pressed on the button and let go on it. Sliding off cancels.
    // Touches meet the buttons as last shown, before the next update, so that what lands on
    // a button never reaches the game. Clicks wait here until asked for, so call this from
    // Scene::draw, which runs exactly once per frame, and not from Scene::update.
    bool button(std::string_view label, const Place& place, const ButtonStyle& style = {});
    // Turn or drag `value`, and are true when they have changed it.
    bool toggle(std::string_view label, bool& value, const Place& place, const ButtonStyle& style = {});
    bool slider(std::string_view label, float& value, const Place& place, const SliderStyle& style = {});

    void text(std::string_view text, const TextStyle& style = {});
    void image(Texture texture, vec2 size, const ImageStyle& style = {});
    void progress(float part, vec2 size, const BoxStyle& style = {});
    bool button(std::string_view label, const ButtonStyle& style = {});
    bool toggle(std::string_view label, bool& value, const ButtonStyle& style = {});
    bool slider(std::string_view label, float& value, const SliderStyle& style = {});
    void space(float size); // some room, more than the gap

    // Puts what `fn` draws side by side, or one below the other. They can be inside each other.
    //     ui.column({Anchor::Center}, {.gap = 16, .panel = true}, [&] {
    //         ui.text("Paused");
    //         if (ui.button("Continue")) paused = false;
    //     });
    // Arrow keys, WASD and gamepads select what is in them; Enter, Space and Pad::South press it.
    template <class Fn>
    void row(const Place& place, const LayoutStyle& style, Fn&& fn) {
        begin(&place, style, true, nullptr);
        fn();
        end();
    }
    template <class Fn>
    void row(const LayoutStyle& style, Fn&& fn) {
        begin(nullptr, style, true, nullptr);
        fn();
        end();
    }
    template <class Fn>
    void column(const Place& place, const LayoutStyle& style, Fn&& fn) {
        begin(&place, style, false, nullptr);
        fn();
        end();
    }
    template <class Fn>
    void column(const LayoutStyle& style, Fn&& fn) {
        begin(nullptr, style, false, nullptr);
        fn();
        end();
    }
    // A column that shows a part of this size, and is moved by dragging, the mouse wheel, or
    // selecting something outside of that part.
    template <class Fn>
    void scroll(const Place& place, vec2 size, const LayoutStyle& style, Fn&& fn) {
        begin(&place, style, false, &size);
        fn();
        end();
    }
    template <class Fn>
    void scroll(vec2 size, const LayoutStyle& style, Fn&& fn) {
        begin(nullptr, style, false, &size);
        fn();
        end();
    }

    // The size that text() takes up, without the outline.
    vec2 measure(std::string_view text, const TextStyle& style = {}) const;
    Rect rect(const Place& place, vec2 size) const; // where a thing of this size would be
    vec2 size() const;                              // of the whole screen
    Rect safe() const;                              // the part that Place pins to

    // Makes everything larger or smaller, as a setting for players. Takes effect in the next frame.
    float scale = 1;

    Ui();
    ~Ui();

private:
    friend struct Internal;
    void begin(const Place* place, const LayoutStyle& style, bool row, const vec2* scroll);
    void end();
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mist
