#include "pointers.h"

#include "internal.h"

#include <algorithm>

namespace mist {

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
        if (it->rect.contains(position)) return &*it;
    return nullptr;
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
    Press press{id, position, Owner::Game, 0};
    const Area* area = hit(position);
    if (id) input.touch = true;
    else hide_controls(input);

    if (area) {
        press.owner = area->button ? Owner::Button : Owner::Nobody;
        press.button = area->button;
    } else if (id) {
        auto& state = Internal::of(input);
        const vec2 button = on_screen_button_rect(screen, controls).center();
        // Thumbs are not precise: a little beside the button counts too.
        if (state.uses(OnScreen::Button) && glm::distance(position, button) < controls.button_size * 0.65f) {
            press.owner = Owner::OnScreenButton;
            state.on_screen.set(true);
        } else if (state.uses(OnScreen::Stick) && !stick_held() && position.x < screen.size.x * 0.5f &&
                   position.y > screen.size.y * 0.3f) {
            press.owner = Owner::Stick;
            stick_start_ = position;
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
    if (press) press->position = position;
    if (!id) {
        hide_controls(input);
        mouse_ = position;
        mouse_inside_ = true;
    }
    if (!id || (press && press->owner == Owner::Game)) place(entry(input, id), position, screen);
}

void Pointers::up(uint64_t id, Input& input) {
    const Press* press = find(id);
    if (!press) return;
    if (press->owner == Owner::Button) {
        const Area* area = hit(press->position);
        if (area && area->button == press->button) clicks_.push_back(press->button);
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

void Pointers::use_keyboard(Input& input) { hide_controls(input); }

void Pointers::hide_controls(Input& input) {
    input.touch = false;
    for (Press& p : presses_)
        if (p.owner == Owner::Stick || p.owner == Owner::OnScreenButton) p.owner = Owner::Nobody;
    Internal::of(input).on_screen.down = false;
}

void Pointers::apply(Input& input) {
    auto& state = Internal::of(input);
    const bool stick = state.uses(OnScreen::Stick), button = state.uses(OnScreen::Button);
    for (Press& p : presses_)
        if ((p.owner == Owner::Stick && !stick) || (p.owner == Owner::OnScreenButton && !button))
            p.owner = Owner::Nobody;
    if (!on_screen_button_held()) state.on_screen.down = false;
}

vec2 Pointers::stick(const TouchControls& controls) const {
    const Press* press = find_owner(Owner::Stick);
    if (!press || controls.stick_size <= 0) return vec2(0);
    constexpr float kDeadZone = 0.1f;
    const vec2 d = (press->position - stick_start_) / (controls.stick_size * 0.5f);
    const float length = glm::length(d);
    if (length <= kDeadZone) return vec2(0);
    return vec2(d.x, -d.y) / std::max(length, 1.0f);
}

void Pointers::end_update(Input& input) {
    std::erase_if(input.pointers, [](const Pointer& p) { return !p.mouse() && !p.down; });
    for (Pointer& p : input.pointers) p.pressed = p.released = false;
}

Pointers::Look Pointers::add_button(uint64_t name, const Rect& rect) {
    // Buttons with the same name are told apart by their order. 0 means a panel.
    auto taken = [&] {
        return std::any_of(next_.begin(), next_.end(), [&](const Area& a) { return a.button == name; });
    };
    while (!name || taken()) name = name * 31 + 1;
    next_.push_back({name, rect});

    Look look{};
    if (const auto it = std::find(clicks_.begin(), clicks_.end(), name); it != clicks_.end()) {
        look.clicked = true;
        clicks_.erase(it); // one a frame: a second tap in the same frame is reported in the next
    }
    for (const Press& p : presses_)
        look.pressed = look.pressed || (p.owner == Owner::Button && p.button == name && rect.contains(p.position));
    const Area* under = mouse_inside_ && !find(0) ? hit(mouse_) : nullptr;
    look.hovered = under && under->button == name;
    return look;
}

void Pointers::end_frame() {
    shown_.swap(next_);
    next_.clear();
    std::erase_if(clicks_, [&](uint64_t name) {
        return std::none_of(shown_.begin(), shown_.end(), [&](const Area& a) { return a.button == name; });
    });
}

} // namespace mist
