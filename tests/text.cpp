#include "glyph_atlas.h"
#include "text.h"

#include "test.h"

#include <cmath>
#include <fstream>
#include <iterator>
#include <stdexcept>

using namespace mist;

namespace {

bool near(float a, float b, float tolerance = 1e-3f) { return std::abs(a - b) < tolerance; }

std::u32string decode(std::string_view text) {
    std::u32string out;
    while (!text.empty()) out += next_character(text);
    return out;
}

Fonts& fonts() {
    static Fonts fonts;
    if (fonts.empty()) {
        std::ifstream in(FONT_FILE, std::ios::binary);
        fonts.load({std::istreambuf_iterator<char>(in), {}}, "DejaVuSans.ttf");
    }
    return fonts;
}

vec2 size(std::string_view text, const TextStyle& style = {.size = 28}) { return fonts().layout(text, style).size; }
int lines(std::string_view text, const TextStyle& style = {.size = 28}) {
    return int(std::lround(size(text, style).y / size("", style).y));
}

GlyphKey key(char c, int pixels) {
    const char text[] = {c, 0};
    return {.index = fonts().layout(text, {.size = 28}).glyphs.at(0).index, .size = pixels * 4};
}

} // namespace

TEST(decodes_utf8) {
    CHECK(decode("aé€😀") == U"aé€😀");
    CHECK(decode("Ωя") == U"Ωя");
    CHECK(decode("").empty());
}

TEST(bad_utf8_gives_replacements_and_ends) {
    CHECK(decode("a\xFFz") == U"a\uFFFDz");
    CHECK(decode("\x80") == U"\uFFFD");
    CHECK(decode("\xC3") == U"\uFFFD");             // cut off at the end
    CHECK(decode("\xE2\x82z") == U"\uFFFDz");       // cut off by the next character
    CHECK(decode("\xC0\xAF") == U"\uFFFD\uFFFD");   // longer than needed
    CHECK(decode("\xE0\x80\xAF") == U"\uFFFD");
    CHECK(decode("\xED\xA0\x80") == U"\uFFFD");     // half of a UTF-16 pair
    CHECK(decode("\xF4\x90\x80\x80") == U"\uFFFD"); // above the last character
    for (int a = 0; a < 256; ++a) {
        for (int b = 0; b < 256; ++b) {
            const char bytes[] = {char(a), char(b), char(a ^ b)};
            fonts().layout({bytes, 3}, {.size = 28, .wrap = 20});
        }
    }
}

TEST(text_measures_as_the_sum_of_its_parts) {
    CHECK(near(size("nnnn").x, size("n").x * 4));
    CHECK(size("a b").x > size("ab").x);
    CHECK(near(size("n ").x, size("n").x + size(" ").x)); // to put something after it
    CHECK(size("").x == 0 && size("").y > 0);
    CHECK(near(size("Hello", {.size = 56}).x, size("Hello", {.size = 28}).x * 2));
    CHECK(size("AV").x < size("A").x + size("V").x); // kerning
    CHECK(lines("a\nb\n") == 3);
    CHECK(near(size("nn\nnnnn\nn").x, size("nnnn").x));
}

TEST(finds_accents_greek_and_cyrillic) {
    const int missing = fonts().layout("\U000E0FFF", {.size = 28}).glyphs.at(0).index;
    const TextLayout text = fonts().layout("éøßΩλЖя", {.size = 28});
    CHECK(text.glyphs.size() == 7);
    for (const TextLayout::Glyph& g : text.glyphs) CHECK(g.index != missing && g.index != 0);
    CHECK(fonts().layout("a\u200B\r\x01 b", {.size = 28}).glyphs.size() == 2); // nothing to see
}

TEST(aligns_lines_with_each_other) {
    for (const Align align : {Align::Left, Align::Center, Align::Right}) {
        const TextLayout text = fonts().layout("nnnn\nnn", {.size = 28, .align = align});
        const float n = size("n").x;
        CHECK(near(text.glyphs.at(0).position.x, 0));
        CHECK(near(text.glyphs.at(4).position.x, n * float(align)));
        CHECK(text.glyphs[4].position.y > text.glyphs[0].position.y);
    }
}

TEST(wraps_between_words) {
    const float n = size("n").x, space = size(" ").x;
    const float two = n * 4 + space; // "nn nn"
    CHECK(lines("nn nn nn", {.size = 28, .wrap = two + 1}) == 2);
    CHECK(near(size("nn nn nn", {.size = 28, .wrap = two + 1}).x, two)); // the space at the end does not count
    CHECK(lines("nn nn", {.size = 28, .wrap = two}) == 1);               // just fits
    CHECK(lines("nn nn", {.size = 28, .wrap = two - 1}) == 2);
    CHECK(lines("nn    nn", {.size = 28, .wrap = n * 3}) == 2);
    CHECK(near(size("nn    nn", {.size = 28, .wrap = n * 3}).x, n * 2));
    CHECK(lines("nn\nnn nn", {.size = 28, .wrap = two + 1}) == 2);
    const TextLayout text = fonts().layout("nn nn", {.size = 28, .wrap = n * 3});
    CHECK(near(text.glyphs.at(2).position.x, 0) && near(text.glyphs.at(3).position.x, n));
}

