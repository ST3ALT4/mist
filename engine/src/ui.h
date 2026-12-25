// The inside of Ui.
#pragma once

#include "overlay.h"
#include "pointers.h"

#include <mist/ui.h>

namespace mist {

struct Ui::Impl {
    Screen screen;
    Fonts fonts;
    Pointers pointers;
    std::vector<OverlayItem> items;

    void begin_frame(vec2 pixels, const Rect& safe_pixels, float scale);
    // Call after Scene::draw. Puts the touch controls under everything the game drew.
    void end_frame(const TouchControls& controls, bool show_controls);

    void add_box(const Rect& rect, vec4 color, float radius, float border, Texture texture = {});
    void add_text(std::string_view text, const Place& place, const TextStyle& style);
};

} // namespace mist
