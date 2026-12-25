#include "text.h"

#include <stb_truetype.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace mist {

char32_t next_character(std::string_view& text) {
    constexpr char32_t kBad = 0xFFFD;
    const auto byte = [&](size_t i) { return static_cast<unsigned char>(text[i]); };
    const unsigned first = byte(0);
    const size_t length = first < 0x80 ? 1 : first >= 0xC2 && first < 0xE0 ? 2 : first >= 0xE0 && first < 0xF0 ? 3
                        : first >= 0xF0 && first < 0xF5                    ? 4
                                                                           : 0;
    if (length <= 1) {
        text.remove_prefix(1);
        return length ? first : kBad;
    }
    char32_t c = first & (0x7F >> length);
    size_t used = 1;
    for (; used < length && used < text.size() && (byte(used) & 0xC0) == 0x80; ++used) c = c << 6 | (byte(used) & 0x3F);
    text.remove_prefix(used); // what follows a cut-off character may be fine
    const bool too_long = (length == 3 && c < 0x800) || (length == 4 && c < 0x10000); // a shorter form exists
    if (used < length || too_long || (c >= 0xD800 && c < 0xE000) || c > 0x10FFFF) return kBad;
    return c;
}

// Lengths are for text of size 1.
struct Fonts::Face {
    struct Character {
        int glyph;
        float advance;
        bool visible;
    };
    std::vector<uint8_t> file; // `info` points into it
    stbtt_fontinfo info{};
    float unit = 0; // one of the font's own units
    float ascent = 0, line_height = 0;
    std::unordered_map<char32_t, Character> characters;
    std::unordered_map<uint64_t, float> kerning; // by both glyphs: looking it up in the file is slow

    const Character& character(char32_t c) {
        const auto [it, added] = characters.try_emplace(c);
        if (added) {
            const int glyph = stbtt_FindGlyphIndex(&info, int(c));
            int advance = 0, bearing = 0;
            stbtt_GetGlyphHMetrics(&info, glyph, &advance, &bearing);
            it->second = {glyph, float(advance) * unit, !stbtt_IsGlyphEmpty(&info, glyph)};
        }
        return it->second;
    }

    float kern(int left, int right) {
        const auto [it, added] = kerning.try_emplace(uint64_t(left) << 32 | uint32_t(right));
        if (added) it->second = float(stbtt_GetGlyphKernAdvance(&info, left, right)) * unit;
        return it->second;
    }
};

Fonts::Fonts() = default;
Fonts::~Fonts() = default;

// The default handle, 0, is the first font.
Fonts::Face& Fonts::find(uint32_t font) const { return *faces_.at(std::max(font, 1u) - 1); }

Font Fonts::load(std::vector<uint8_t> file, const std::string& name) {
    auto face = std::make_unique<Face>();
    face->file = std::move(file);
    const int offset = face->file.size() > 12 ? stbtt_GetFontOffsetForIndex(face->file.data(), 0) : -1;
    if (offset < 0 || !stbtt_InitFont(&face->info, face->file.data(), offset))
        throw std::runtime_error("cannot load font '" + name + "': not a TrueType font");
    face->unit = stbtt_ScaleForMappingEmToPixels(&face->info, 1);
    int ascent = 0, descent = 0, gap = 0;
    stbtt_GetFontVMetrics(&face->info, &ascent, &descent, &gap);
    face->ascent = float(ascent) * face->unit;
    face->line_height = float(ascent - descent + gap) * face->unit;
    faces_.push_back(std::move(face));
    return Font{uint32_t(faces_.size())}; // 0 is the default handle
}

