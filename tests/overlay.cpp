// A game that tests itself, run with --frames: sends SDL events and checks what arrives,
// while the glyph image is refilled again and again with frames in flight.
#include <mist/mist.h>

#include <SDL3/SDL.h>

#include <cmath>
#include <stdexcept>
#include <string>

using namespace mist;

class Overlay : public Scene {
    int frame_ = 0, clicks_ = 0, jumps_ = 0, taps_ = 0, shots_ = 0;
    vec2 move_{0}, turn_{0};

    static void expect(bool ok, const char* what) {
        if (!ok) throw std::runtime_error(std::string("overlay test: ") + what);
    }

    static void finger(Engine& engine, SDL_EventType type, SDL_FingerID id, vec2 at) {
        SDL_Event e{};
        e.type = type;
        e.tfinger.fingerID = id;
        at /= engine.ui.size();
        e.tfinger.x = at.x;
        e.tfinger.y = at.y;
        SDL_PushEvent(&e);
    }

    static void mouse(Engine& engine, SDL_EventType type, vec2 at) {
        SDL_Event e{};
        e.type = type;
        at /= engine.ui.size() / vec2(1280, 720); // the window is this large
        if (type == SDL_EVENT_MOUSE_MOTION) {
            e.motion.x = at.x;
            e.motion.y = at.y;
        } else {
            e.button.button = SDL_BUTTON_LEFT;
            e.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
            e.button.x = at.x;
            e.button.y = at.y;
        }
        SDL_PushEvent(&e);
    }

    static void key(SDL_Scancode code, bool down) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        e.key.scancode = code;
        e.key.down = down;
        SDL_PushEvent(&e);
    }

    static void pad_axis(SDL_JoystickID id, SDL_GamepadAxis axis, int16_t value) {
        SDL_Event e{};
        e.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
        e.gaxis.which = id;
        e.gaxis.axis = axis;
        e.gaxis.value = value;
        SDL_PushEvent(&e);
    }

    static void pad_button(SDL_JoystickID id, SDL_GamepadButton button, bool down) {
        SDL_Event e{};
        e.type = down ? SDL_EVENT_GAMEPAD_BUTTON_DOWN : SDL_EVENT_GAMEPAD_BUTTON_UP;
        e.gbutton.which = id;
        e.gbutton.button = button;
        e.gbutton.down = down;
        SDL_PushEvent(&e);
    }

    static bool near(vec2 a, vec2 b) { return glm::distance(a, b) < 0.01f; }

    float volume_ = 0.7f, lives_ = 3;
    bool on_ = true, off_ = false;
    int chosen_ = 0;

    // One of everything, with rows, panels and scroll areas inside each other.
    void gallery(Ui& ui) {
        ui.row({Anchor::Center}, {.gap = 30, .panel = true, .keys = false}, [&] {
            ui.column({.align = Align::Left}, [&] {
                ui.text("Settings", {.size = 44});
                ui.slider("Volume", volume_);
                ui.slider("Lives", lives_, {.min = 1, .max = 9, .step = 1});
                ui.toggle("Shadows", on_);
                ui.toggle("A label that is much too long for this", off_);
                ui.progress(float(frame_ % 100) / 100, {320, 24});
            });
            ui.scroll({300, 340}, {.gap = 10}, [&] {
                for (int i = 0; i < 12; ++i) {
                    if (i == 4) {
                        ui.scroll({260, 100}, {.gap = 6}, [&] {
                            for (int j = 0; j < 5; ++j) ui.text("inner " + std::to_string(j));
                        });
                    }
                    ui.button("Level " + std::to_string(i), {.size = {260, 60}});
                }
            });
        });
        // A menu, so that something is selected: the test above ends with a gamepad.
        ui.column({Anchor::TopRight, {-20, 20}}, {.gap = 8}, [&] {
            chosen_ += ui.button("One", {.size = {160, 50}});
            chosen_ += ui.button("Two", {.size = {160, 50}});
        });
    }

