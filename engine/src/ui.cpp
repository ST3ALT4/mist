#include "ui.h"

#include "internal.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <utility>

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

TextStyle themed(TextStyle style, const Theme& theme) {
    if (style.color == kThemeColor) style.color = theme.text;
    if (style.size == 0) style.size = theme.text_size;
    if (style.font.id == 0) style.font = theme.font;
    return style;
}

BoxStyle themed(BoxStyle style, const Theme& theme, vec4 color) {
    if (style.color == kThemeColor) style.color = color;
    if (style.radius < 0) style.radius = theme.radius;
    return style;
}

ButtonStyle themed(ButtonStyle style, const Theme& theme) {
    if (style.size == vec2(0)) style.size = theme.control_size;
    if (style.color == kThemeColor) style.color = theme.control;
    if (style.radius < 0) style.radius = theme.radius;
    if (style.text.size == 0) style.text.size = theme.control_text_size;
    style.text = themed(style.text, theme);
    return style;
}

Rect inset(const Rect& r, float by) { return {r.min + by, glm::max(r.min + by, r.max - by)}; }

} // namespace

Ui::Ui() : impl_(std::make_unique<Impl>()) {}
Ui::~Ui() = default;

vec2 Ui::size() const { return impl_->screen.size; }
Rect Ui::safe() const { return impl_->screen.safe; }
Rect Ui::rect(const Place& place, vec2 size) const { return place_rect(impl_->screen, place, size); }

vec2 Ui::measure(std::string_view text, const TextStyle& style) const {
    return impl_->fonts.layout(text, themed(style, theme)).size;
}

// ---- things, drawn into a rectangle

