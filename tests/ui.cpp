#include "internal.h"

#include "test.h"

#include <cmath>
#include <fstream>
#include <iterator>

using namespace mist;

namespace {

bool near(vec2 a, vec2 b, float tolerance = 0.01f) { return glm::distance(a, b) < tolerance; }

Screen screen(vec2 pixels, float scale = 1) { return make_screen(pixels, {vec2(0), pixels}, scale); }

// Plays the part of the app: events arrive between frames, and a frame runs some updates.
struct Player {
    Ui ui;
    Input input;
    TouchControls controls;
    Pointers& pointers = Internal::of(ui).pointers;
    int updates_with_action = 0;

    Player() {
        std::ifstream in(FONT_FILE, std::ios::binary);
        Internal::of(ui).fonts.load({std::istreambuf_iterator<char>(in), {}}, "DejaVuSans.ttf");
        input.stick("move", {OnScreen::Stick}, {.group = "play"});
        input.action("jump", {Key::Space, OnScreen::Button}, {.group = "play"});
        input.touch = true;
        Internal::of(ui).begin_frame({1280, 720}, {vec2(0), vec2(1280, 720)}, 1);
    }

    void down(uint64_t id, vec2 at) { pointers.down(id, at, Internal::of(ui).screen, controls, input); }
    void move(uint64_t id, vec2 at) { pointers.move(id, at, Internal::of(ui).screen, input); }
    void up(uint64_t id) { pointers.up(id, input); }
    vec2 stick() { return pointers.stick(controls); }

    template <class Draw>
    void frame(int updates, Draw&& draw) {
        Internal::of(ui).begin_frame({1280, 720}, {vec2(0), vec2(1280, 720)}, 1);
        for (int i = 0; i < updates; ++i) {
            pointers.apply(input);
            updates_with_action += input.pressed("jump");
            Internal::of(input).end_update();
            Pointers::end_update(input);
        }
        draw(ui);
        Internal::of(ui).end_frame(controls, input);
    }
};

// A button at 100,100 to 200,150.
struct Clicker {
    int clicks = 0;
    void operator()(Ui& ui) { clicks += ui.button("ok", {{100, 100}, Anchor::TopLeft}, {100, 50}); }
};
constexpr vec2 kOn{150, 125}, kOff{400, 125};
constexpr vec2 kStick{200, 500};

} // namespace

TEST(ui_units_suit_the_window) {
    CHECK(near(screen({1280, 720}).size, {1280, 720}));
    CHECK(near(screen({2392, 1080}).size, {2392 / 1.5f, 720}));
    CHECK(near(screen({720, 1280}).size, {960, 1280 / 0.75f})); // upright: wide enough for a menu
    CHECK(near(screen({1280, 720}, 2).size, {640, 360}));
    CHECK(screen({0, 0}).size.x > 0);
}

TEST(places_are_pinned_to_the_safe_area) {
    // A cutout of 90 pixels on the left and a bar of 30 below, at 1.5 pixels a unit.
    const Screen s = make_screen({2400, 1080}, {{90, 0}, {2400, 1050}}, 1);
    const vec2 size(100, 40);
    CHECK(near(place_rect(s, Anchor::TopLeft, size).min, {60, 0}));
    CHECK(near(place_rect(s, Anchor::BottomLeft, size).min, {60, 660}));
    CHECK(near(place_rect(s, {Anchor::BottomRight, {-10, -20}}, size).max, {1590, 680}));
    CHECK(near(place_rect(s, Anchor::Top, size).center(), {830, 20}));
    CHECK(near(place_rect(s, Anchor::Center, size).center(), {830, 350}));
    CHECK(near(place_rect(s, {{500, 300}, Anchor::Bottom}, size).max, {550, 300})); // a point is where it is
    // Nonsense from the system is ignored.
    CHECK(near(make_screen({100, 100}, {{90, 0}, {10, 100}}, 1).safe.min, {0, 0}));
}

TEST(finds_world_points_on_the_screen) {
    Camera camera;
    camera.target = {3, 1, -2};
    camera.yaw = 0.7f;
    const vec2 size(1280, 720);
    CHECK(near(*camera.to_screen(camera.target, size), size / 2.0f));
    CHECK(camera.to_screen(camera.target + vec3(0, 1, 0), size)->y < 360); // up is up
    const vec3 right(std::cos(camera.yaw), 0, -std::sin(camera.yaw));
    CHECK(camera.to_screen(camera.target + right, size)->x > 640);
    CHECK(camera.to_screen(camera.target + right * 100.0f, size)->x > 1280); // off the screen, but in front
    const vec3 eye = camera.target - camera.forward() * camera.distance;
    CHECK(!camera.to_screen(eye, size));
    CHECK(!camera.to_screen(eye - camera.forward() * 5.0f + right, size));
}