public:
    void init(Engine& engine) override {
        expect(engine.ui.measure("text").x > 0, "init can measure text");
    }

    void update(Engine& engine) override {
        jumps_ += engine.input.pressed("jump");
        move_ = engine.input.stick("move");
        shots_ += engine.input.pressed("shoot") + engine.input.pressed(Key::Escape);
        turn_ = engine.input.stick("turn");
        for (const Pointer& p : engine.input.pointers) taps_ += p.pressed;
    }

    void draw(Engine& engine, float) override {
        Ui& ui = engine.ui;
        const vec2 button(640, 300), stick(200, 500), action(1160, 600);
        switch (frame_++) {
        case 5:
            finger(engine, SDL_EVENT_FINGER_DOWN, 1, stick);
            finger(engine, SDL_EVENT_FINGER_MOTION, 1, stick + vec2(200, 0));
            finger(engine, SDL_EVENT_FINGER_DOWN, 2, button);
            break;
        case 8:
            expect(move_.x > 0.99f && jumps_ == 0 && clicks_ == 0, "stick and button are held");
            finger(engine, SDL_EVENT_FINGER_UP, 2, button);
            finger(engine, SDL_EVENT_FINGER_DOWN, 2, action);
            break;
        case 11:
            expect(clicks_ == 1 && jumps_ == 1 && taps_ == 0, "one click, one jump");
            finger(engine, SDL_EVENT_FINGER_CANCELED, 1, stick);
            finger(engine, SDL_EVENT_FINGER_UP, 2, action);
            finger(engine, SDL_EVENT_FINGER_DOWN, 3, {640, 60});
            break;
        case 14: {
            expect(move_ == vec2(0) && taps_ == 1 && jumps_ == 1, "stick let go, a tap for the game");
            finger(engine, SDL_EVENT_FINGER_DOWN, 1, stick);
            finger(engine, SDL_EVENT_FINGER_MOTION, 1, stick + vec2(0, 200));
            break;
        }
        case 17: {
            expect(move_.y < -0.99f, "stick is held again");
            SDL_Event lost{};
            lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
            SDL_PushEvent(&lost);
            break;
        }
        case 20:
            expect(move_ == vec2(0) && engine.input.touch, "lost focus lets go of the stick");
            mouse(engine, SDL_EVENT_MOUSE_MOTION, button);
            mouse(engine, SDL_EVENT_MOUSE_BUTTON_DOWN, button);
            mouse(engine, SDL_EVENT_MOUSE_BUTTON_UP, button);
            break;
        case 23:
            expect(clicks_ == 2 && !engine.input.touch && taps_ == 1, "a mouse click, and the touch controls hide");
            mouse(engine, SDL_EVENT_MOUSE_BUTTON_DOWN, action);
            break;
        case 26:
            expect(taps_ == 2 && jumps_ == 1 && engine.input.pointers.at(0).down, "the mouse is a pointer");
            finger(engine, SDL_EVENT_FINGER_DOWN, 1, {900, 60});
            key(SDL_SCANCODE_ESCAPE, true);
            key(SDL_SCANCODE_LEFT, true);
            key(SDL_SCANCODE_W, true);
            break;
        case 29:
            expect(shots_ == 1 && !engine.input.touch && near(move_, vec2(-1, 1) / std::sqrt(2.0f)), "keys");
            key(SDL_SCANCODE_LEFT, false);
            key(SDL_SCANCODE_W, false);
            finger(engine, SDL_EVENT_FINGER_DOWN, 1, {900, 60});
            pad_axis(7, SDL_GAMEPAD_AXIS_LEFTY, -32768);
            pad_axis(7, SDL_GAMEPAD_AXIS_RIGHTX, 3000); // hardly touched
            pad_axis(7, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 30000);
            pad_button(8, SDL_GAMEPAD_BUTTON_SOUTH, true);
            break;
        case 32:
            expect(near(move_, {0, 1}) && turn_ == vec2(0) && shots_ == 2 && jumps_ == 2, "two gamepads act as one");
            expect(!engine.input.touch, "a gamepad hides the touch controls");
            pad_axis(7, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 14000); // not let go yet
            pad_axis(7, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 20000);
            {
                SDL_Event e{};
                e.type = SDL_EVENT_GAMEPAD_REMOVED;
                e.gdevice.which = 8;
                SDL_PushEvent(&e);
            }
            break;
        case 35:
            expect(shots_ == 2 && !engine.input.down("jump") && engine.input.down("shoot"), "a gamepad is pulled out");
            pad_axis(7, SDL_GAMEPAD_AXIS_LEFTY, 0);
            break;
        // From here on there is a menu, see gallery().
        case 50:
            key(SDL_SCANCODE_DOWN, true);
            key(SDL_SCANCODE_DOWN, false);
            key(SDL_SCANCODE_SPACE, true);
            break;
        case 53:
            expect(chosen_ == 1 && jumps_ == 2 && !engine.input.down("jump"), "Space is for the menu alone");
            key(SDL_SCANCODE_SPACE, false);
            pad_button(7, SDL_GAMEPAD_BUTTON_SOUTH, true);
            break;
        case 56:
            expect(chosen_ == 2 && jumps_ == 2 && !engine.input.released("jump"), "so is the button of a gamepad");
            pad_button(7, SDL_GAMEPAD_BUTTON_SOUTH, false);
            break;
        }
        clicks_ += ui.button("Button", {button, Anchor::Center}, {.size = {200, 80}});

        // Every size is new, so the glyph image fills up. Later one frame needs more than it holds.
        const float size = 20 + float(frame_ % 300) * 0.25f;
        ui.text("Größe Ωμέγα Жизнь \xFF " + std::to_string(frame_), {Anchor::Bottom, {0, -20}},
                {.size = size, .align = Align::Center, .wrap = 900, .outline = 2});
        if (frame_ > 200) {
            for (int i = 0; i < 12; ++i)
                ui.text("ABCDEFGHIJKLMNOPQRSTUVWXYZ", {{20, 20 + i * 30}, Anchor::TopLeft},
                        {.size = 60.0f + float(i), .color = {1, 1, 1, 0.3f}});
        }
        if (frame_ > 40) gallery(ui);
        ui.image({}, {Anchor::Right, {-60, 0}}, {90, 60},
                 {.color = {0.9f, 0.3f, 0.1f, 1}, .rotation = float(frame_) * 0.05f, .radius = 12});
        ui.box({Anchor::Left, {40, 0}}, {90, 60}, {.border = 6});
        ui.box({Anchor::Left, {40, 0}}, {0, 0});
    }
};

class OverlayGame : public Game {
public:
    void configure(Config& config) override { config.title = "Overlay"; }
    void init(Engine& engine) override {
        engine.input.stick("move", {Keys::Wasd, Keys::Arrows, Pad::LeftStick, OnScreen::LeftStick});
        engine.input.action("jump", {Key::Space, Pad::South, OnScreen::Button});
        engine.input.stick("turn", {Pad::RightStick});
        engine.input.action("shoot", {Pad::RightTrigger});
        engine.load_font("DejaVuSans.ttf");
        engine.go_to<Overlay>();
    }
};

MIST_GAME(OverlayGame)