namespace {

void draw_image(Internal::UiState& ui, Texture texture, const Rect& r, const ImageStyle& style) {
    const float unit = ui.screen.unit;
    ui.items.push_back({.center = r.center() * unit,
                        .half_size = r.size() * 0.5f * unit,
                        .uv = style.uv,
                        .color = style.color,
                        .rotation = style.rotation,
                        .radius = style.radius * unit,
                        .texture = texture});
}

void draw_progress(Internal::UiState& ui, const Theme& theme, float part, const Rect& r, const BoxStyle& given) {
    const BoxStyle style = themed(given, theme, theme.accent);
    ui.add_box(r, theme.panel, style.radius, 0);
    part = part >= 0 ? std::min(part, 1.0f) : 0; // NaN is nothing too
    if (part > 0) ui.add_box({r.min, {r.min.x + r.size().x * part, r.max.y}}, style.color, style.radius, 0);
}

vec4 control_color(const ButtonStyle& style, const Pointers::Look& look) {
    if (look.pressed) return tinted(style.color, vec3(0), 0.5f);
    if (look.hovered || look.selected) return tinted(style.color, vec3(1), 0.15f);
    return style.color;
}

void draw_selection(Internal::UiState& ui, const Theme& theme, const Rect& r, const ButtonStyle& style, bool selected) {
    constexpr float kWidth = 4;
    if (selected) ui.add_box({r.min - kWidth, r.max + kWidth}, theme.accent, style.radius + kWidth, kWidth);
}

bool draw_button(Internal::UiState& ui, const Theme& theme, std::string_view label, const Rect& r, const ButtonStyle& style) {
    const Pointers::Look look = ui.add_control(Pointers::Kind::Button, label, style, r);
    ui.add_box(r, control_color(style, look), style.radius, 0, style.texture);
    const vec2 pushed(0, look.pressed ? 2 : 0);
    ui.add_label(label, {r.min + vec2(10, 2) + pushed, r.max - vec2(10, 2) + pushed}, style.text, 0.5f);
    draw_selection(ui, theme, r, style, look.selected);
    return look.clicked;
}

bool draw_toggle(Internal::UiState& ui, const Theme& theme, std::string_view label, bool& value, const Rect& r,
                 const ButtonStyle& style) {
    const Pointers::Look look = ui.add_control(Pointers::Kind::Button, label, style, r);
    if (look.clicked) value = !value;
    ui.add_box(r, control_color(style, look), style.radius, 0, style.texture);
    const float height = r.size().y * 0.5f, side = r.size().y * 0.25f;
    const Rect track{{r.max.x - side - height * 1.8f, r.min.y + side}, r.max - side};
    ui.add_box(track, value ? theme.accent : vec4(0, 0, 0, 0.5f), height, 0);
    const float x = value ? track.max.x - height : track.min.x;
    ui.add_box(inset({{x, track.min.y}, {x + height, track.max.y}}, 3), theme.text, height, 0);
    ui.add_label(label, {r.min + vec2(18, 2), {track.min.x - 10, r.max.y - 2}}, style.text, 0);
    draw_selection(ui, theme, r, style, look.selected);
    return look.clicked;
}

bool draw_slider(Internal::UiState& ui, const Theme& theme, std::string_view label, float& value, const Rect& r,
                 const SliderStyle& slider, const ButtonStyle& style) {
    const Pointers::Look look = ui.add_control(Pointers::Kind::Slider, label, style, r);
    const float range = slider.max - slider.min;
    const float old = value;
    if (look.drag) value = slider.min + *look.drag * range;
    if (look.steps) value += float(look.steps) * (slider.step > 0 ? slider.step : range / 20);
    if (look.drag || look.steps) { // a value out of range is not touched before the player does
        if (slider.step > 0) value = slider.min + std::round((value - slider.min) / slider.step) * slider.step;
        value = std::clamp(value, std::min(slider.min, slider.max), std::max(slider.min, slider.max));
    }

    ui.add_box(r, control_color(style, look), style.radius, 0, style.texture);
    float part = range != 0 ? (value - slider.min) / range : 0;
    part = part >= 0 ? std::min(part, 1.0f) : 0;
    if (part > 0)
        ui.add_box({r.min, {r.min.x + r.size().x * part, r.max.y}}, {vec3(theme.accent), theme.accent.a * 0.6f},
                   style.radius, 0);
    char number[32];
    if (slider.step > 0) std::snprintf(number, sizeof number, "%g", std::round(value * 1000) / 1000);
    else std::snprintf(number, sizeof number, "%.0f%%", part * 100);
    const float middle = r.max.x - std::min(r.size().x * 0.35f, 110.0f);
    ui.add_label(label, {r.min + vec2(18, 2), {middle, r.max.y - 2}}, style.text, 0);
    ui.add_label(number, {{middle, r.min.y + 2}, r.max - vec2(18, 2)}, style.text, 1);
    draw_selection(ui, theme, r, style, look.selected);
    return value != old;
}

} // namespace

// ---- at a place of their own

void Ui::text(std::string_view text, const Place& place, const TextStyle& style) {
    const TextStyle s = themed(style, theme);
    impl_->add_text(text, impl_->put(place, impl_->fonts.layout(text, s).size), s);
}
void Ui::image(Texture texture, const Place& place, vec2 size, const ImageStyle& style) {
    draw_image(*impl_, texture, impl_->put(place, size), style);
}
void Ui::box(const Place& place, vec2 size, const BoxStyle& style) {
    const BoxStyle s = themed(style, theme, theme.panel);
    impl_->add_box(impl_->put(place, size), s.color, s.radius, s.border);
}
void Ui::panel(const Place& place, vec2 size, const BoxStyle& style) {
    impl_->pointers.add(Pointers::Kind::Panel, 0, impl_->put(place, size));
    box(place, size, style);
}
void Ui::progress(float part, const Place& place, vec2 size, const BoxStyle& style) {
    draw_progress(*impl_, theme, part, impl_->put(place, size), style);
}
bool Ui::button(std::string_view label, const Place& place, const ButtonStyle& style) {
    const ButtonStyle s = themed(style, theme);
    return draw_button(*impl_, theme, label, impl_->put(place, s.size), s);
}
bool Ui::toggle(std::string_view label, bool& value, const Place& place, const ButtonStyle& style) {
    const ButtonStyle s = themed(style, theme);
    return draw_toggle(*impl_, theme, label, value, impl_->put(place, s.size), s);
}
bool Ui::slider(std::string_view label, float& value, const Place& place, const SliderStyle& style) {
    const ButtonStyle s = themed(style.control, theme);
    return draw_slider(*impl_, theme, label, value, impl_->put(place, s.size), style, s);
}

