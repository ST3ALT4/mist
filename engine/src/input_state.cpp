#include "input_state.h"

#include <algorithm>
#include <stdexcept>

namespace mist {

namespace {

constexpr float kDeadZone = 0.2f; // worn sticks do not rest at zero

vec2 without_dead_zone(vec2 v) {
    const float length = glm::length(v);
    if (!(length > kDeadZone)) return vec2(0);
    return v / length * std::min((length - kDeadZone) / (1 - kDeadZone), 1.0f);
}

template <class Map>
std::string names(const Map& map) {
    std::string list;
    for (const auto& entry : map) {
        if (!list.empty()) list += ", ";
        if constexpr (requires { entry.first; }) list += entry.first;
        else list += entry;
    }
    return list.empty() ? "none" : list;
}

template <class Map>
auto& find(Map& map, std::string_view name, const char* what) {
    const auto found = map.find(name);
    if (found == map.end())
        throw std::logic_error(std::string("the game has no ") + what + " called '" + std::string(name) +
                               "'; there is: " + names(map));
    return *found;
}

bool is_stick(Pad p) { return p >= Pad::LeftStick; }

} // namespace

// ---- state

bool Input::Impl::set_pad_button(uint32_t gamepad, Pad button, bool down) {
    const size_t i = size_t(button);
    bool& own = gamepads[gamepad].down[i];
    const bool news = down && !own;
    own = down;
    pad[i].set(std::any_of(gamepads.begin(), gamepads.end(), [&](const auto& g) { return g.second.down[i]; }));
    return news;
}

bool Input::Impl::set_pad_stick(uint32_t gamepad, Pad stick, vec2 value) {
    gamepads[gamepad].sticks[stick == Pad::RightStick] = value;
    return without_dead_zone(value) != vec2(0);
}

void Input::Impl::remove_gamepad(uint32_t gamepad) {
    gamepads.erase(gamepad);
    for (size_t i = 0; i < pad.size(); ++i)
        if (std::none_of(gamepads.begin(), gamepads.end(), [&](const auto& g) { return g.second.down[i]; }))
            pad[i].down = false;
}

vec2 Input::Impl::pad_stick(Pad stick) const {
    if (stick == Pad::Dpad) {
        auto held = [&](Pad p) { return float(pad[size_t(p)].down); };
        return {held(Pad::Right) - held(Pad::Left), held(Pad::Up) - held(Pad::Down)};
    }
    vec2 most(0);
    for (const auto& [id, g] : gamepads) {
        const vec2 v = without_dead_zone(g.sticks[stick == Pad::RightStick]);
        if (glm::length(v) > glm::length(most)) most = v;
    }
    return most;
}

const Input::Impl::Button& Input::Impl::button(const ButtonInput& input) const {
    if (const Key* key = std::get_if<Key>(&input)) return keys[size_t(*key)];
    if (const Pad* p = std::get_if<Pad>(&input)) return pad[size_t(*p)];
    return on_screen;
}

bool Input::Impl::any(std::string_view action, bool Button::* what) const {
    const auto& named = find(actions, action, "action").second;
    return !off.contains(named.group) && std::any_of(named.inputs.begin(), named.inputs.end(),
                                                     [&](const ButtonInput& b) { return button(b).*what; });
}

bool Input::Impl::uses(OnScreen control) const {
    auto in = [&](const auto& map) {
        return std::any_of(map.begin(), map.end(), [&](const auto& entry) {
            const auto& list = entry.second.inputs;
            return !off.contains(entry.second.group) && std::any_of(list.begin(), list.end(), [&](const auto& i) {
                const OnScreen* c = std::get_if<OnScreen>(&i);
                return c && *c == control;
            });
        });
    };
    return control == OnScreen::Button ? in(actions) : in(sticks);
}

void Input::Impl::end_update() {
    auto settle = [](Button& b) { b.pressed = b.released = false; };
    std::for_each(keys.begin(), keys.end(), settle);
    std::for_each(pad.begin(), pad.end(), settle);
    settle(on_screen);
}

void Input::Impl::drop_all() {
    keys.fill({});
    pad.fill({});
    for (auto& [id, g] : gamepads) g = {};
    on_screen = {};
    on_screen_sticks = {};
}

// ---- the game's side

Input::Input() : impl_(std::make_unique<Impl>()) {}
Input::~Input() = default;

void Input::stick(const std::string& name, std::vector<StickInput> inputs, const InputOptions& options) {
    for (const StickInput& i : inputs) {
        const Pad* pad = std::get_if<Pad>(&i);
        const OnScreen* control = std::get_if<OnScreen>(&i);
        if ((pad && !is_stick(*pad)) || (control && *control == OnScreen::Button))
            throw std::logic_error("the stick '" + name + "' cannot be a button");
    }
    impl_->sticks[name] = {std::move(inputs), options.group};
    if (!options.group.empty()) impl_->groups.insert(options.group);
}

void Input::action(const std::string& name, std::vector<ButtonInput> inputs, const InputOptions& options) {
    for (const ButtonInput& i : inputs) {
        const Pad* pad = std::get_if<Pad>(&i);
        const OnScreen* control = std::get_if<OnScreen>(&i);
        if ((pad && is_stick(*pad)) || (control && *control != OnScreen::Button))
            throw std::logic_error("the action '" + name + "' cannot be a stick");
    }
    impl_->actions[name] = {std::move(inputs), options.group};
    if (!options.group.empty()) impl_->groups.insert(options.group);
}

vec2 Input::stick(std::string_view name) const {
    const auto& named = find(impl_->sticks, name, "stick").second;
    vec2 sum(0);
    if (impl_->off.contains(named.group)) return sum;
    for (const StickInput& i : named.inputs) {
        if (const Keys* k = std::get_if<Keys>(&i)) {
            sum += vec2(float(down(k->right)) - float(down(k->left)), float(down(k->up)) - float(down(k->down)));
        } else if (const Pad* p = std::get_if<Pad>(&i)) {
            sum += impl_->pad_stick(*p);
        } else {
            sum += impl_->on_screen_sticks[std::get<OnScreen>(i) == OnScreen::RightStick];
        }
    }
    return sum / std::max(glm::length(sum), 1.0f);
}

bool Input::down(std::string_view action) const { return impl_->any(action, &Impl::Button::down); }
bool Input::pressed(std::string_view action) const { return impl_->any(action, &Impl::Button::pressed); }
bool Input::released(std::string_view action) const { return impl_->any(action, &Impl::Button::released); }

void Input::enable(std::string_view group, bool on) {
    const std::string& name = find(impl_->groups, group, "input group");
    if (on) impl_->off.erase(name);
    else impl_->off.insert(name);
}

bool Input::down(Key key) const { return impl_->keys[size_t(key)].down; }
bool Input::pressed(Key key) const { return impl_->keys[size_t(key)].pressed; }
bool Input::released(Key key) const { return impl_->keys[size_t(key)].released; }

} // namespace mist
