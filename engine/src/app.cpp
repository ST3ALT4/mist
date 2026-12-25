#include "app.h"

#include "renderer.h"

#include <algorithm>
#include <cstdlib>
#include <stdexcept>
#include <string_view>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

namespace eng {

vec3 Camera::forward() const {
    return -vec3(std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw));
}

mat4 Camera::view_proj(float aspect) const {
    const vec3 eye = target - forward() * distance;
    mat4 proj = glm::perspective(fov, aspect, 0.1f, 500.0f);
    proj[1][1] = -proj[1][1]; // Vulkan's clip space points Y down
    return proj * glm::lookAt(eye, target, vec3(0, 1, 0));
}

static std::string asset_path(const std::string& path) {
#ifdef __ANDROID__
    return path; // SDL resolves relative paths inside the APK's assets
#else
    return std::string(SDL_GetBasePath()) + "assets/" + path;
#endif
}

Texture Engine::load_texture(const std::string& path, Filter filter) {
    SDL_Surface* loaded = SDL_LoadPNG(asset_path(path).c_str());
    if (!loaded) throw std::runtime_error("cannot load texture '" + path + "': " + SDL_GetError());
    SDL_Surface* rgba = SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(loaded);
    if (!rgba) throw std::runtime_error("cannot convert texture '" + path + "': " + SDL_GetError());

    // Surfaces may pad their rows; the GPU upload wants them tight.
    std::vector<uint8_t> pixels(size_t(rgba->w) * rgba->h * 4);
    for (int y = 0; y < rgba->h; ++y) {
        SDL_memcpy(pixels.data() + size_t(y) * rgba->w * 4,
                   static_cast<const uint8_t*>(rgba->pixels) + size_t(y) * rgba->pitch, size_t(rgba->w) * 4);
    }
    const int width = rgba->w, height = rgba->h;
    SDL_DestroySurface(rgba);
    return renderer_.create_texture(width, height, pixels.data(), filter);
}

Texture Engine::create_texture(int width, int height, const uint8_t* rgba, Filter filter) {
    return renderer_.create_texture(width, height, rgba, filter);
}

void Engine::draw(const Transform& transform, const Sprite& sprite) { renderer_.submit(transform, sprite); }

namespace app {
namespace {

// Development flags, usable with any game: eng run -- --frames 60 --screenshot out.png
struct Options {
    long frames = 0;        // exit after this many frames, one update each; 0 = run normally
    std::string screenshot; // save the last of those frames
    long suspend_every = 0; // act as if sent to the background and back every N frames
    std::string gpu;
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
    // Cleared per update, not per frame, so a press is seen exactly once even
    // when a frame runs zero or several updates.
    app.engine->input.action = false;
    app.engine->input.pressed_.fill(false);
}

void draw(App& app, float alpha) {
    app.game->draw(*app.engine, alpha);
    World& world = app.engine->world;
    world.each<Transform, Sprite>(
        [&](Entity e, Transform&, Sprite& s) { app.renderer->submit(interpolated(world, e, alpha), s); });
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
        app->window = SDL_CreateWindow(config.title.c_str(), config.width, config.height,
                                       SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
        if (!app->window) throw std::runtime_error(std::string("SDL_CreateWindow: ") + SDL_GetError());

        app->renderer = std::make_unique<Renderer>(app->window, config.clear_color, app->options.gpu);
        app->engine = std::make_unique<Engine>(*app->renderer);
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
        if (!app.renderer->render(app.engine->camera)) {
            SDL_Delay(5);
            return SDL_APP_CONTINUE;
        }
        ++app.frame;
        if (last) return SDL_APP_SUCCESS;

        if (app.options.suspend_every && app.frame % app.options.suspend_every == 0) {
            app.renderer->suspend();
            app.renderer->resume();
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
            if (app.renderer) app.renderer->suspend();
            break;
        case SDL_EVENT_DID_ENTER_FOREGROUND:
            if (app.suspended && app.renderer) app.renderer->resume();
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
} // namespace eng
