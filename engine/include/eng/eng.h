// Public engine API. World space is right-handed with Y up; the ground is the XZ plane.
#pragma once

#include <SDL3/SDL_scancode.h>

#include <array>
#include <cstdint>
#include <memory>
#include <string>

#include <glm/glm.hpp>

namespace eng {

using glm::mat4;
using glm::vec2;
using glm::vec3;
using glm::vec4;

// Handle to a GPU texture. The default handle is a plain white pixel.
struct Texture {
    uint32_t id = 0;
};

enum class Filter { Nearest, Linear };

enum class Facing {
    Upright,    // stands on the ground, turns about Y to face the camera
    Ground,     // lies flat on the ground
    FaceCamera, // always parallel to the screen (particles, markers)
};

struct Sprite {
    vec3 position{0};
    vec2 size{1};
    Texture texture{};
    vec4 color{1};           // linear RGBA, multiplied with the texture
    vec4 uv{0, 0, 1, 1};     // u0 v0 u1 v1, top-left origin; swap u0/u1 to mirror
    vec2 pivot{0.5f, 0.0f};  // where `position` is in the quad; default bottom centre
    Facing facing = Facing::Upright;
    bool blend = false;      // false: hard edges. true: soft alpha
};

// Orbits `target`.
struct Camera {
    vec3 target{0};
    float distance = 12.0f;
    float yaw = 0.0f;                   // radians
    float pitch = glm::radians(35.0f);  // radians above the ground
    float fov = glm::radians(40.0f);    // vertical

    vec3 forward() const;
    mat4 view_proj(float aspect) const;
};

struct Input {
    // Movement with length <= 1; x is right, y is up. WASD, arrow keys, or
    // dragging a finger (or the mouse) on the left half of the screen.
    vec2 move{0};
    // Space, or a tap on the right half. True for one update.
    bool action = false;

    bool down(SDL_Scancode key) const { return down_[key]; }
    bool pressed(SDL_Scancode key) const { return pressed_[key]; } // true for one update

    std::array<bool, SDL_SCANCODE_COUNT> down_{};
    std::array<bool, SDL_SCANCODE_COUNT> pressed_{};
};

struct Config {
    std::string title = "game";
    int width = 1280;
    int height = 720;
    vec3 clear_color{0.35f, 0.62f, 0.80f}; // linear
};

class Renderer;

class Engine {
public:
    Camera camera;
    Input input;

    // Loads a PNG, relative to the game's assets/ directory.
    Texture load_texture(const std::string& path, Filter filter = Filter::Nearest);
    // `rgba` holds width * height sRGB pixels, 4 bytes each, top row first.
    Texture create_texture(int width, int height, const uint8_t* rgba, Filter filter = Filter::Nearest);

    void draw(const Sprite& sprite); // call from Game::draw
    void quit() { quit_ = true; }

    explicit Engine(Renderer& renderer) : renderer_(renderer) {}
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
    // Runs at a fixed 60 Hz whatever the display's refresh rate.
    virtual void update(Engine&) {}
    // Runs once per displayed frame. `alpha` in [0, 1) is how far time has moved
    // toward the next update: draw at mix(previous, current, alpha).
    virtual void draw(Engine&, float alpha) = 0;
};

std::unique_ptr<Game> create_game(); // defined by ENG_GAME

} // namespace eng

#define ENG_GAME(Type) \
    std::unique_ptr<eng::Game> eng::create_game() { return std::make_unique<Type>(); }
