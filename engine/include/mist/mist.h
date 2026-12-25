// Public engine API. World space is right-handed with Y up; the ground is the XZ plane.
#pragma once

#include <mist/animation.h>
#include <mist/audio.h>
#include <mist/collision.h>
#include <mist/components.h>
#include <mist/light.h>
#include <mist/model.h>
#include <mist/pointer.h>
#include <mist/style.h>
#include <mist/ui.h>

#include <SDL3/SDL_scancode.h>

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace mist {

enum class Filter { Nearest, Linear };

// Orbits `target`.
struct Camera {
    vec3 target{0};
    float distance = 12.0f;
    float yaw = 0.0f;                   // radians
    float pitch = glm::radians(35.0f);  // radians above the ground
    float fov = glm::radians(40.0f);    // vertical
    static constexpr float near = 0.1f, far = 500.0f; // what is nearer or further is not drawn

    vec3 forward() const;
    mat4 view_proj(float aspect) const;
    // Where a point in the world is on a screen of this size, from its top left. That may
    // be off the screen. Nothing if the point is behind the camera.
    std::optional<vec2> to_screen(vec3 point, vec2 size) const;
};

struct Input {
    // Movement with length <= 1; x is right, y is up. WASD, arrow keys, or the
    // stick on touch screens.
    vec2 move{0};
    // Space, or the button on touch screens. True for one update.
    bool action = false;
    // Fingers and the mouse, without those that started on a button or a touch control:
    // these never get here. The mouse is listed while it is over the window.
    std::vector<Pointer> pointers;
    bool touch = false; // the player last used a finger, not the keyboard or mouse

    bool down(SDL_Scancode key) const { return down_[key]; }
    bool pressed(SDL_Scancode key) const { return pressed_[key]; } // true for one update

    std::array<bool, SDL_SCANCODE_COUNT> down_{};
    std::array<bool, SDL_SCANCODE_COUNT> pressed_{};
};

struct Config {
    std::string title = "game";
    int width = 1280;
    int height = 720;
};

class Renderer;

class Engine {
public:
    World world;
    Collision collision{world};
    Camera camera;
    Sun sun;
    Style style; // how the scene is drawn; may be changed at any time
    Input input;
    Audio audio;
    TouchControls controls;
    Ui ui; // for Game::draw

    // Loads a PNG, relative to the game's assets/ directory.
    Texture load_texture(const std::string& path, Filter filter = Filter::Nearest);
    // `rgba` holds width * height sRGB pixels, 4 bytes each, top row first.
    Texture create_texture(int width, int height, const uint8_t* rgba, Filter filter = Filter::Nearest);
    // Loads a static model from a .glb or .gltf file in assets/, with its textures.
    // Throws if the file needs something the engine does not support.
    Model load_model(const std::string& path);
    // Load shaders/<name>.surface.slang and shaders/<name>.effect.slang of the game, which
    // the build has compiled. See shaders/mist/ in the engine for what they can use.
    SurfaceShader load_surface(const std::string& name);
    EffectShader load_effect(const std::string& name);
    // Loads a .ttf from assets/. The first one is used wherever no font is named.
    Font load_font(const std::string& path);

    // Draws something that is not an entity, for one frame. Call from Game::draw.
    void draw(const Transform& transform, const Sprite& sprite);
    void draw(const Transform& transform, const Mesh& mesh);
    void draw(const Transform& transform, const PointLight& light);
    // Where a point in the world is on the screen, in UI units, to put a name or a number
    // there. Set the camera first. Nothing if the point is behind the camera.
    std::optional<vec2> to_ui(vec3 point) const { return camera.to_screen(point, ui.size()); }
    void quit() { quit_ = true; }

    explicit Engine(Renderer& renderer);
    bool quit_requested() const { return quit_; }

private:
    Renderer& renderer_;
    bool quit_ = false;
};

class Game {
public:
    static constexpr float dt = 1.0f / 60.0f;

    virtual ~Game() = default;
    virtual void configure(Config&) {}
    virtual void init(Engine&) {}
    // Runs at a fixed 60 Hz whatever the display's refresh rate. After it returns,
    // and in the same step, the engine moves every Character, then finds the
    // touches, then sets the Sprite of every Animation, then moves the sounds.
    virtual void update(Engine&) {}
    // Runs once per displayed frame, before the engine draws every entity that has
    // a Transform and a Sprite, Mesh or PointLight. Move the camera and draw the UI here.
    // `alpha` in [0, 1) is how far time has moved from the previous update to the
    // current one: pass it to interpolated() to find where an entity is drawn.
    virtual void draw(Engine&, float /*alpha*/) {}
};

std::unique_ptr<Game> create_game(); // defined by MIST_GAME

} // namespace mist

#define MIST_GAME(Type) \
    std::unique_ptr<mist::Game> mist::create_game() { return std::make_unique<Type>(); }
