// Reads fonts, lays text out and draws single glyphs. Knows nothing of the GPU.
#pragma once

#include <mist/font.h>

#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace mist {

// Takes the first character off `text`, which must not be empty. Bad bytes give U+FFFD.
char32_t next_character(std::string_view& text);

struct TextLayout {
    struct Glyph {
        int index;     // in the font
        vec2 position; // of its origin on the baseline, from the top left of the text
    };
    std::vector<Glyph> glyphs; // those that can be seen: no spaces
    vec2 size{0};
};

// Says how a glyph looks, exactly to the pixel.
struct GlyphKey {
    uint32_t font = 0;
    int index = 0;
    // In quarter pixels, so that the text is as wide as its layout says.
    int size = 0;
    int outline = 0; // 0: the glyph itself; above: a fatter one to go behind it
    bool operator==(const GlyphKey&) const = default;
};

struct GlyphBitmap {
    int width = 0, height = 0;
    int left = 0, top = 0;         // from the origin on the baseline to the top left, in pixels
    std::vector<uint8_t> coverage; // 0 to 255, top row first
};

class Fonts {
public:
    Fonts();
    ~Fonts();
    Fonts(const Fonts&) = delete;
    Fonts& operator=(const Fonts&) = delete;

    // `file` is a .ttf. `name` is only used in errors.
    Font load(std::vector<uint8_t> file, const std::string& name);
    bool empty() const { return faces_.empty(); }

    // In the units of style.size, which must be set.
    TextLayout layout(std::string_view text, const TextStyle& style);
    GlyphBitmap draw(const GlyphKey& key) const;

private:
    struct Face;
    Face& find(uint32_t font) const;
    std::vector<std::unique_ptr<Face>> faces_;
};

} // namespace mist
