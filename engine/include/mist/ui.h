// Text, images and buttons on top of the scene. There are no widgets to keep: a game draws
// what it wants to see in every Game::draw, in order, later things over earlier ones.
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

struct ImageStyle {
    vec4 color{1};       // multiplied with the texture
    vec4 uv{0, 0, 1, 1}; // as in Sprite::uv
    float rotation = 0;  // radians, clockwise, about the centre
    float radius = 0;    // of rounded corners
};

struct BoxStyle {
    vec4 color{0, 0, 0, 0.6f};
    float radius = 12;
    float border = 0; // above 0: only a frame of this width
};

struct ButtonStyle {
    vec4 color{0.05f, 0.12f, 0.25f, 0.85f}; // lighter under the mouse, darker while pressed
    Texture texture{};                      // multiplied with the colour
    float radius = 14;
    TextStyle text{.size = 30}; // made smaller if the label does not fit
    // Tells buttons apart from one frame to the next. Give one to a button whose label may
    // change while it is held; otherwise the label is used.
    std::string_view id{};
};

class Ui {
public:
    void text(std::string_view text, const Place& place, const TextStyle& style = {});
    void image(Texture texture, const Place& place, vec2 size, const ImageStyle& style = {});
    void box(const Place& place, vec2 size, const BoxStyle& style = {});
    // A box that keeps touches on it from the game and the touch controls, as buttons do.
    void panel(const Place& place, vec2 size, const BoxStyle& style = {});
    // True once for each click: pressed on the button and let go on it. Sliding off cancels.
    // Touches meet the buttons as last shown, before the next update, so that what lands on
    // a button never reaches the game. Clicks wait here until asked for, so call this from
    // Game::draw, which runs exactly once per frame, and not from Game::update.
    bool button(std::string_view label, const Place& place, vec2 size, const ButtonStyle& style = {});

    // The size that text() takes up, without the outline.
    vec2 measure(std::string_view text, const TextStyle& style = {}) const;
    Rect rect(const Place& place, vec2 size) const; // where a thing of this size would be
    vec2 size() const;                              // of the whole screen
    Rect safe() const;                              // the part that Place pins to

    // Makes everything larger or smaller, as a setting for players. Takes effect in the next frame.
    float scale = 1;

    Ui();
    ~Ui();
    struct Impl;
    Impl& impl() { return *impl_; } // for the engine

private:
    std::unique_ptr<Impl> impl_;
};

} // namespace mist