// ---- in a row or column

void Ui::text(std::string_view text, const TextStyle& style) {
    const TextStyle s = themed(style, theme);
    impl_->add_text(text, impl_->next(impl_->fonts.layout(text, s).size), s);
}
void Ui::image(Texture texture, vec2 size, const ImageStyle& style) {
    draw_image(*impl_, texture, impl_->next(size), style);
}
void Ui::progress(float part, vec2 size, const BoxStyle& style) {
    draw_progress(*impl_, theme, part, impl_->next(size), style);
}
bool Ui::button(std::string_view label, const ButtonStyle& style) {
    const ButtonStyle s = themed(style, theme);
    return draw_button(*impl_, theme, label, impl_->next(s.size), s);
}
bool Ui::toggle(std::string_view label, bool& value, const ButtonStyle& style) {
    const ButtonStyle s = themed(style, theme);
    return draw_toggle(*impl_, theme, label, value, impl_->next(s.size), s);
}
bool Ui::slider(std::string_view label, float& value, const SliderStyle& style) {
    const ButtonStyle s = themed(style.control, theme);
    return draw_slider(*impl_, theme, label, value, impl_->next(s.size), style, s);
}
void Ui::space(float size) { impl_->next(vec2(size)); }

// ---- layouts

void Ui::begin(const Place* place, const LayoutStyle& style, bool row, const vec2* scroll) {
    Impl& ui = *impl_;
    if (place) ui.put(*place, {}); // only checks
    else ui.next({});              // the size follows at the end
    Impl::Layout l{.style = style, .row = row, .padding = style.panel ? theme.padding : 0,
                   .items = ui.items.size(), .areas = ui.pointers.count()};
    if (place) l.place = *place;
    if (!ui.layouts.empty()) l.outer_scroll = ui.layouts.back().scroll;
    l.scroll = l.outer_scroll;
    l.keys = style.keys && (ui.layouts.empty() || ui.layouts.back().keys);
    if (style.panel) ui.add_box({}, theme.panel, theme.radius, 0);
    if (scroll) {
        l.view = *scroll;
        l.scroll = ui.pointers.add(Pointers::Kind::Scroll, hash("scroll"), {}, false, l.outer_scroll).id;
    } else if (style.panel) {
        ui.pointers.add(Pointers::Kind::Panel, 0, {}, false, l.outer_scroll);
    }
    ui.layouts.push_back(std::move(l));
}

void Ui::end() {
    Impl::Layout layout = std::move(impl_->layouts.back());
    impl_->layouts.pop_back();
    impl_->finish(layout, theme);
}

