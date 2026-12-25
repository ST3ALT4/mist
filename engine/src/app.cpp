#include "app.h"

#include "input.h"
#include "internal.h"
#include "renderer.h"
#include "shader_watch.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace mist {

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
    int width = 0, height = 0; // of the window, instead of the game's choice
    bool touch = false;     // show the touch controls, and let the mouse act as a finger
};

struct App {
    Options options;
    std::unique_ptr<Game> game;
    SDL_Window* window = nullptr;
    std::unique_ptr<Renderer> renderer;
    std::unique_ptr<Engine> engine;
    ShaderWatch shader_watch;

    uint64_t last_ns = 0;
    double accumulator = 0;
    long frame = 0, updates = 0;
    bool suspended = false;

    uint64_t stats_since = 0, stats_last = 0, stats_worst = 0; // for --stats
    int stats_frames = 0;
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
        else if (arg == "--touch") o.touch = true;
        else if (arg == "--size") {
            if (std::sscanf(value(), "%dx%d", &o.width, &o.height) != 2 || o.width <= 0 || o.height <= 0)
                throw std::runtime_error("--size needs a size such as 1280x720");
        }
        else throw std::runtime_error("unknown option " + std::string(arg));
    }
    if (!o.screenshot.empty() && !o.frames) o.frames = 60;
    return o;
}

void step(App& app) {
    Internal::change_scene(*app.engine);
    begin_update(*app.engine);
    Scene& scene = *Internal::of(*app.engine).scene;
    World& world = scene.world;
    bool& frozen = Internal::of(scene).frozen;
    const bool was_frozen = std::exchange(frozen, false);
    world.each<Transform>([&](Entity e, Transform& t) { world.add(e, Previous{t}); });
    scene.update(*app.engine);
    Audio& audio = app.engine->audio;
    if (frozen && !was_frozen) audio.pause_effects();
    if (!frozen && was_frozen) audio.resume_effects();
    if (frozen) {
        follow(world);
    } else {
        Internal::step(scene.collision, Scene::dt);
        animate(world, Scene::dt);
    }
    Internal::step(audio, world, {scene.camera.target, scene.camera.yaw});
    // Cleared per update, not per frame, so a press is seen exactly once even
    // when a frame runs zero or several updates.
    end_update(*app.engine);
    ++app.updates;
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

// Such runs are tests: they should not make noise, or depend on what is plugged in.
bool without_window() { return std::string_view(SDL_GetCurrentVideoDriver()) == "offscreen"; }

void start_audio(App& app) {
    AudioSettings settings;
    settings.record = app.options.record;
    if (!without_window()) settings.device = AudioSettings::Device::Default;
    Internal::start(app.engine->audio, settings);
}

void draw(App& app, float alpha) {
    Scene& scene = *Internal::of(*app.engine).scene;
    scene.draw(*app.engine, alpha);
    Internal::of(app.engine->ui).end_frame(app.engine->controls, app.engine->input);
    World& world = scene.world;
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

        SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, app->options.touch ? "1" : "0");
        SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0"); // or every touch would count twice
        SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
        if (!SDL_Init(SDL_INIT_VIDEO)) throw std::runtime_error(std::string("SDL_Init: ") + SDL_GetError());

        app->game = create_game();
        Config config;
        app->game->configure(config);
        if (app->options.width) config.width = app->options.width, config.height = app->options.height;
        SDL_WindowFlags flags = SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
#ifdef __ANDROID__
        flags |= SDL_WINDOW_FULLSCREEN; // hides the status and navigation bars
#endif
        app->window = SDL_CreateWindow(config.title.c_str(), config.width, config.height, flags);
        if (!app->window) throw std::runtime_error(std::string("SDL_CreateWindow: ") + SDL_GetError());

        app->renderer = std::make_unique<Renderer>(app->window, app->options.gpu);
        app->engine = Internal::make_engine(*app->renderer);
        start_audio(*app);
        if (!without_window() && !SDL_InitSubSystem(SDL_INIT_GAMEPAD))
            log(std::string("going on without gamepads: ") + SDL_GetError());
#ifdef __ANDROID__
        app->engine->input.touch = true; // until a key or mouse is used
#else
        app->engine->input.touch = app->options.touch;
#endif
        begin_ui(*app->engine, app->window, 0); // so that init can already measure text
        app->game->init(*app->engine);
        if (!Internal::of(*app->engine).next) throw std::logic_error("Game::init must go_to() the first scene");
        Internal::change_scene(*app->engine);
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

        if (app.shader_watch.poll()) app.renderer->reload_shaders();
        const uint64_t now = SDL_GetTicksNS();
        // The cap stops a long stall from being replayed as a burst of updates.
        const double elapsed = std::min(double(now - app.last_ns) * 1e-9, 0.25);
        app.last_ns = now;
        begin_ui(*app.engine, app.window, app.options.frames ? Scene::dt : float(elapsed));

        float alpha = 0;
        if (app.options.frames) {
            step(app); // one update per frame makes these runs repeatable
        } else {
            app.accumulator += elapsed;
            while (app.accumulator >= Scene::dt) {
                step(app);
                app.accumulator -= Scene::dt;
            }
            alpha = float(app.accumulator / Scene::dt);
        }
        if (Internal::of(*app.engine).quit) return SDL_APP_SUCCESS;

        const bool last = app.options.frames && app.frame + 1 >= app.options.frames;
        if (last && !app.options.screenshot.empty()) app.renderer->capture(app.options.screenshot);

        draw(app, alpha);
        const auto& ui = Internal::of(app.engine->ui);
        const Scene& scene = *Internal::of(*app.engine).scene;
        const float time = float((double(app.updates) + alpha) * Scene::dt);
        if (!app.renderer->render({scene.camera, scene.sun, scene.style, time, ui.items, ui.fonts})) {
            SDL_Delay(5);
            return SDL_APP_CONTINUE;
        }
        ++app.frame;
        if (app.options.stats) count_frame(app);
        if (last) return SDL_APP_SUCCESS;

        if (app.options.suspend_every && app.frame % app.options.suspend_every == 0) {
            app.renderer->suspend();
            Internal::suspend(app.engine->audio);
            app.renderer->resume();
            Internal::resume(app.engine->audio);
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
            if (app.engine) Internal::suspend(app.engine->audio);
            if (app.engine) release_input(*app.engine);
            if (app.renderer) app.renderer->suspend();
            break;
        case SDL_EVENT_DID_ENTER_FOREGROUND:
            if (app.suspended && app.renderer) app.renderer->resume();
            if (app.suspended && app.engine) Internal::resume(app.engine->audio);
            app.suspended = false;
            app.last_ns = SDL_GetTicksNS();
            break;
        default:
            if (app.engine) handle_input(*app.engine, app.window, *e);
            break;
        }
        return SDL_APP_CONTINUE;
    });
}

void quit(void* state) {
    App* app = static_cast<App*>(state);
    if (!app) return;
    // Scenes may refer to what the game holds.
    app->engine.reset();
    app->game.reset();
    app->renderer.reset();
    if (app->window) SDL_DestroyWindow(app->window);
    delete app;
}

} // namespace app
} // namespace mist
