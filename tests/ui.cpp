#include "internal.h"

#include "test.h"

#include <cmath>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>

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
        input.stick("move", {OnScreen::LeftStick}, {.group = "play"});
        input.action("jump", {Key::Space, OnScreen::Button}, {.group = "play"});
        input.touch = true;
        Internal::of(ui).begin_frame({1280, 720}, {vec2(0), vec2(1280, 720)}, 1);
    }

    void down(uint64_t id, vec2 at) { pointers.down(id, at, Internal::of(ui).screen, controls, input); }
    void move(uint64_t id, vec2 at) { pointers.move(id, at, Internal::of(ui).screen, input); }
    void up(uint64_t id) { pointers.up(id, input); }
    vec2 stick() { return pointers.stick(Side::Left, controls); }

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
    void operator()(Ui& ui) { clicks += ui.button("ok", {{100, 100}, Anchor::TopLeft}, {.size = {100, 50}}); }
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
        first += ui.button("buy", {{100, 100}, Anchor::TopLeft}, {.size = {100, 50}});
        second += ui.button("buy", {{100, 200}, Anchor::TopLeft}, {.size = {100, 50}});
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
        over += ui.button("over", {{90, 90}, Anchor::TopLeft}, {.size = {40, 40}});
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

TEST(two_thumbs_on_two_sticks) {
    Player p;
    auto right = [&] { return p.pointers.stick(Side::Right, p.controls); };
    p.down(1, {900, 500}); // the game has no right stick yet
    CHECK(right() == vec2(0) && p.input.pointers.size() == 1);
    p.up(1);
    p.input.stick("aim", {OnScreen::RightStick}, {.group = "play"});
    p.down(1, {900, 500});
    p.down(2, {200, 500});
    p.move(1, {985, 500});
    p.move(2, {200, 415});
    CHECK(near(right(), {1, 0}) && near(p.stick(), {0, 1}));
    p.up(2);
    CHECK(near(right(), {1, 0}) && p.stick() == vec2(0));
    const vec2 button = on_screen_button_rect(Internal::of(p.ui).screen, p.controls).center();
    p.down(3, button); // goes before the stick
    CHECK(p.input.pressed("jump"));
    p.input.enable("play", false);
    p.pointers.apply(p.input);
    CHECK(right() == vec2(0));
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

// ---- rows, columns, and what goes in them

namespace {

struct Drawn {
    const std::vector<OverlayItem>& items;
    explicit Drawn(Player& p) : items(Internal::of(p.ui).items) {}
    Rect rect(size_t i) const { return {items.at(i).center - items.at(i).half_size, items.at(i).center + items.at(i).half_size}; }
};

template <class F>
bool refused(F&& f) {
    try {
        f();
    } catch (const std::logic_error&) {
        return true;
    }
    return false;
}

// Three buttons in a column in the middle, with a slider and a toggle.
struct Menu {
    std::string last;
    float volume = 0.5f;
    bool on = false;
    bool keys = true;
    void operator()(Ui& ui) {
        ui.column({Anchor::Center}, {.gap = 10, .keys = keys}, [&] {
            for (const char* name : {"one", "two", "three"})
                if (ui.button(name, {.size = {200, 50}})) last = name;
            ui.slider("volume", volume, {.control = {.size = {200, 50}}});
            ui.toggle("on", on, {.size = {200, 50}});
        });
    }
};
constexpr vec2 kUp{0, -1}, kDown{0, 1}, kLeft{-1, 0}, kRight{1, 0};

} // namespace

TEST(columns_and_rows_place_what_is_in_them) {
    Player p;
    p.frame(1, [](Ui& ui) {
        ui.column({Anchor::Center}, {.gap = 10}, [&] {
            ui.image({}, {100, 50});
            ui.row({.gap = 20, .align = Align::Left}, [&] {
                ui.image({}, {30, 30});
                ui.image({}, {50, 60});
            });
            ui.space(40);
            ui.image({}, {200, 10});
        });
    });
    const Drawn d(p);
    CHECK(d.items.size() >= 4); // then the touch controls, under them
    const size_t n = d.items.size() - 4;
    // 200 wide, and 50 + 60 + 40 + 10 + 3 gaps = 190 high.
    CHECK(near(d.rect(n).min, {590, 265}) && near(d.rect(n).max, {690, 315}));
    CHECK(near(d.rect(n + 1).min, {590, 325}) && near(d.rect(n + 2).min, {640, 325}));
    CHECK(near(d.rect(n + 3).min, {540, 445}) && near(d.rect(n + 3).max, {740, 455}));
}

TEST(panels_go_behind_and_keep_touches) {
    Player p;
    int clicks = 0;
    auto draw = [&](Ui& ui) {
        ui.row({Anchor::TopLeft, {500, 20}}, {.panel = true, .align = Align::Right}, [&] {
            clicks += ui.button("a", {.size = {100, 50}});
            ui.image({}, {10, 100});
        });
    };
    p.input.touch = false;
    p.frame(1, draw);
    const Drawn d(p);
    CHECK(near(d.rect(0).min, {500, 20}) && near(d.rect(0).max, {500 + 56 + 122, 20 + 56 + 100}));
    CHECK(near(d.rect(1).min, {528, 98})); // at the bottom
    p.down(1, {505, 25});
    CHECK(p.input.pointers.empty());
    p.up(1);
    p.down(1, {530, 100});
    p.up(1);
    p.frame(1, draw);
    CHECK(clicks == 1);
    p.down(1, {400, 25});
    CHECK(p.input.pointers.size() == 1);
}

TEST(places_belong_outside_of_layouts) {
    Player p;
    CHECK(refused([&] { p.ui.text("a"); }));
    CHECK(refused([&] { p.ui.row({.gap = 1}, [] {}); }));
    Player q;
    CHECK(refused([&] { q.ui.column({Anchor::Center}, {}, [&] { q.ui.text("a", {Anchor::Center}); }); }));
    Player r;
    r.frame(1, [](Ui& ui) { ui.column({Anchor::Center}, {.panel = true}, [] {}); }); // empty is fine
}

TEST(keys_choose_in_menus) {
    Player p;
    Menu menu;
    p.frame(1, menu);
    p.pointers.confirm(); // only shows what is selected
    p.frame(1, menu);
    CHECK(menu.last.empty());
    p.pointers.confirm();
    p.frame(1, menu);
    CHECK(menu.last == "one");
    p.pointers.go(kDown);
    p.pointers.confirm();
    p.frame(1, menu);
    CHECK(menu.last == "two");
    p.pointers.go(kUp);
    p.pointers.go(kUp); // round to the toggle at the end
    p.pointers.confirm();
    p.frame(1, menu);
    CHECK(menu.on);
    p.pointers.go(kUp); // the slider
    p.pointers.go(kRight);
    p.pointers.go(kRight);
    p.frame(1, menu);
    CHECK(near(vec2(menu.volume), vec2(0.6f)));
    for (int i = 0; i < 30; ++i) p.pointers.go(kLeft);
    p.frame(1, menu);
    CHECK(menu.volume == 0);
    p.pointers.go(kDown);
    p.pointers.go(kDown); // and round to the first
    p.pointers.confirm();
    p.frame(1, menu);
    CHECK(menu.last == "one");
}

TEST(keys_stay_out_of_what_is_no_menu) {
    Player p;
    Menu menu;
    menu.keys = false;
    Clicker placed;
    auto draw = [&](Ui& ui) { menu(ui), placed(ui); };
    p.frame(1, draw);
    for (int i = 0; i < 4; ++i) {
        p.pointers.go(kDown);
        p.pointers.confirm();
        p.frame(1, draw);
    }
    CHECK(menu.last.empty() && placed.clicks == 0 && !menu.on);
}

TEST(a_button_with_a_new_label_stays_selected) {
    Player p;
    bool day = false;
    int clicks = 0;
    auto draw = [&](Ui& ui) {
        ui.column({Anchor::Center}, {}, [&] {
            ui.button("first");
            if (ui.button(day ? "make it night" : "make it day")) day = !day, ++clicks;
        });
    };
    p.pointers.use_keyboard(p.input); // the menu was opened with a key: it shows what is selected at once
    p.frame(1, draw);
    p.pointers.go(kDown);
    for (int i = 0; i < 3; ++i) {
        p.pointers.confirm();
        p.frame(1, draw);
        p.frame(1, draw);
    }
    CHECK(clicks == 3);
}

TEST(held_directions_repeat) {
    Player p;
    Menu menu;
    auto chosen = [&] {
        p.pointers.confirm();
        p.frame(1, menu);
        return menu.last;
    };
    p.pointers.hold(kDown, 0.016f); // walking when the menu opens
    p.frame(1, menu);
    for (int i = 0; i < 10; ++i) p.pointers.hold(kDown, 0.016f);
    CHECK(chosen() == "one");
    p.pointers.hold({}, 0.016f);
    p.pointers.hold(kDown, 0.016f);
    CHECK(chosen() == "two");
    p.pointers.hold(kDown, 0.3f);
    CHECK(chosen() == "two");
    p.pointers.hold(kDown, 0.15f);
    CHECK(chosen() == "three");
}

TEST(sliders_follow_the_finger) {
    Player p;
    float value = 7, fine = 0.2f;
    int changes = 0;
    auto draw = [&](Ui& ui) {
        changes += ui.slider("a", value, {{100, 100}, Anchor::TopLeft}, {.min = 1, .max = 5, .step = 1, .control = {.size = {200, 50}}});
        ui.slider("b", fine, {{100, 200}, Anchor::TopLeft}, {.control = {.size = {200, 50}}});
    };
    p.frame(1, draw);
    CHECK(value == 7 && changes == 0); // out of range, but the game's own business
    p.down(1, {205, 125});
    p.up(1);
    p.frame(1, draw);
    CHECK(value == 3 && changes == 1);
    p.down(1, {150, 225});
    p.move(1, {250, 600}); // far below, still held
    p.frame(1, draw);
    CHECK(near(vec2(fine), vec2(0.75f)) && value == 3);
    p.move(1, {900, 600});
    p.frame(1, draw);
    CHECK(fine == 1 && p.input.pointers.empty());
}

namespace {

// Ten buttons of 50 with gaps of 10, in a window 200 high from 100 to 300.
struct List {
    int clicked = -1;
    float volume = 0;
    void operator()(Ui& ui) {
        ui.scroll({{100, 100}, Anchor::TopLeft}, {220, 200}, {.gap = 10}, [&] {
            for (int i = 0; i < 9; ++i)
                if (ui.button(std::to_string(i), {.size = {200, 50}})) clicked = i;
            ui.slider("volume", volume, {.control = {.size = {200, 50}}});
        });
    }
};

} // namespace

TEST(lists_scroll_and_do_not_click) {
    Player p;
    List list;
    p.frame(1, list);
    p.down(1, {200, 185}); // on button 1
    p.move(1, {200, 180});
    p.frame(1, list);
    p.up(1);
    p.frame(1, list);
    CHECK(list.clicked == 1); // hardly moved: a tap
    list.clicked = -1;
    p.down(1, {200, 185});
    p.move(1, {200, 125}); // up by one button
    p.frame(1, list);
    for (int i = 0; i < 5; ++i) p.frame(1, list); // held still
    p.up(1);
    p.frame(1, list);
    CHECK(list.clicked == -1);
    p.down(1, {200, 125});
    p.up(1);
    p.frame(1, list);
    CHECK(list.clicked == 1);

    // What is scrolled out of sight cannot be touched.
    p.down(1, {200, 330});
    p.up(1);
    list.clicked = -1;
    p.frame(1, list);
    CHECK(list.clicked == -1);
}

TEST(lists_end) {
    Player p;
    List list;
    p.frame(1, list);
    p.move(0, {200, 200});
    p.pointers.wheel(500); // beyond the top
    p.frame(1, list);
    p.frame(1, list);
    p.down(0, {200, 125});
    p.up(0);
    p.frame(1, list);
    CHECK(list.clicked == 0);
    p.pointers.wheel(-5000);
    p.frame(1, list);
    p.frame(1, list);
    p.down(1, {200, 275}); // the slider is the last one: sideways it slides
    p.move(1, {230, 275});
    p.frame(1, list);
    CHECK(list.volume > 0.5f);
    p.up(1);
    p.down(1, {200, 215});
    p.up(1);
    p.frame(1, list);
    CHECK(list.clicked == 8);
}

TEST(lists_follow_the_selection) {
    Player p;
    List list;
    p.pointers.use_keyboard(p.input);
    p.frame(1, list);
    for (int i = 0; i < 6; ++i) {
        p.pointers.go(kDown);
        p.frame(1, list);
    }
    p.pointers.confirm();
    p.frame(1, list);
    CHECK(list.clicked == 6);
    // Its middle is where the window shows it: at the bottom.
    list.clicked = -1;
    p.down(1, {200, 275});
    p.up(1);
    p.frame(1, list);
    CHECK(list.clicked == 6);
    // Nothing is drawn outside, but for the frame round what is selected.
    for (const OverlayItem& item : Internal::of(p.ui).items)
        CHECK(item.clip.max.x > 1e6f || (item.clip.min.y >= 95 && item.clip.max.y <= 305));
}

TEST(themes_apply_unless_a_style_says_otherwise) {
    Player p;
    p.input.touch = false;
    p.ui.theme = {.text_size = 40, .control = {1, 0, 0, 1}, .control_size = {300, 70}};
    CHECK(near(p.ui.measure("abc"), p.ui.measure("abc", {.size = 40})));
    p.frame(1, [](Ui& ui) {
        ui.column({Anchor::Center}, {}, [&] {
            ui.button("");
            ui.button("", {.size = {50, 50}, .color = {0, 1, 0, 1}, .id = "b"});
        });
    });
    const Drawn d(p);
    CHECK(near(d.rect(0).size(), {300, 70}) && d.items[0].color == vec4(1, 0, 0, 1));
    CHECK(near(d.rect(1).size(), {50, 50}) && d.items[1].color == vec4(0, 1, 0, 1));
}

TEST(the_default_font_is_the_first_one) {
    Player p;
    const vec2 first = p.ui.measure("abc");
    std::ifstream in(FONT_FILE, std::ios::binary);
    auto& ui = Internal::of(p.ui);
    const Font second = ui.fonts.load({std::istreambuf_iterator<char>(in), {}}, "again");
    CHECK(second.id == 2 && p.ui.measure("abc") == first && p.ui.measure("abc", {.font = second}) == first);
    p.ui.text("a", {Anchor::Center});
    p.ui.text("a", {Anchor::Center}, {.font = {1}});
    p.ui.text("a", {Anchor::Center}, {.font = second});
    CHECK(ui.items[0].glyph == ui.items[1].glyph && !(ui.items[0].glyph == ui.items[2].glyph));
    for (const OverlayItem& item : ui.items) CHECK(ui.fonts.draw(item.glyph).width > 0);
}