TEST(tap_counts_once_whatever_the_updates) {
    for (const int updates : {0, 1, 3}) {
        Player p;
        Clicker button;
        p.frame(1, button);
        p.down(1, kOn);
        p.up(1); // within one frame
        for (int i = 0; i < 4; ++i) p.frame(updates, button);
        CHECK(button.clicks == 1);

        p.down(1, kOn);
        for (int i = 0; i < 4; ++i) p.frame(updates, button);
        CHECK(button.clicks == 1); // not until it is let go
        p.up(1);
        for (int i = 0; i < 4; ++i) p.frame(updates, button);
        CHECK(button.clicks == 2);
        p.frame(1, button);
        CHECK(p.updates_with_action == 0 && p.input.pointers.empty());
    }
}

TEST(quick_taps_all_count) {
    Player p;
    Clicker button;
    p.frame(1, button);
    for (int i = 0; i < 3; ++i) {
        p.down(1, kOn);
        p.up(1);
    }
    for (int i = 0; i < 5; ++i) p.frame(0, button);
    CHECK(button.clicks == 3);
}

TEST(sliding_off_a_button_cancels) {
    Player p;
    Clicker button;
    p.frame(1, button);
    p.down(1, kOn);
    p.frame(1, button);
    p.move(1, kStick); // onto the area of the stick, which must not take over
    p.frame(1, button);
    CHECK(p.stick() == vec2(0) && p.input.pointers.empty());
    p.up(1);
    p.frame(1, button);
    CHECK(button.clicks == 0);

    p.down(1, kOn);
    p.move(1, kOff);
    p.move(1, kOn); // and back again
    p.up(1);
    p.frame(1, button);
    CHECK(button.clicks == 1);

    p.down(1, kOff); // sliding onto it does nothing
    p.move(1, kOn);
    p.up(1);
    p.frame(1, button);
    CHECK(button.clicks == 1);
}

TEST(cancelled_touches_do_not_click) {
    Player p;
    Clicker button;
    p.frame(1, button);
    p.down(1, kOn);
    p.pointers.cancel(1, p.input);
    p.up(1);
    p.frame(1, button);
    CHECK(button.clicks == 0);
}

TEST(clicks_do_not_outlive_their_button) {
    Player p;
    Clicker button;
    p.frame(1, button);
    p.down(1, kOn);
    p.up(1);
    p.frame(1, [](Ui&) {}); // gone just then
    p.frame(1, button);
    p.frame(1, button);
    CHECK(button.clicks == 0);
    // Appearing under a finger that is already down does not make it pressed.
    p.frame(1, [](Ui&) {});
    p.down(1, kOn);
    p.frame(1, button);
    p.up(1);
    p.frame(1, button);
    CHECK(button.clicks == 0);
}

TEST(buttons_with_the_same_label_are_separate) {
    Player p;
    int first = 0, second = 0;
    auto draw = [&](Ui& ui) {
        first += ui.button("buy", {{100, 100}, Anchor::TopLeft}, {100, 50});
        second += ui.button("buy", {{100, 200}, Anchor::TopLeft}, {100, 50});
    };
    p.frame(1, draw);
    p.down(1, {150, 225});
    p.up(1);
    p.frame(1, draw);
    CHECK(first == 0 && second == 1);
}

TEST(the_topmost_button_or_panel_takes_the_touch) {
    Player p;
    Clicker under;
    int over = 0;
    auto draw = [&](Ui& ui) {
        under(ui);
        ui.panel({{90, 90}, Anchor::TopLeft}, {70, 200});
        over += ui.button("over", {{90, 90}, Anchor::TopLeft}, {40, 40});
    };
    p.frame(1, draw);
    p.down(1, {110, 110}); // all three
    p.up(1);
    p.down(1, {150, 125}); // the panel over the button
    p.up(1);
    p.frame(1, draw);
    p.down(1, {180, 125}); // only the button
    p.up(1);
    p.frame(1, draw);
    CHECK(over == 1 && under.clicks == 1 && p.input.pointers.empty());
}

TEST(two_fingers_on_the_stick_and_the_action_button) {
    Player p;
    auto draw = [](Ui&) {};
    p.frame(1, draw);
    const vec2 action = on_screen_button_rect(Internal::of(p.ui).screen, p.controls).center();
    p.down(1, kStick);
    CHECK(p.stick() == vec2(0));
    p.move(1, kStick + vec2(0, -42.5f)); // half way up
    CHECK(near(p.stick(), {0, 0.5f}));
    p.down(2, action);
    p.move(1, kStick + vec2(500, 0));
    CHECK(near(p.stick(), {1, 0})); // never more than 1
    p.frame(0, draw);
    CHECK(p.updates_with_action == 0);
    p.frame(3, draw);
    p.frame(2, draw);
    CHECK(p.updates_with_action == 1); // once per tap, however long it is held
    p.up(2);
    CHECK(near(p.stick(), {1, 0}));
    p.down(3, {300, 600}); // a second thumb does not take the stick
    CHECK(near(p.stick(), {1, 0}) && p.input.pointers.size() == 1);
    p.up(1);
    CHECK(p.stick() == vec2(0) && p.input.pointers.size() == 1);
}

