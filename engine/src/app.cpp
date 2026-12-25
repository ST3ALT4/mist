#include "app.h"

#include "assets.h"
#include "audio_output.h"
#include "gltf.h"
#include "renderer.h"

#include <algorithm>
#include <cstdlib>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace mist {

Engine::Engine(Renderer& renderer) : audio(read_asset), renderer_(renderer) {}

Texture Engine::load_texture(const std::string& path, Filter filter) {
    const std::vector<uint8_t> file = read_asset(path);
    const Pixels p = decode_png(file.data(), file.size(), path);
    return renderer_.create_texture(p.width, p.height, p.rgba.data(), filter);
}

Model Engine::load_model(const std::string& path) { return renderer_.create_model(load_gltf(path, read_asset)); }

Texture Engine::create_texture(int width, int height, const uint8_t* rgba, Filter filter) {
    return renderer_.create_texture(width, height, rgba, filter);
}

void Engine::draw(const Transform& transform, const Sprite& sprite) { renderer_.submit(transform, sprite); }
void Engine::draw(const Transform& transform, const Mesh& mesh) { renderer_.submit(transform, mesh); }
void Engine::draw(const Transform& transform, const PointLight& light) { renderer_.submit(transform, light); }

namespace app {
namespace {

// Development flags, usable with any game: mist run -- --frames 60 --screenshot out.png
struct Options {
    long frames = 0;        // exit after this many frames, one update each; 0 = run normally
    std::string screenshot; // save the last of those frames
    long suspend_every = 0; // act as if sent to the background and back every N frames
    std::string gpu;
    bool stats = false;     // log the frame rate every second
    std::string record;     // write what would be heard to this WAV file, and stay silent
};

struct App {
    Options options;
    std::unique_ptr<Game> game;
    SDL_Window* window = nullptr;
    std::unique_ptr<Renderer> renderer;
    std::unique_ptr<Engine> engine;

    uint64_t last_ns = 0;
    double accumulator = 0;
    long frame = 0;
    bool suspended = false;

    uint64_t stats_since = 0, stats_last = 0, stats_worst = 0; // for --stats
    int stats_frames = 0;

