// A small 3D scene at dusk with a sprite walking in it. Space jumps, Q and E turn the
// camera, N switches between dusk and day, Escape opens a menu.
#include <mist/mist.h>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace mist;

namespace {
constexpr vec3 kStart{-1.5f, 0, 2.5f};
}

class Diorama : public Game {
    Entity hero_;
    Entity lamp_;
    Music night_;
    bool day_ = false;
    bool paused_ = false;
    float yaw_ = 0, previous_yaw_ = 0;

    void set_time(Engine& engine) {
        // The default sun is a clear day.
        engine.sun = day_ ? Sun{}
                          : Sun{.direction = {1.0f, -0.7f, -0.35f},
                                .color = {0.55f, 0.30f, 0.16f},
                                .ambient = {0.13f, 0.15f, 0.26f}};
        engine.world.get<PointLight>(lamp_).color = day_ ? vec3(0) : vec3(1.3f, 0.8f, 0.35f);
        engine.world.get<Sprite>(lamp_).color.a = day_ ? 0.0f : 1.0f;
        engine.world.get<SoundSource>(lamp_).volume = day_ ? 0.0f : 0.5f;
        engine.audio.play_music(day_ ? Music{} : night_, 2);
    }

    void set_paused(Engine& engine, bool paused) {
        paused_ = paused;
        if (paused) engine.audio.pause_effects(); // the music plays on
        else engine.audio.resume_effects();
    }

    void draw_menu(Engine& engine) {
        Ui& ui = engine.ui;
        engine.controls.stick = engine.controls.action = !paused_;
        if (!paused_) {
            if (ui.button("Menu", {Anchor::TopRight, {-20, 20}}, {120, 60}, {.text = {.size = 26}}))
                set_paused(engine, true);
            return;
        }
        ui.box({vec2(0), Anchor::TopLeft}, ui.size(), {.color = {0, 0, 0, 0.5f}, .radius = 0});
        ui.text("Paused", {Anchor::Center, {0, -190}}, {.size = 60});
        const vec2 size(340, 80);
        if (ui.button("Continue", {Anchor::Center, {0, -80}}, size)) set_paused(engine, false);
        if (ui.button(day_ ? "Make it dusk" : "Make it day", {Anchor::Center, {0, 20}}, size)) {
            day_ = !day_;
            set_time(engine);
        }
        if (ui.button("Quit", {Anchor::Center, {0, 120}}, size)) engine.quit();
    }

    // A white spot that fades out, generated rather than loaded.
    static Texture make_glow(Engine& engine) {
        constexpr int n = 32;
        std::vector<uint8_t> pixels(n * n * 4, 255);
        for (int y = 0; y < n; ++y) {
            for (int x = 0; x < n; ++x) {
                const vec2 p = (vec2(x, y) + 0.5f) / float(n) * 2.0f - 1.0f;
                const float fade = std::max(1.0f - glm::length(p), 0.0f);
                pixels[size_t(y * n + x) * 4 + 3] = uint8_t(200 * fade * fade);
            }
        }
        return engine.create_texture(n, n, pixels.data(), Filter::Linear);
    }

    // The engine does not collide with models, so boxes stand in for this one. They
    // follow the sizes in make_scene.py.
    static void add_colliders(World& world) {
        auto solid = [&](vec3 min, vec3 max) {
            world.create(Transform{.position = (min + max) * 0.5f}, Collider{.size = max - min});
        };
        solid({-10, -1, -2}, {10, 0, 8});         // the lower ground
        solid({-10, -1, -9}, {10, 1.5f, -2});     // the upper ground
        solid({-8.5f, 0, 1}, {-5.5f, 0.6f, 4});   // the raised bed
        for (int i = 0; i < 5; ++i)
            solid({-1.5f, 0.3f * float(i), -2}, {1.5f, 0.3f * float(i + 1), -0.4f * float(i)});
        solid({2.6f, 1.5f, -7.1f}, {7.4f, 5.5f, -3.9f});    // the house
        solid({-10, 1.5f, -2.2f}, {-1.5f, 2.3f, -2.1f});    // the fence, left and right of the steps
        solid({1.5f, 1.5f, -2.2f}, {10, 2.3f, -2.1f});
        solid({-3.2f, 0, 1.3f}, {-2.8f, 2.5f, 1.7f});       // the lamp
    }

public:
    void configure(Config& config) override {
        config.title = "Diorama";
        config.clear_color = {0.10f, 0.13f, 0.20f};
    }

    void init(Engine& engine) override {
        engine.load_font("DejaVuSans.ttf");
        engine.controls.action_label = "Jump";
        World& world = engine.world;
        world.create(Transform{}, Mesh{.model = engine.load_model("diorama.glb")});
        add_colliders(world);

        night_ = engine.audio.load_music("night.wav");

        // The lamp's light, its hum, and a soft glow that is not lit itself.
        lamp_ = world.create(Transform{.position = {-3, 2.28f, 1.5f}}, PointLight{.radius = 6},
                             SoundSource{.sound = engine.audio.load_sound("hum.wav"), .min_distance = 1.5f,
                                         .max_distance = 9},
                             Sprite{.texture = make_glow(engine),
                                    .size = {1.6f, 1.6f},
                                    .color = {1.0f, 0.85f, 0.5f, 1},
                                    .pivot = {0.5f, 0.5f},
                                    .facing = Facing::FaceCamera,
                                    .blend = true,
                                    .lit = false});
        set_time(engine);

        hero_ = world.create(Transform{.position = kStart},
                             Sprite{.texture = engine.load_texture("hero.png"), .size = {1, 1.5f}}, Character{},
                             Collider::capsule(0.6f, 1.4f));
        engine.camera.distance = 15.0f;
    }

    void update(Engine& engine) override {
        if (engine.input.pressed(SDL_SCANCODE_ESCAPE)) set_paused(engine, !paused_);
        const Input input = paused_ ? Input{} : engine.input; // nothing else moves here
        previous_yaw_ = yaw_;
        yaw_ += (float(input.down(SDL_SCANCODE_E)) - float(input.down(SDL_SCANCODE_Q))) * 1.5f * dt;
        if (input.pressed(SDL_SCANCODE_N)) {
            day_ = !day_;
            set_time(engine);
        }

        // Walk relative to the camera.
        const vec3 right(std::cos(yaw_), 0, -std::sin(yaw_));
        const vec3 ahead(-std::sin(yaw_), 0, -std::cos(yaw_));
        const vec3 walk = (right * input.move.x + ahead * input.move.y) * 4.0f;
        Character& hero = engine.world.get<Character>(hero_);
        hero.velocity.x = walk.x;
        hero.velocity.z = walk.z;
        if (input.action && hero.grounded) hero.velocity.y = 6;
        if (Transform& t = engine.world.get<Transform>(hero_); t.position.y < -10) { // walked off the edge
            t.position = kStart;
            hero.velocity.y = 0;
            engine.world.remove<Previous>(hero_);
        }
        if (input.move.x != 0)
            engine.world.get<Sprite>(hero_).uv = input.move.x < 0 ? vec4(1, 0, 0, 1) : vec4(0, 0, 1, 1);
    }

    void draw(Engine& engine, float alpha) override {
        engine.camera.yaw = glm::mix(previous_yaw_, yaw_, alpha);
        engine.camera.target = interpolated(engine.world, hero_, alpha).position + vec3(0, 1, 0);
        draw_menu(engine);
    }
};

MIST_GAME(Diorama)