void Ui::Impl::finish(Layout& l, const Theme& theme) {
    const int along = l.row ? 0 : 1, across = 1 - along;
    vec2 content(0);
    for (const Child& c : l.children) {
        content[along] += c.size[along] + (&c == &l.children.front() ? 0 : l.style.gap);
        content[across] = std::max(content[across], c.size[across]);
    }
    const vec2 size = (l.view ? *l.view : content) + vec2(l.padding * 2);
    const Rect view{vec2(l.padding), size - l.padding};
    if (l.view) content[across] = view.size()[across];
    const float offset = l.view ? scroll_to(l, content.y, view.size().y) : 0;

    float at = l.padding - offset;
    for (size_t i = 0; i < l.children.size(); ++i) {
        const Child& c = l.children[i];
        const bool last = i + 1 == l.children.size();
        vec2 position(0);
        position[along] = at;
        position[across] = l.padding + (content[across] - c.size[across]) * float(int(l.style.align)) * 0.5f;
        shift(c.items, last ? items.size() : l.children[i + 1].items, c.areas,
              last ? pointers.count() : l.children[i + 1].areas, position);
        at += c.size[along] + l.style.gap;
    }

    const Rect whole{vec2(0), size};
    if (l.style.panel) {
        items[l.items].center = whole.center() * screen.unit;
        items[l.items].half_size = size * 0.5f * screen.unit;
    }
    if (l.style.panel || l.view) pointers.resize(l.areas, whole);
    if (l.view) {
        // What is selected has a frame, which may stick out a little.
        const Rect shown{view.min - 4.0f, view.max + 4.0f};
        const Rect pixels{shown.min * screen.unit, shown.max * screen.unit};
        for (size_t i = l.items + l.style.panel; i < items.size(); ++i) items[i].clip = overlap(items[i].clip, pixels);
        pointers.clip(l.areas + 1, pointers.count(), shown);
        if (content.y > view.size().y) {
            const float height = view.size().y, bar = std::max(height * height / content.y, 24.0f);
            const float y = view.min.y + (height - bar) * offset / (content.y - height);
            add_box({{view.max.x - 6, y}, {view.max.x, y + bar}}, {vec3(theme.text), 0.4f}, 3, 0);
        }
    }

    if (l.place) {
        shift(l.items, items.size(), l.areas, pointers.count(), place_rect(screen, *l.place, size).min);
    } else {
        layouts.back().children.back().size = size;
    }
}

// How far down the scroll area is now.
float Ui::Impl::scroll_to(const Layout& l, float content, float view) {
    Scroll& s = scrolls[l.scroll];
    s.seen = true;
    const float dragged = pointers.take_scroll(l.scroll);
    if (pointers.scrolling(l.scroll)) {
        if (seconds > 0) s.velocity = glm::mix(s.velocity, -dragged / seconds, 0.4f);
    } else {
        s.offset += s.velocity * seconds;
        s.velocity *= std::exp(-5 * seconds);
        if (std::abs(s.velocity) < 5) s.velocity = 0;
    }
    s.offset -= dragged;

    // Follows the selection when that moves, but does not hold on to it.
    float y = 0;
    for (const Child& c : l.children) {
        const size_t last = &c == &l.children.back() ? pointers.count() : (&c + 1)->areas;
        if (const std::optional<Rect> r = pointers.selected_rect(c.areas, last)) {
            const Rect place{{0, y + r->min.y}, {1, y + r->max.y}};
            if (place.min != s.selected.min || place.max != s.selected.max) {
                s.offset = std::clamp(s.offset, place.max.y - view, place.min.y);
                s.velocity = 0;
            }
            s.selected = place;
        }
        y += c.size.y + l.style.gap;
    }
    const float most = std::max(content - view, 0.0f);
    if (s.offset < 0 || s.offset > most) s.velocity = 0;
    s.offset = std::clamp(s.offset, 0.0f, most);
    return s.offset;
}

void Ui::Impl::shift(size_t first_item, size_t last_item, size_t first_area, size_t last_area, vec2 by) {
    const vec2 pixels = glm::round(by * screen.unit); // or letters would be blurred
    for (size_t i = first_item; i < last_item; ++i) {
        items[i].center += pixels;
        items[i].clip = {items[i].clip.min + pixels, items[i].clip.max + pixels};
    }
    pointers.shift(first_area, last_area, pixels / screen.unit);
}

Rect Ui::Impl::put(const Place& place, vec2 size) const {
    if (!layouts.empty())
        throw std::logic_error("in a row or column, UI cannot have a Place of its own: leave it out");
    return place_rect(screen, place, size);
}

Rect Ui::Impl::next(vec2 size) {
    if (layouts.empty()) throw std::logic_error("UI needs a Place, or has to be in a row or column");
    layouts.back().children.push_back({items.size(), pointers.count(), size});
    return {vec2(0), size};
}

Pointers::Look Ui::Impl::add_control(Pointers::Kind kind, std::string_view label, const ButtonStyle& style,
                                     const Rect& rect) {
    const bool in_layout = !layouts.empty();
    return pointers.add(kind, hash(style.id.empty() ? label : style.id), rect, in_layout && layouts.back().keys,
                        in_layout ? layouts.back().scroll : 0);
}