    SDL_FingerID stick_finger = 0;
    bool stick_active = false;
    vec2 stick_start{0}, stick_now{0}; // in units of window height
};

Options parse(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        auto value = [&]() -> const char* {
            if (++i >= argc) throw std::runtime_error(std::string(arg) + " needs a value");
            return argv[i];
        };
        auto count = [&] {
            const char* text = value();
            char* end = nullptr;
            const long n = std::strtol(text, &end, 10);
            if (*end || n <= 0) throw std::runtime_error(std::string(arg) + " needs a positive number");
            return n;
        };
        if (arg == "--frames") o.frames = count();
        else if (arg == "--screenshot") o.screenshot = value();
        else if (arg == "--suspend-every") o.suspend_every = count();
        else if (arg == "--gpu") o.gpu = value();
        else if (arg == "--stats") o.stats = true;
        else if (arg == "--record") o.record = value();
        else throw std::runtime_error("unknown option " + std::string(arg));
    }
    if (!o.screenshot.empty() && !o.frames) o.frames = 60;
    return o;
}

void read_move(App& app) {
    Input& in = app.engine->input;
    auto axis = [&](SDL_Scancode a, SDL_Scancode a2, SDL_Scancode b, SDL_Scancode b2) {
        return float(in.down(b) || in.down(b2)) - float(in.down(a) || in.down(a2));
    };
    vec2 move(axis(SDL_SCANCODE_A, SDL_SCANCODE_LEFT, SDL_SCANCODE_D, SDL_SCANCODE_RIGHT),
              axis(SDL_SCANCODE_S, SDL_SCANCODE_DOWN, SDL_SCANCODE_W, SDL_SCANCODE_UP));
    if (app.stick_active) {
        constexpr float kRadius = 0.12f, kDeadZone = 0.1f;
        vec2 d = (app.stick_now - app.stick_start) / kRadius;
        d.y = -d.y;
        if (glm::length(d) > kDeadZone) move += d;
    }
    const float len = glm::length(move);
    in.move = len > 1.0f ? move / len : move;
}

void finger(App& app, const SDL_Event& e) {
    const SDL_TouchFingerEvent& f = e.tfinger;
    int w = 1, h = 1;
    SDL_GetWindowSize(app.window, &w, &h);
    const vec2 pos(f.x * float(w) / float(std::max(h, 1)), f.y);
    const bool is_stick = app.stick_active && f.fingerID == app.stick_finger;

    if (e.type == SDL_EVENT_FINGER_DOWN) {
        if (f.x >= 0.5f) {
            app.engine->input.action = true;
        } else if (!app.stick_active) {
            app.stick_active = true;
            app.stick_finger = f.fingerID;
            app.stick_start = app.stick_now = pos;
        }
    } else if (e.type == SDL_EVENT_FINGER_MOTION && is_stick) {
        app.stick_now = pos;
    } else if ((e.type == SDL_EVENT_FINGER_UP || e.type == SDL_EVENT_FINGER_CANCELED) && is_stick) {
        app.stick_active = false;
    }
}

void step(App& app) {
    read_move(app);
    World& world = app.engine->world;
    world.each<Transform>([&](Entity e, Transform& t) { world.add(e, Previous{t}); });
    app.game->update(*app.engine);
    app.engine->collision.step(Game::dt);
    animate(world, Game::dt);
    app.engine->audio.step(world, {app.engine->camera.target, app.engine->camera.yaw});
    // Cleared per update, not per frame, so a press is seen exactly once even
    // when a frame runs zero or several updates.
    app.engine->input.action = false;
    app.engine->input.pressed_.fill(false);
}

void count_frame(App& app) {
    const uint64_t now = SDL_GetTicksNS();
    if (app.stats_last) app.stats_worst = std::max(app.stats_worst, now - app.stats_last);
    app.stats_last = now;
    if (!app.stats_since) app.stats_since = now;
    else ++app.stats_frames;
    const uint64_t passed = now - app.stats_since;
    if (passed < 1'000'000'000) return;
    SDL_Log("%.1f fps, longest frame %.1f ms", app.stats_frames * 1e9 / double(passed),
            double(app.stats_worst) * 1e-6);
    app.stats_since = now;
    app.stats_worst = 0;
    app.stats_frames = 0;
}

void start_audio(App& app) {
    AudioSettings settings;
    settings.record = app.options.record;
    // Runs without a window are tests, and those should not make noise.
    if (std::string_view(SDL_GetCurrentVideoDriver()) != "offscreen") settings.device = AudioSettings::Device::Default;
    app.engine->audio.start(settings);
}

void draw(App& app, float alpha) {
    app.game->draw(*app.engine, alpha);
    World& world = app.engine->world;
    world.each<Transform, Sprite>(
        [&](Entity e, Transform&, Sprite& s) { app.renderer->submit(interpolated(world, e, alpha), s); });
    world.each<Transform, Mesh>(
        [&](Entity e, Transform&, Mesh& m) { app.renderer->submit(interpolated(world, e, alpha), m); });
    world.each<Transform, PointLight>(
        [&](Entity e, Transform&, PointLight& l) { app.renderer->submit(interpolated(world, e, alpha), l); });
}

template <class F>
SDL_AppResult guarded(F&& body) {
    try {
        return body();
    } catch (const std::exception& e) {
        SDL_LogCritical(SDL_LOG_CATEGORY_APPLICATION, "%s", e.what());
        return SDL_APP_FAILURE;
    }
}

} // namespace

SDL_AppResult init(void** state, int argc, char** argv) {
    return guarded([&] {
        App* app = new App; // freed in quit(), which SDL calls even when init fails
        *state = app;
        app->options = parse(argc, argv);

        // Lets the touch controls be tried with a mouse.
        SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "1");
        SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
        if (!SDL_Init(SDL_INIT_VIDEO)) throw std::runtime_error(std::string("SDL_Init: ") + SDL_GetError());

        app->game = create_game();
        Config config;
        app->game->configure(config);
        SDL_WindowFlags flags = SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
#ifdef __ANDROID__
        flags |= SDL_WINDOW_FULLSCREEN; // hides the status and navigation bars
#endif
        app->window = SDL_CreateWindow(config.title.c_str(), config.width, config.height, flags);
        if (!app->window) throw std::runtime_error(std::string("SDL_CreateWindow: ") + SDL_GetError());

        app->renderer = std::make_unique<Renderer>(app->window, config.clear_color, app->options.gpu);
        app->engine = std::make_unique<Engine>(*app->renderer);
        start_audio(*app);
        app->game->init(*app->engine);
        app->engine->collision.refresh(); // so that the first update can already ask about the level
        app->last_ns = SDL_GetTicksNS();
        return SDL_APP_CONTINUE;
    });
}

