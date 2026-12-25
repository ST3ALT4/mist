// A small 3D scene at dusk with a sprite walking in it. Q and E turn the camera, N switches
// between dusk and day. There is no collision: the hero walks through things.
#include <eng/eng.h>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace eng;

class Diorama : public Game {
    Entity hero_;
    Entity lamp_;
    bool day_ = false;
    float yaw_ = 0, previous_yaw_ = 0;

    void set_time(Engine& engine) {
        // The default sun is a clear day.
        engine.sun = day_ ? Sun{}
                          : Sun{.direction = {1.0f, -0.7f, -0.35f},
                                .color = {0.55f, 0.30f, 0.16f},
                                .ambient = {0.13f, 0.15f, 0.26f}};
        engine.world.get<PointLight>(lamp_).color = day_ ? vec3(0) : vec3(1.3f, 0.8f, 0.35f);
        engine.world.get<Sprite>(lamp_).color.a = day_ ? 0.0f : 1.0f;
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
        config.clear_color = {0.10f, 0.13f, 0.20f};
    }

    void init(Engine& engine) override {
        World& world = engine.world;
        world.create(Transform{}, Mesh{.model = engine.load_model("diorama.glb")});

        // The lamp's light, and a soft glow that is not lit itself.
        lamp_ = world.create(Transform{.position = {-3, 2.28f, 1.5f}}, PointLight{.radius = 6},
                             Sprite{.texture = make_glow(engine),
                                    .size = {1.6f, 1.6f},
                                    .color = {1.0f, 0.85f, 0.5f, 1},
                                    .pivot = {0.5f, 0.5f},
                                    .facing = Facing::FaceCamera,
                                    .blend = true,
                                    .lit = false});
        set_time(engine);

        hero_ = world.create(Transform{.position = {-1.5f, 0, 2.5f}},
                             Sprite{.texture = engine.load_texture("hero.png"), .size = {1, 1.5f}});
        engine.camera.distance = 15.0f;
    }

    void update(Engine& engine) override {
        const Input& input = engine.input;
        previous_yaw_ = yaw_;
        yaw_ += (float(input.down(SDL_SCANCODE_E)) - float(input.down(SDL_SCANCODE_Q))) * 1.5f * dt;
        if (input.pressed(SDL_SCANCODE_N)) {
            day_ = !day_;
            set_time(engine);
        }

        // Walk relative to the camera.
        const vec3 right(std::cos(yaw_), 0, -std::sin(yaw_));
        const vec3 ahead(-std::sin(yaw_), 0, -std::cos(yaw_));
        engine.world.get<Transform>(hero_).position += (right * input.move.x + ahead * input.move.y) * 4.0f * dt;
        if (input.move.x != 0)
            engine.world.get<Sprite>(hero_).uv = input.move.x < 0 ? vec4(1, 0, 0, 1) : vec4(0, 0, 1, 1);
        if (input.pressed(SDL_SCANCODE_ESCAPE)) engine.quit();
    }

    void draw(Engine& engine, float alpha) override {
        engine.camera.yaw = glm::mix(previous_yaw_, yaw_, alpha);
        engine.camera.target = interpolated(engine.world, hero_, alpha).position + vec3(0, 1, 0);
    }
};

ENG_GAME(Diorama)
