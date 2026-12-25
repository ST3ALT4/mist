// The inside of Ui.
#pragma once

#include "overlay.h"
#include "pointers.h"

#include <mist/ui.h>

#include <map>
#include <optional>

namespace mist {

struct Ui::Impl {
    // A row or column that is being filled. What is in it is drawn at the top left corner of
    // the screen, and moved to its place at the end, when all sizes are known.
    struct Child {
        size_t items, areas; // the first of each; the last are before those of the next child
        vec2 size;
    };
    struct Layout {
        LayoutStyle style;
        std::optional<Place> place; // not if it is in another layout
        bool row = false;
        float padding = 0;
        size_t items = 0, areas = 0; // the first of each, the box behind them included
        std::vector<Child> children;
        std::optional<vec2> view; // of a scroll area
        uint64_t scroll = 0;      // the scroll area it is, or is in
        uint64_t outer_scroll = 0;
        bool keys = true;
    };
    struct Scroll {
        float offset = 0;   // how far down
        float velocity = 0; // per second, after it was let go
        Rect selected{};
        bool seen = true;
    };

    Screen screen;
    Fonts fonts;
    Pointers pointers;
    std::vector<OverlayItem> items;
    std::vector<Layout> layouts; // innermost last
    std::map<uint64_t, Scroll> scrolls;
    float seconds = 0; // since the last frame

    void begin_frame(vec2 pixels, const Rect& safe_pixels, float scale, float seconds = 0);
    // Call after Scene::draw. Puts the touch controls under everything the game drew.
    void end_frame(const TouchControls& controls, const Input& input);

    // Where to draw something: at its place, or as the next one in the current layout.
    Rect put(const Place& place, vec2 size) const;
    Rect next(vec2 size);

    Pointers::Look add_control(Pointers::Kind kind, std::string_view label, const ButtonStyle& style, const Rect& rect);
    void add_box(const Rect& rect, vec4 color, float radius, float border, Texture texture = {});
    void add_text(std::string_view text, const Rect& rect, const TextStyle& style);
    // On one line in the middle of the height of `rect`, and made smaller if it is too wide.
    void add_label(std::string_view text, const Rect& rect, TextStyle style, float side);

    void shift(size_t first_item, size_t last_item, size_t first_area, size_t last_area, vec2 by);
    void finish(Layout& layout, const Theme& theme);
    float scroll_to(const Layout& layout, float content, float view);
};

} // namespace mist
