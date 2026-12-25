// Fonts, and how text is laid out and drawn.
#pragma once

#include <mist/components.h>

namespace mist {

// Handle to a font, from Engine::load_font. The default handle is the font of Ui::theme, and if
// that has none, the first one loaded.
struct Font {
    uint32_t id = 0;
};

enum class Align { Left, Center, Right };

// Stands for the colour that Ui::theme has for this.
inline constexpr vec4 kThemeColor{-1};

// Text is UTF-8, in scripts written left to right without joining letters, such as Latin,
// Greek and Cyrillic. '\n' starts a new line. Bytes that are not UTF-8 show as U+FFFD, and
// characters the font lacks as its symbol for those, mostly an empty box.
struct TextStyle {
    float size = 0;                  // in UI units, as text editors count it: a capital is about 0.7 of it.
                                     // 0 is the theme's
    vec4 color = kThemeColor;        // linear RGBA
    Align align = Align::Left;       // of the lines with each other; the Place puts the whole text somewhere
    float wrap = 0;                  // breaks lines that are wider, between words if possible; 0 never does
    float outline = 0;               // width of a border around the letters, to stand out from the scene
    vec4 outline_color{0, 0, 0, 1};
    Font font{};
};

} // namespace mist