TextLayout Fonts::layout(std::string_view text, const TextStyle& style) {
    if (faces_.empty()) throw std::runtime_error("text needs a font: call Engine::load_font first");
    Face& face = find(style.font.id);
    const float wrap = style.wrap > 0 && style.size > 0 ? style.wrap / style.size : 0; // from here on the size is 1

    struct Line {
        size_t first; // glyph
        float width;
    };
    TextLayout out;
    std::vector<Line> lines{{0, 0}};
    float pen = 0;
    float ink = 0;            // where the last visible glyph ended
    int previous = 0;         // glyph to kern with
    size_t word = 0;          // first glyph of the current word
    float word_x = 0;         // where that word starts
    float width_before = 0;   // of the line without the word and the spaces before it
    auto end_line = [&](float width, size_t next) {
        lines.back().width = width;
        lines.push_back({next, 0});
        word = next;
        word_x = width_before = 0;
    };

    while (!text.empty()) {
        char32_t c = next_character(text);
        if (c == '\n') {
            end_line(pen, out.glyphs.size());
            pen = ink = 0;
            previous = 0;
            continue;
        }
        if (c == '\t') c = ' ';
        // Control characters, and marks that only matter to scripts this does not handle.
        if (c < 0x20 || (c >= 0x7F && c < 0xA0) || c == 0xAD || (c >= 0x200B && c <= 0x200F) || c == 0xFEFF) continue;

        const Face::Character& character = face.character(c);
        float x = pen + (previous ? face.kern(previous, character.glyph) : 0);
        previous = character.glyph;
        if (c == ' ') {
            pen = x + character.advance;
            if (word < out.glyphs.size()) width_before = ink; // the first space after a word
            word = out.glyphs.size();
            word_x = pen;
            continue;
        }
        constexpr float kSlack = 1e-3f; // so that text fits in its own measured width
        if (wrap > 0 && x + character.advance > wrap + kSlack && word > lines.back().first) {
            // Take the word to the next line.
            for (size_t i = word; i < out.glyphs.size(); ++i) out.glyphs[i].position.x -= word_x;
            x = std::max(x - word_x, 0.0f);
            end_line(width_before, word);
        }
        if (wrap > 0 && x + character.advance > wrap + kSlack && out.glyphs.size() > lines.back().first) {
            end_line(ink, out.glyphs.size()); // not even the word fits: break it
            x = 0;
        }
        out.glyphs.push_back({character.visible ? character.glyph : -1, {x, 0}});
        pen = ink = x + character.advance;
    }
    lines.back().width = pen;

    for (const Line& line : lines) out.size.x = std::max(out.size.x, line.width);
    out.size.y = float(lines.size()) * face.line_height;
    for (size_t l = 0; l < lines.size(); ++l) {
        const size_t end = l + 1 < lines.size() ? lines[l + 1].first : out.glyphs.size();
        const float shift = (out.size.x - lines[l].width) * 0.5f * float(style.align);
        for (size_t i = lines[l].first; i < end; ++i) {
            vec2& p = out.glyphs[i].position;
            p = vec2(p.x + shift, float(l) * face.line_height + face.ascent) * style.size;
        }
    }
    out.size *= style.size;
    std::erase_if(out.glyphs, [](const TextLayout::Glyph& g) { return g.index < 0; });
    return out;
}

GlyphBitmap Fonts::draw(const GlyphKey& key) const {
    const Face& face = find(key.font);
    const float scale = face.unit * float(key.size) / 4;
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    stbtt_GetGlyphBitmapBox(&face.info, key.index, scale, scale, &x0, &y0, &x1, &y1);
    const int width = x1 - x0, height = y1 - y0;
    if (width <= 0 || height <= 0) return {};
    GlyphBitmap plain{width, height, x0, y0, std::vector<uint8_t>(size_t(width) * size_t(height))};
    stbtt_MakeGlyphBitmap(&face.info, plain.coverage.data(), width, height, width, scale, scale, key.index);
    if (!key.outline) return plain;

    // Every pixel spreads over a disc with a soft edge.
    const float radius = float(key.outline) / 4;
    const int r = int(std::ceil(radius));
    GlyphBitmap fat{width + 2 * r, height + 2 * r, x0 - r, y0 - r, {}};
    fat.coverage.resize(size_t(fat.width) * size_t(fat.height));
    for (int dy = -r; dy <= r; ++dy) {
        for (int dx = -r; dx <= r; ++dx) {
            const float strength = std::clamp(radius + 0.5f - std::hypot(float(dx), float(dy)), 0.0f, 1.0f);
            const int weight = int(strength * 256);
            if (!weight) continue;
            for (int y = 0; y < height; ++y) {
                const uint8_t* from = &plain.coverage[size_t(y) * size_t(width)];
                uint8_t* to = &fat.coverage[size_t(y + dy + r) * size_t(fat.width) + size_t(dx + r)];
                for (int x = 0; x < width; ++x) to[x] = std::max(to[x], uint8_t(from[x] * weight >> 8));
            }
        }
    }
    return fat;
}

} // namespace mist
