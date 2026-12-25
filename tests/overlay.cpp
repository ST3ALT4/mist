// A game that tests itself, run with --frames: sends SDL events and checks what arrives,
// while the glyph image is refilled again and again with frames in flight.
#include <mist/mist.h>

#include <SDL3/SDL.h>

#include <cmath>
#include <stdexcept>
#include <string>

using namespace mist;

class Overlay : public Scene {
    int frame_ = 0, clicks_ = 0, jumps_ = 0, taps_ = 0;
    vec2 move_{0};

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

public:
    void init(Engine& engine) override {
        expect(engine.ui.measure("text").x > 0, "init can measure text");
    }

    void update(Engine& engine) override {
        jumps_ += engine.input.action;
        move_ = engine.input.move;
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
            break;
        }
        clicks_ += ui.button("Button", {button, Anchor::Center}, {200, 80});

        // Every size is new, so the glyph image fills up. Later one frame needs more than it holds.
        const float size = 20 + float(frame_ % 300) * 0.25f;
        ui.text("Größe Ωμέγα Жизнь \xFF " + std::to_string(frame_), {Anchor::Bottom, {0, -20}},
                {.size = size, .align = Align::Center, .wrap = 900, .outline = 2});
        if (frame_ > 200) {
            for (int i = 0; i < 12; ++i)
                ui.text("ABCDEFGHIJKLMNOPQRSTUVWXYZ", {{20, 20 + i * 30}, Anchor::TopLeft},
                        {.size = 60.0f + float(i), .color = {1, 1, 1, 0.3f}});
        }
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
        engine.load_font("DejaVuSans.ttf");
        engine.go_to<Overlay>();
    }
};

MIST_GAME(OverlayGame)