TEST(small_movements_of_the_thumb_are_ignored) {
    Player p;
    p.down(1, kStick);
    p.move(1, kStick + vec2(5, 5));
    CHECK(p.stick() == vec2(0));
}

TEST(nothing_stays_held_when_input_is_taken_away) {
    Player p;
    Clicker button;
    p.frame(1, button);
    p.down(1, kStick);
    p.move(1, kStick + vec2(80, 0));
    p.down(2, kOn);
    p.down(3, {700, 300});
    CHECK(p.input.pointers.size() == 1 && p.input.pointers[0].down);
    p.pointers.cancel_all(p.input);
    CHECK(p.stick() == vec2(0) && p.input.pointers.empty());
    // The fingers are still there, and lift later.
    p.move(1, kStick + vec2(90, 0));
    p.up(1);
    p.up(2);
    p.up(3);
    p.frame(1, button);
    CHECK(p.stick() == vec2(0) && button.clicks == 0 && p.input.pointers.empty());
    p.down(1, kStick); // and work again
    p.move(1, kStick + vec2(80, 0));
    CHECK(p.stick().x > 0.9f);
}

TEST(turning_the_controls_off_lets_go) {
    Player p;
    p.down(1, kStick);
    p.move(1, kStick + vec2(80, 0));
    p.input.enable("play", false);
    p.frame(1, [](Ui&) {});
    CHECK(p.stick() == vec2(0));
    p.input.enable("play", true);
    CHECK(p.stick() == vec2(0)); // the thumb must be put down again
    p.up(1);
    p.input.enable("play", false);
    p.down(1, on_screen_button_rect(Internal::of(p.ui).screen, p.controls).center());
    CHECK(!p.input.pressed("jump") && p.input.pointers.size() == 1); // now it is the game's
}

TEST(controls_show_for_touch_only) {
    Player p;
    auto draw = [](Ui&) {};
    auto shown = [&] {
        p.frame(1, draw);
        return !Internal::of(p.ui).items.empty();
    };
    CHECK(shown());
    p.down(1, kStick);
    p.move(1, kStick + vec2(80, 0));
    p.pointers.use_keyboard(p.input);
    CHECK(!shown() && p.stick() == vec2(0));
    p.up(1);
    p.down(1, {800, 100});
    CHECK(shown());
    p.move(0, {10, 10}); // the mouse
    CHECK(!shown());
}

TEST(games_see_the_other_pointers) {
    Player p;
    Clicker button;
    p.frame(1, button);
    p.down(7, {700, 200});
    p.up(7); // a tap between two updates
    p.frame(0, button);
    CHECK(p.input.pointers.size() == 1);
    const Pointer& tap = p.input.pointers.at(0);
    CHECK(tap.id == 7 && tap.pressed && tap.released && !tap.down && near(tap.position, {700, 200}));
    p.frame(1, button);
    CHECK(p.input.pointers.empty());

    p.move(0, kOn);
    p.down(0, kOn); // a click on the button moves the mouse, but presses nothing for the game
    CHECK(p.input.pointers.size() == 1 && !p.input.pointers[0].down && !p.input.pointers[0].pressed);
    p.up(0);
    p.down(0, kOff);
    CHECK(p.input.pointers[0].down && p.input.pointers[0].pressed && !p.input.pressed("jump")); // no jump, no stick
    p.frame(1, button);
    CHECK(p.input.pointers[0].down && !p.input.pointers[0].pressed);
    CHECK(button.clicks == 1);
}

TEST(buttons_look_hovered_and_pressed) {
    Player p;
    Clicker button;
    auto color = [&] {
        p.frame(1, button);
        return Internal::of(p.ui).items.at(0).color;
    };
    p.input.touch = false;
    color();
    const vec4 normal = color();
    p.move(0, kOn);
    const vec4 hovered = color();
    p.down(0, kOn);
    const vec4 pressed = color();
    p.move(0, kOff);
    CHECK(hovered.g > normal.g && pressed.g < normal.g && color() == normal);
    p.up(0);
    p.pointers.mouse_left(p.input);
    CHECK(color() == normal && p.input.pointers.empty());
}

TEST(text_lands_on_whole_pixels_at_the_size_it_is_shown) {
    Player p;
    auto& ui = Internal::of(p.ui);
    ui.begin_frame({2392, 1080}, {vec2(0), vec2(2392, 1080)}, 1);
    p.ui.text("Hi there", {Anchor::Center, {0.3f, 0.7f}}, {.size = 20, .outline = 2});
    CHECK(ui.items.size() == 14); // 7 letters, and their outlines first
    for (size_t i = 0; i < ui.items.size(); ++i) {
        const OverlayItem& item = ui.items[i];
        CHECK(item.center == glm::round(item.center) && item.glyph.size == 30 * 4 && item.half_size == vec2(1));
        CHECK((item.glyph.outline > 0) == (i < 7));
    }
}