void Ui::Impl::add_box(const Rect& rect, vec4 color, float radius, float border, Texture texture) {
    items.push_back({.center = rect.center() * screen.unit,
                     .half_size = rect.size() * 0.5f * screen.unit,
                     .color = color,
                     .radius = radius * screen.unit,
                     .border = border * screen.unit,
                     .texture = texture});
}

void Ui::Impl::add_label(std::string_view text, const Rect& rect, TextStyle style, float side) {
    if (text.empty()) return;
    style.align = Align::Center;
    const vec2 needed = fonts.layout(text, style).size, room = glm::max(rect.size(), vec2(1));
    const float smaller = std::min({1.0f, room.x / std::max(needed.x, 1.0f), room.y / std::max(needed.y, 1.0f)});
    style.size *= smaller;
    const vec2 size = fonts.layout(text, style).size;
    const vec2 min = rect.min + (rect.size() - size) * vec2(side, 0.5f);
    add_text(text, {min, min + size}, style);
}

void Ui::Impl::add_text(std::string_view text, const Rect& rect, const TextStyle& style) {
    const TextLayout layout = fonts.layout(text, style);
    const vec2 origin = rect.min;
    const float pixels = style.size * screen.unit;
    if (layout.glyphs.empty() || !(pixels >= 1)) return;
    const float drawn = std::min(pixels, kMaxGlyphPixels);
    GlyphKey key{.font = std::max(style.font.id, 1u), .size = int(std::lround(drawn * 4))};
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

void Ui::Impl::begin_frame(vec2 pixels, const Rect& safe_pixels, float scale, float passed) {
    seconds = passed;
    screen = make_screen(pixels, safe_pixels, scale);
    items.clear();
}

void Ui::Impl::end_frame(const TouchControls& controls, const Input& input) {
    pointers.end_frame();
    std::erase_if(scrolls, [](auto& s) { return !std::exchange(s.second.seen, false); });
    if (!input.touch) return;
    const size_t game_items = items.size();
    // Light on dark, to be seen over any scene.
    const vec4 faint(vec3(controls.color), controls.color.a * 0.5f), dark(vec3(0), controls.color.a * 0.6f);

    for (Side side : {Side::Left, Side::Right}) {
        const bool left = side == Side::Left;
        if (!Internal::of(input).uses(left ? OnScreen::LeftStick : OnScreen::RightStick)) continue;
        const std::optional<vec2> start = pointers.stick_start(side);
        const float radius = controls.stick_size * 0.5f;
        // While nobody holds it, it waits where a thumb is likely to be.
        const vec2 corner(left ? screen.safe.min.x : screen.safe.max.x, screen.safe.max.y);
        const vec2 base = start.value_or(corner + vec2(left ? 1 : -1, -1) * (radius + 50));
        const vec2 thumb = pointers.stick(side, controls) * vec2(radius, -radius);
        auto disc = [&](vec2 center, float r, vec4 color, float border) {
            add_box({center - r, center + r}, color, r, border);
        };
        disc(base, radius, dark, 0);
        disc(base, radius, controls.color, 4);
        disc(base + thumb, radius * 0.45f, start ? controls.color : faint, 0);
    }
    if (Internal::of(input).uses(OnScreen::Button)) {
        const Rect r = on_screen_button_rect(screen, controls);
        const float radius = controls.button_size * 0.5f;
        const bool held = pointers.on_screen_button_held();
        add_box(r, held ? controls.color : dark, radius, 0);
        add_box(r, controls.color, radius, 4);
        if (!controls.button_label.empty() && !fonts.empty()) {
            const TextStyle style{.size = controls.button_size * 0.24f, .color = {vec3(controls.color), 0.9f}};
            add_label(controls.button_label, inset(r, controls.button_size * 0.1f), style, 0.5f);
        }
    }
    std::rotate(items.begin(), items.begin() + long(game_items), items.end());
}

} // namespace mist