TEST(breaks_words_that_are_too_long) {
    const float n = size("n").x;
    CHECK(lines("nnnnn", {.size = 28, .wrap = n * 2.5f}) == 3);
    CHECK(lines("n nnnnn", {.size = 28, .wrap = n * 2.5f}) == 4);
    CHECK(lines("nnn", {.size = 28, .wrap = 0.01f}) == 3); // one a line, and it ends
    CHECK(size("nnnnn", {.size = 28, .wrap = n * 2.5f}).x <= n * 2.5f);
}

TEST(wrapped_text_fits_whatever_the_width) {
    const std::string_view text = "The quick  brown fox, jumps over;  the AVAVA lazy dog again and again.";
    const size_t all = fonts().layout(text, {.size = 28}).glyphs.size();
    for (float wrap = 40; wrap < 700; wrap += 7.3f) {
        const TextLayout out = fonts().layout(text, {.size = 28, .wrap = wrap});
        CHECK(out.size.x <= wrap + 0.1f && out.glyphs.size() == all);
        for (const TextLayout::Glyph& g : out.glyphs) CHECK(g.position.x >= -0.01f && g.position.x < out.size.x);
        CHECK(lines(text, {.size = 28, .wrap = out.size.x}) == lines(text, {.size = 28, .wrap = wrap})); // its own width is enough
    }
}

TEST(refuses_what_is_no_font) {
    Fonts none;
    bool threw = false;
    try {
        none.load({'n', 'o', 'p', 'e'}, "x");
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
    threw = false;
    try {
        none.layout("a", {});
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
}

TEST(outlines_surround_the_glyph) {
    GlyphKey k = key('o', 30);
    const GlyphBitmap plain = fonts().draw(k);
    k.outline = 8; // 2 pixels
    const GlyphBitmap fat = fonts().draw(k);
    CHECK(fat.width == plain.width + 4 && fat.left == plain.left - 2 && fat.top == plain.top - 2);
    for (int y = 0; y < plain.height; ++y)
        for (int x = 0; x < plain.width; ++x)
            CHECK(fat.coverage[size_t((y + 2) * fat.width + x + 2)] >= plain.coverage[size_t(y * plain.width + x)]);
}

TEST(atlas_starts_over_when_full) {
    GlyphAtlas atlas(128, 256);
    std::vector<GlyphKey> keys{key('a', 20)};
    atlas.require(fonts(), keys);
    CHECK(atlas.find(keys[0]).size.x > 0);
    atlas.clear_dirty();
    atlas.require(fonts(), keys);
    CHECK(atlas.dirty_begin() >= atlas.dirty_end()); // nothing new
    // A text that keeps changing its size never needs a larger image.
    for (int pixels = 8; pixels < 30; ++pixels) {
        keys = {key('a', pixels), key('b', pixels), key('c', pixels)};
        atlas.require(fonts(), keys);
        for (const GlyphKey& k : keys) {
            const GlyphAtlas::Spot spot = atlas.find(k);
            const GlyphBitmap bitmap = fonts().draw(k);
            CHECK(spot.size.x == bitmap.width && spot.at.y + spot.size.y <= atlas.size());
            for (int y = 0; y < bitmap.height; ++y)
                for (int x = 0; x < bitmap.width; ++x)
                    CHECK(atlas.row(spot.at.y + y)[spot.at.x + x] == bitmap.coverage[size_t(y * bitmap.width + x)]);
        }
    }
    CHECK(atlas.size() == 128);
    CHECK(atlas.find(key('a', 8)).size.x == 0); // gone
}

TEST(atlas_grows_and_then_does_without) {
    GlyphAtlas atlas(128, 256);
    std::vector<GlyphKey> keys;
    for (char c = 'a'; c <= 'z'; ++c) keys.push_back(key(c, 45));
    atlas.require(fonts(), keys);
    CHECK(atlas.size() == 256);
    for (const GlyphKey& k : keys) CHECK(atlas.find(k).size.x > 0);
    for (char c = 'a'; c <= 'z'; ++c) keys.push_back(key(c, 90));
    atlas.require(fonts(), keys);
    CHECK(atlas.size() == 256);
    int found = 0;
    for (const GlyphKey& k : keys) found += atlas.find(k).size.x > 0;
    CHECK(found > 26 && found < 52); // those without room are left out
    CHECK(atlas.row(1)[1] == 255); // the white spot survives
}
