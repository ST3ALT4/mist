// What Ui draws: rectangles and glyphs in pixels, in drawing order.
#pragma once

#include "text.h"

#include <mist/ui.h>

namespace mist {

struct OverlayItem {
    // With a glyph, the center is that of its origin on the baseline, and half_size is the
    // scale to draw it at. The overlay pass knows the rest.
    vec2 center{0};
    vec2 half_size{0};
    vec4 uv{0, 0, 1, 1};
    vec4 color{1};
    float rotation = 0;
    float radius = 0;
    float border = 0; // above 0: only a frame of this width
    Texture texture{};
    Rect clip{vec2(-1e9f), vec2(1e9f)}; // nothing is drawn outside
    bool is_glyph = false;
    GlyphKey glyph{};
};

} // namespace mist