SDL_AppResult iterate(void* state) {
    App& app = *static_cast<App*>(state);
    return guarded([&] {
        if (app.suspended) {
            SDL_Delay(10);
            return SDL_APP_CONTINUE;
        }

        const uint64_t now = SDL_GetTicksNS();
        // The cap stops a long stall from being replayed as a burst of updates.
        const double elapsed = std::min(double(now - app.last_ns) * 1e-9, 0.25);
        app.last_ns = now;

        float alpha = 0;
        if (app.options.frames) {
            step(app); // one update per frame makes these runs repeatable
        } else {
            app.accumulator += elapsed;
            while (app.accumulator >= Game::dt) {
                step(app);
                app.accumulator -= Game::dt;
            }
            alpha = float(app.accumulator / Game::dt);
        }
        if (app.engine->quit_requested()) return SDL_APP_SUCCESS;

        const bool last = app.options.frames && app.frame + 1 >= app.options.frames;
        if (last && !app.options.screenshot.empty()) app.renderer->capture(app.options.screenshot);

        draw(app, alpha);
        if (!app.renderer->render(app.engine->camera, app.engine->sun)) {
            SDL_Delay(5);
            return SDL_APP_CONTINUE;
        }
        ++app.frame;
        if (app.options.stats) count_frame(app);
        if (last) return SDL_APP_SUCCESS;

        if (app.options.suspend_every && app.frame % app.options.suspend_every == 0) {
            app.renderer->suspend();
            app.engine->audio.suspend();
            app.renderer->resume();
            app.engine->audio.resume();
        }
        return SDL_APP_CONTINUE;
    });
}

SDL_AppResult event(void* state, SDL_Event* e) {
    App& app = *static_cast<App*>(state);
    return guarded([&] {
        switch (e->type) {
        case SDL_EVENT_QUIT:
            return SDL_APP_SUCCESS;
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            if (app.renderer) app.renderer->resized();
            break;
        case SDL_EVENT_DID_ENTER_BACKGROUND:
            app.suspended = true;
            if (app.engine) app.engine->audio.suspend();
            if (app.renderer) app.renderer->suspend();
            break;
        case SDL_EVENT_DID_ENTER_FOREGROUND:
            if (app.suspended && app.renderer) app.renderer->resume();
            if (app.suspended && app.engine) app.engine->audio.resume();
            app.suspended = false;
            app.last_ns = SDL_GetTicksNS();
            break;
        case SDL_EVENT_KEY_DOWN:
            if (app.engine && !e->key.repeat) {
                app.engine->input.down_[e->key.scancode] = true;
                app.engine->input.pressed_[e->key.scancode] = true;
                if (e->key.scancode == SDL_SCANCODE_SPACE) app.engine->input.action = true;
            }
            break;
        case SDL_EVENT_KEY_UP:
            if (app.engine) app.engine->input.down_[e->key.scancode] = false;
            break;
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_MOTION:
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_CANCELED:
            if (app.engine) finger(app, *e);
            break;
        }
        return SDL_APP_CONTINUE;
    });
}

void quit(void* state) {
    App* app = static_cast<App*>(state);
    if (!app) return;
    app->game.reset();
    app->engine.reset();
    app->renderer.reset();
    if (app->window) SDL_DestroyWindow(app->window);
    delete app;
}

} // namespace app
} // namespace mist
