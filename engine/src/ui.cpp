#include "ui.h"

#include "internal.h"

#include <algorithm>
#include <cmath>

namespace mist {

namespace {

// Larger glyphs are stretched, so that a huge title does not fill the glyph image.
constexpr float kMaxGlyphPixels = 384;

uint64_t hash(std::string_view text) {
    uint64_t h = 14695981039346656037u; // FNV-1a
    for (const char c : text) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211u;
    return h;
}

vec4 tinted(vec4 color, vec3 towards, float amount) { return {glm::mix(vec3(color), towards, amount), color.a}; }

} // namespace

Ui::Ui() : impl_(std::make_unique<Impl>()) {}
Ui::~Ui() = default;

vec2 Ui::size() const { return impl_->screen.size; }
Rect Ui::safe() const { return impl_->screen.safe; }
Rect Ui::rect(const Place& place, vec2 size) const { return place_rect(impl_->screen, place, size); }

vec2 Ui::measure(std::string_view text, const TextStyle& style) const { return impl_->fonts.layout(text, style).size; }

void Ui::text(std::string_view text, const Place& place, const TextStyle& style) {
    impl_->add_text(text, place, style);
}

void Ui::image(Texture texture, const Place& place, vec2 size, const ImageStyle& style) {
    const float unit = impl_->screen.unit;
    const Rect r = rect(place, size);
    impl_->items.push_back({.center = r.center() * unit,
                            .half_size = r.size() * 0.5f * unit,
                            .uv = style.uv,
                            .color = style.color,
                            .rotation = style.rotation,
                            .radius = style.radius * unit,
                            .texture = texture});
}

void Ui::box(const Place& place, vec2 size, const BoxStyle& style) {
    impl_->add_box(rect(place, size), style.color, style.radius, style.border);
}

void Ui::panel(const Place& place, vec2 size, const BoxStyle& style) {
    impl_->pointers.add_panel(rect(place, size));
    box(place, size, style);
}

bool Ui::button(std::string_view label, const Place& place, vec2 size, const ButtonStyle& style) {
    const Rect r = rect(place, size);
    const Pointers::Look look = impl_->pointers.add_button(hash(style.id.empty() ? label : style.id), r);
    vec4 color = style.color;
    if (look.pressed) color = tinted(color, vec3(0), 0.5f);
    else if (look.hovered) color = tinted(color, vec3(1), 0.15f);
    impl_->add_box(r, color, style.radius, 0, style.texture);

    if (!label.empty()) {
        TextStyle text = style.text;
        text.align = Align::Center;
        const vec2 needed = measure(label, text), room = glm::max(size - vec2(20, 4), vec2(1));
        text.size *= std::min({1.0f, room.x / std::max(needed.x, 1.0f), room.y / std::max(needed.y, 1.0f)});
        impl_->add_text(label, {r.center() + vec2(0, look.pressed ? 2 : 0), Anchor::Center}, text);
    }
    return look.clicked;
}

void Ui::Impl::add_box(const Rect& rect, vec4 color, float radius, float border, Texture texture) {
    items.push_back({.center = rect.center() * screen.unit,
                     .half_size = rect.size() * 0.5f * screen.unit,
                     .color = color,
                     .radius = radius * screen.unit,
                     .border = border * screen.unit,
                     .texture = texture});
}

void Ui::Impl::add_text(std::string_view text, const Place& place, const TextStyle& style) {
    const TextLayout layout = fonts.layout(text, style);
    const vec2 origin = place_rect(screen, place, layout.size).min;
    const float pixels = style.size * screen.unit;
    if (layout.glyphs.empty() || !(pixels >= 1)) return;
    const float drawn = std::min(pixels, kMaxGlyphPixels);
    GlyphKey key{.font = style.font.id, .size = int(std::lround(drawn * 4))};
    const float stretch = pixels / drawn;

    auto add = [&](int outline, vec4 color) {
        key.outline = outline;
        for (const TextLayout::Glyph& g : layout.glyphs) {
            key.index = g.index;
            // On whole pixels, or the glyph would be blurred.
            items.push_back({.center = glm::round((origin + g.position) * screen.unit),
                             .half_size = vec2(stretch),
                             .color = color,
                             .is_glyph = true,
                             .glyph = key});
        }
    };
    // All outlines first, so that none covers the letter before it.
    if (style.outline > 0) {
        const float width = std::clamp(style.outline * screen.unit / stretch, 0.5f, 16.0f);
        add(int(std::lround(width * 4)), style.outline_color);
    }
    add(0, style.color);
}

void Ui::Impl::begin_frame(vec2 pixels, const Rect& safe_pixels, float scale) {
    screen = make_screen(pixels, safe_pixels, scale);
    items.clear();
}

void Ui::Impl::end_frame(const TouchControls& controls, const Input& input) {
    pointers.end_frame();
    if (!input.touch) return;
    const size_t game_items = items.size();
    // Light on dark, to be seen over any scene.
    const vec4 faint(vec3(controls.color), controls.color.a * 0.5f), dark(vec3(0), controls.color.a * 0.6f);

    if (Internal::of(input).uses(OnScreen::Stick)) {
        const bool held = pointers.stick_held();
        const float radius = controls.stick_size * 0.5f;
        // While nobody holds it, it waits where a thumb is likely to be.
        const vec2 base = held ? pointers.stick_start()
                               : vec2(screen.safe.min.x, screen.safe.max.y) + vec2(1, -1) * (radius + 50);
        vec2 thumb = pointers.stick(controls) * radius;
        thumb.y = -thumb.y;
        auto disc = [&](vec2 center, float r, vec4 color, float border) {
            add_box({center - r, center + r}, color, r, border);
        };
        disc(base, radius, dark, 0);
        disc(base, radius, controls.color, 4);
        disc(base + thumb, radius * 0.45f, held ? controls.color : faint, 0);
    }
    if (Internal::of(input).uses(OnScreen::Button)) {
        const Rect r = on_screen_button_rect(screen, controls);
        const float radius = controls.button_size * 0.5f;
        const bool held = pointers.on_screen_button_held();
        add_box(r, held ? controls.color : dark, radius, 0);
        add_box(r, controls.color, radius, 4);
        if (!controls.button_label.empty() && !fonts.empty()) {
            TextStyle style{.size = controls.button_size * 0.24f, .color = {vec3(controls.color), 0.9f}};
            const float width = fonts.layout(controls.button_label, style).size.x;
            style.size *= std::min(1.0f, controls.button_size * 0.8f / std::max(width, 1.0f));
            add_text(controls.button_label, {r.center(), Anchor::Center}, style);
        }
    }
    std::rotate(items.begin(), items.begin() + long(game_items), items.end());
}

} // namespace mist
