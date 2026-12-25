// A game that changes its style again and again, run with --frames. The validation layers
// check what that does. MIST_TEST_STYLE=<number> stays with one style, to look at it.
#include <mist/mist.h>

#include <cmath>
#include <cstdlib>
#include <stdexcept>
#include <vector>

using namespace mist;

class Styles : public Scene {
    std::vector<Style> styles_;
    int frame_ = 0, only_ = -1;

    static void expect(bool ok, const char* what) {
        if (!ok) throw std::runtime_error(std::string("styles test: ") + what);
    }

    template <class Fn>
    static bool throws(Fn&& fn) {
        try {
            fn();
        } catch (const std::exception&) {
            return true;
        }
        return false;
    }

public:
    void init(Engine& engine) override {
        expect(throws([&] { load_effect("missing"); }) && throws([&] { load_surface("missing"); }),
               "a shader that does not exist is refused");
        const EffectShader same = load_effect("same"), all = load_effect("all");
        const SurfaceShader surface = load_surface("all"), same_surface = load_surface("same");
        expect(load_effect("same").id == same.id && load_surface("all").id == surface.id,
               "loading again gives the same shader");
        const Settings settings{{"amount", 0.1f}, {"tint", vec3(1, 0.8f, 0.6f)}, {"steps", 3}, {"on", true}};
        styles_ = {
            {},
            {.surface = same_surface, .effects = {{same}, {same}, {same}}},
            {.surface = surface, .settings = settings},
            {.effects = {{all, {{"mix", 0.5f}}}}, .background = {1, 0, 0}},
            {.surface = surface, .settings = settings, .effects = {{same}, {all, {{"mix", 0.2f}}}}, .resolution = 97},
            {.resolution = 180},
            {.effects = std::vector<Effect>(20, Effect{same})}, // more settings than there was room for
            {.resolution = 5000}, // finer than the screen changes nothing
        };
        if (const char* only = std::getenv("MIST_TEST_STYLE")) only_ = std::atoi(only);

        world.create(Transform{}, Sprite{.size = {20, 20}, .color = {0.4f, 0.6f, 0.3f, 1}, .pivot = vec2(0.5f),
                                         .facing = Facing::Ground});
        world.create(Transform{}, Sprite{.color = {0.8f, 0.3f, 0.2f, 1}});
        world.create(Transform{.position = {1, 0, 1}}, Sprite{.color = {0.3f, 0.3f, 0.9f, 0.5f}, .blend = true});
        world.create(Transform{.position = {-1, 1, 1}}, Sprite{.lit = false}, PointLight{});
    }

    void draw(Engine& engine, float) override {
        style = styles_.at(only_ >= 0 ? size_t(only_) : size_t(frame_ / 7) % styles_.size());
        camera.yaw = 0.3f;
        engine.ui.text("Text", {Anchor::Top, {0, 20}}, {.size = 40});
        ++frame_;
    }
};

class StylesGame : public Game {
public:
    void configure(Config& config) override { config.title = "Styles"; }
    void init(Engine& engine) override {
        engine.load_font("DejaVuSans.ttf");
        engine.go_to<Styles>();
    }
};

MIST_GAME(StylesGame)
