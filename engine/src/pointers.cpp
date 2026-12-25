#include "pointers.h"

#include "internal.h"

#include <algorithm>
#include <cmath>

namespace mist {

// A finger that moves further than this in a scroll area is there to scroll, not to press.
constexpr float kSteady = 12;

Rect overlap(const Rect& a, const Rect& b) {
    const vec2 min = glm::max(a.min, b.min);
    return {min, glm::max(min, glm::min(a.max, b.max))};
}

Screen make_screen(vec2 pixels, const Rect& safe_pixels, float scale) {
    Screen s;
    s.pixels = glm::max(pixels, vec2(1));
    s.unit = std::max(std::min(s.pixels.y / 720, s.pixels.x / 960) * std::max(scale, 0.1f), 0.01f);
    s.size = s.pixels / s.unit;
    s.safe = {glm::clamp(safe_pixels.min, vec2(0), s.pixels) / s.unit,
              glm::clamp(safe_pixels.max, vec2(0), s.pixels) / s.unit};
    if (s.safe.size().x <= 0 || s.safe.size().y <= 0) s.safe = {vec2(0), s.size};
    return s;
}

Rect place_rect(const Screen& screen, const Place& place, vec2 size) {
    const vec2 part = vec2(int(place.anchor) % 3, int(place.anchor) / 3) * 0.5f; // of the way right and down
    const vec2 point = place.pinned ? glm::mix(screen.safe.min, screen.safe.max, part) + place.offset : place.offset;
    const vec2 min = point - size * part;
    return {min, min + size};
}

Rect on_screen_button_rect(const Screen& screen, const TouchControls& controls) {
    return place_rect(screen, {Anchor::BottomRight, controls.button_offset}, vec2(controls.button_size));
}

static Pointer& entry(Input& input, uint64_t id) {
    for (Pointer& p : input.pointers)
        if (p.id == id) return p;
    return input.pointers.emplace_back(Pointer{.id = id});
}

static void place(Pointer& pointer, vec2 position, const Screen& screen) {
    pointer.position = position;
    pointer.pixel = position * screen.unit;
}

const Pointers::Area* Pointers::hit(vec2 position) const {
    for (auto it = shown_.rbegin(); it != shown_.rend(); ++it)
        if (it->rect.contains(position) && it->clip.contains(position)) return &*it;
    return nullptr;
}

const Pointers::Area* Pointers::shown(uint64_t id) const {
    for (const Area& a : shown_)
        if (a.id == id && a.kind != Kind::Panel) return &a;
    return nullptr;
}

const Pointers::Area* Pointers::selected() const {
    const Area* a = shown(selected_);
    return a && a->keys ? a : nullptr;
}

const Pointers::Area* Pointers::first() const {
    const auto it = std::find_if(shown_.begin(), shown_.end(), [](const Area& a) { return a.keys; });
    return it == shown_.end() ? nullptr : &*it;
}

Pointers::Press* Pointers::find(uint64_t id) {
    for (Press& p : presses_)
        if (p.id == id) return &p;
    return nullptr;
}

const Pointers::Press* Pointers::find_owner(Owner owner) const {
    for (const Press& p : presses_)
        if (p.owner == owner) return &p;
    return nullptr;
}

void Pointers::down(uint64_t id, vec2 position, const Screen& screen, const TouchControls& controls, Input& input) {
    cancel(id, input); // in case its end was never reported
    by_keys_ = false;
    Press press{.id = id, .position = position, .owner = Owner::Game, .start = position};
    const Area* area = hit(position);
    if (id) input.touch = true;
    else hide_controls(input);

    if (area) {
        const bool control = area->kind == Kind::Button || area->kind == Kind::Slider;
        press.owner = control ? Owner::Area : Owner::Nobody;
        press.area = area->id;
        press.slider = area->kind == Kind::Slider;
        press.scroll = area->kind == Kind::Scroll ? area->id : area->scroll;
        press.slides = press.slider && !press.scroll;
        if (press.slides) slide(press);
    } else if (id) {
        auto& state = Internal::of(input);
        const vec2 button = on_screen_button_rect(screen, controls).center();
        // Thumbs are not precise: a little beside the button counts too.
        if (state.uses(OnScreen::Button) && glm::distance(position, button) < controls.button_size * 0.65f) {
            press.owner = Owner::OnScreenButton;
            state.on_screen.set(true);
        } else if (position.y > screen.size.y * 0.3f) {
            const Side side = position.x < screen.size.x * 0.5f ? Side::Left : Side::Right;
            if (state.uses(side == Side::Left ? OnScreen::LeftStick : OnScreen::RightStick) && !stick_start(side))
                press.owner = stick_owner(side);
        }
    }
    presses_.push_back(press);
    if (press.owner == Owner::Game) {
        Pointer& p = entry(input, id);
        place(p, position, screen);
        p.down = p.pressed = true;
    }
}

void Pointers::move(uint64_t id, vec2 position, const Screen& screen, Input& input) {
    Press* press = find(id);
    if (press) {
        const vec2 way = position - press->start;
        if (press->scroll && !press->scrolls && !press->slides && glm::length(way) > kSteady) {
            press->slides = press->slider && std::abs(way.x) > std::abs(way.y);
            press->scrolls = !press->slides;
            if (press->scrolls) press->owner = Owner::Nobody;
        }
        if (press->scrolls) scrolls_[press->scroll] += position.y - press->position.y;
        press->position = position;
        if (press->slides) slide(*press);
    }
    if (!id) {
        by_keys_ = false;
        hide_controls(input);
        mouse_ = position;
        mouse_inside_ = true;
    }
    if (!id || (press && press->owner == Owner::Game)) place(entry(input, id), position, screen);
}

void Pointers::up(uint64_t id, Input& input) {
    const Press* press = find(id);
    if (!press) return;
    if (press->owner == Owner::Area && press->slider) {
        slide(*press); // a tap in a scroll area counts too
    } else if (press->owner == Owner::Area) {
        const Area* area = hit(press->position);
        if (area && area->id == press->area) clicks_.push_back(press->area);
    } else if (press->owner == Owner::Game) {
        Pointer& p = entry(input, id);
        p.down = false;
        p.released = true;
    }
    const bool on_screen = press->owner == Owner::OnScreenButton;
    presses_.erase(presses_.begin() + (press - presses_.data()));
    if (on_screen && !on_screen_button_held()) Internal::of(input).on_screen.set(false);
}

void Pointers::cancel(uint64_t id, Input& input) {
    const Press* press = find(id);
    if (!press) return;
    if (press->owner == Owner::Game) {
        if (id) std::erase_if(input.pointers, [&](const Pointer& p) { return p.id == id; });
        else entry(input, id).down = false;
    }
    presses_.erase(presses_.begin() + (press - presses_.data()));
    if (!on_screen_button_held()) Internal::of(input).on_screen.down = false;
}

void Pointers::cancel_all(Input& input) {
    while (!presses_.empty()) cancel(presses_.back().id, input);
}

void Pointers::mouse_left(Input& input) {
    mouse_inside_ = false;
    if (!find(0)) std::erase_if(input.pointers, [](const Pointer& p) { return p.mouse(); });
}

void Pointers::use_keyboard(Input& input) {
    hide_controls(input);
    by_keys_ = true;
}

void Pointers::wheel(float up) {
    const Area* area = mouse_inside_ ? hit(mouse_) : nullptr;
    if (!area) return;
    const uint64_t scroll = area->kind == Kind::Scroll ? area->id : area->scroll;
    if (scroll) scrolls_[scroll] += up;
}

void Pointers::slide(const Press& press) {
    const Area* area = shown(press.area);
    if (!area) return;
    const float width = std::max(area->rect.size().x, 1.0f);
    drags_[press.area] = std::clamp((press.position.x - area->rect.min.x) / width, 0.0f, 1.0f);
}

void Pointers::go(vec2 direction) {
    const Area* from = selected();
    if (!from || !by_keys_) { // the first press only shows what is selected
        by_keys_ = true;
        if (!from) from = first();
        selected_ = from ? from->id : 0;
        return;
    }
    if (from->kind == Kind::Slider && direction.x != 0) {
        steps_[from->id] += direction.x > 0 ? 1 : -1;
        return;
    }
    // The nearest one that way, but rather straight ahead than off to the side. If there is
    // none, the same rule finds the one furthest back, so menus go round.
    const Area* best[2] = {}; // ahead, behind
    float least[2] = {};
    const vec2 side(direction.y, direction.x);
    for (const Area& a : shown_) {
        if (!a.keys || &a == from) continue;
        const float along = glm::dot(a.rect.center() - from->rect.center(), direction);
        if (std::abs(along) < 1) continue;
        const vec2 gap = glm::max(glm::max(a.rect.min - from->rect.max, from->rect.min - a.rect.max), vec2(0));
        const float cost = along + 3 * std::abs(glm::dot(gap, side));
        const int behind = along < 0;
        if (!best[behind] || cost < least[behind]) best[behind] = &a, least[behind] = cost;
    }
    if (const Area* to = best[0] ? best[0] : best[1]) selected_ = to->id;
}

bool Pointers::confirm() {
    if (!first()) return false;
    const Area* area = selected();
    if (!area || !by_keys_) go({0, 1}); // shows the selection
    else if (area->kind == Kind::Button) clicks_.push_back(area->id);
    return true;
}

void Pointers::hold(vec2 direction, float seconds) {
    constexpr float kFirst = 0.4f, kNext = 0.12f;
    if (!first()) { // the player is walking, not choosing: a menu that opens now waits a moment
        held_ = direction;
        held_for_ = 0;
        by_keys_ = by_keys_ || direction != vec2(0);
        return;
    }
    if (direction != held_) {
        held_ = direction;
        held_for_ = 0;
        if (direction != vec2(0)) go(direction);
        return;
    }
    if (direction == vec2(0)) return;
    held_for_ += seconds;
    if (held_for_ < kFirst) return;
    held_for_ -= kNext;
    go(direction);
}

void Pointers::hide_controls(Input& input) {
    input.touch = false;
    for (Press& p : presses_)
        if (p.owner == Owner::LeftStick || p.owner == Owner::RightStick || p.owner == Owner::OnScreenButton)
            p.owner = Owner::Nobody;
    Internal::of(input).on_screen.down = false;
}

void Pointers::apply(Input& input) {
    auto& state = Internal::of(input);
    const bool left = state.uses(OnScreen::LeftStick), right = state.uses(OnScreen::RightStick);
    const bool button = state.uses(OnScreen::Button);
    for (Press& p : presses_)
        if ((p.owner == Owner::LeftStick && !left) || (p.owner == Owner::RightStick && !right) ||
            (p.owner == Owner::OnScreenButton && !button))
            p.owner = Owner::Nobody;
    if (!on_screen_button_held()) state.on_screen.down = false;
}

std::optional<vec2> Pointers::stick_start(Side side) const {
    const Press* press = find_owner(stick_owner(side));
    return press ? std::optional(press->start) : std::nullopt;
}

vec2 Pointers::stick(Side side, const TouchControls& controls) const {
    const Press* press = find_owner(stick_owner(side));
    if (!press || controls.stick_size <= 0) return vec2(0);
    constexpr float kDeadZone = 0.1f;
    const vec2 d = (press->position - press->start) / (controls.stick_size * 0.5f);
    const float length = glm::length(d);
    if (length <= kDeadZone) return vec2(0);
    return vec2(d.x, -d.y) / std::max(length, 1.0f);
}

void Pointers::end_update(Input& input) {
    std::erase_if(input.pointers, [](const Pointer& p) { return !p.mouse() && !p.down; });
    for (Pointer& p : input.pointers) p.pressed = p.released = false;
}

Pointers::Look Pointers::add(Kind kind, uint64_t name, const Rect& rect, bool keys, uint64_t scroll) {
    // Things with the same name are told apart by their order. Panels need none.
    auto taken = [&] {
        return std::any_of(next_.begin(), next_.end(), [&](const Area& a) { return a.id == name; });
    };
    while (kind != Kind::Panel && (!name || taken())) name = name * 31 + 1;
    next_.push_back({kind, name, rect, kNoClip, keys, scroll});

    Look look{.id = name};
    if (const auto it = std::find(clicks_.begin(), clicks_.end(), name); it != clicks_.end()) {
        look.clicked = true;
        clicks_.erase(it); // one a frame: a second tap in the same frame is reported in the next
    }
    if (const auto it = drags_.find(name); it != drags_.end()) look.drag = it->second;
    if (const auto it = steps_.find(name); it != steps_.end()) look.steps = it->second;
    drags_.erase(name);
    steps_.erase(name);
    // By where it was shown: a layout has not yet said where it is now.
    const Area* last = shown(name);
    for (const Press& p : presses_)
        look.pressed = look.pressed || (p.owner == Owner::Area && p.area == name && last &&
                                        (p.slider || last->rect.contains(p.position)));
    const Area* under = mouse_inside_ && !find(0) ? hit(mouse_) : nullptr;
    look.hovered = under && under->id == name;
    look.selected = by_keys_ && keys && selected_ == name;
    return look;
}

void Pointers::shift(size_t from, size_t to, vec2 by) {
    for (size_t i = from; i < to; ++i) {
        Area& a = next_[i];
        a.rect = {a.rect.min + by, a.rect.max + by};
        a.clip = {a.clip.min + by, a.clip.max + by};
    }
}

void Pointers::clip(size_t from, size_t to, const Rect& rect) {
    for (size_t i = from; i < to; ++i) next_[i].clip = overlap(next_[i].clip, rect);
}

std::optional<Rect> Pointers::selected_rect(size_t from, size_t to) const {
    for (size_t i = from; by_keys_ && i < to; ++i)
        if (next_[i].keys && next_[i].id == selected_) return next_[i].rect;
    return {};
}

float Pointers::take_scroll(uint64_t scroll) {
    const auto it = scrolls_.find(scroll);
    if (it == scrolls_.end()) return 0;
    const float by = it->second;
    scrolls_.erase(it);
    return by;
}

bool Pointers::scrolling(uint64_t scroll) const {
    return std::any_of(presses_.begin(), presses_.end(),
                       [&](const Press& p) { return p.scrolls && p.scroll == scroll; });
}

void Pointers::end_frame() {
    const Area* before = selected();
    const std::optional<Rect> spot = before ? std::optional(before->rect) : std::nullopt;
    shown_.swap(next_);
    next_.clear();
    auto gone = [&](uint64_t id) { return !shown(id); };
    std::erase_if(clicks_, gone);
    for (auto* map : {&drags_, &scrolls_}) std::erase_if(*map, [&](const auto& e) { return gone(e.first); });
    std::erase_if(steps_, [&](const auto& e) { return gone(e.first); });
    if (selected()) return;
    // A button whose label has changed is still the same one to the player.
    const Area* next = nullptr;
    for (const Area& a : shown_)
        if (spot && a.keys && a.rect.min == spot->min && a.rect.max == spot->max) next = &a;
    if (!next) next = first();
    selected_ = next ? next->id : 0;
}

} // namespace mist
