// A small 3D scene at dusk with a sprite walking in it. Space jumps, Q and E turn the
// camera, N switches between dusk and day, L changes the look, Escape opens a menu.
#include <mist/mist.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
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
    struct Look {
        const char* name;
        Style style;
    };
    std::array<Look, 3> looks_;
    size_t look_ = 0;
    float yaw_ = 0, previous_yaw_ = 0;

    // The same scene drawn in different ways; the shaders are in shaders/.
    void make_looks(Engine& engine) {
        const vec3 ink(0.02f, 0.02f, 0.05f), paper(0.86f, 0.80f, 0.68f);
        looks_ = {{
            {"Plain", {.background = {0.10f, 0.13f, 0.20f}}},
            {"Ink",
             {.surface = engine.load_surface("ink"),
              .settings = {{"ink", ink}, {"paper", paper}, {"color", 0.6f}, {"spacing", 6}},
              .effects = {{engine.load_effect("outline"),
                           {{"ink", ink}, {"width", 2.5f}, {"wobble", 1.5f}, {"grain", 0.35f}}}},
              .background = paper}},
            {"Pixels",
             {.effects = {{engine.load_effect("dither"), {{"levels", 7}, {"pattern", 0.6f}, {"outline", 0.6f}}}},
              .background = {0.10f, 0.13f, 0.20f},
              .resolution = 240}},
        }};
        engine.style = looks_[look_].style;
    }

    void next_look(Engine& engine) {
        look_ = (look_ + 1) % looks_.size();
        engine.style = looks_[look_].style;
    }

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
        if (ui.button(std::string("Look: ") + looks_[look_].name, {Anchor::Center, {0, 120}}, size)) next_look(engine);
        if (ui.button("Quit", {Anchor::Center, {0, 220}}, size)) engine.quit();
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

public:
    void configure(Config& config) override {
        config.title = "Diorama";
    }

    void init(Engine& engine) override {
        engine.load_font("DejaVuSans.ttf");
        engine.controls.action_label = "Jump";
        World& world = engine.world;
        // Seen and solid, but for the parts whose names say otherwise; see make_scene.py.
        const Model scene = engine.load_model("diorama.glb");
        world.create(Transform{}, Mesh{.model = scene}, Collider::mesh(scene));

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
        make_looks(engine);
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

        if (input.pressed(SDL_SCANCODE_L)) next_look(engine);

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
