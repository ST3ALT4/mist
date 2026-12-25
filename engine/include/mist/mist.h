// Public engine API. World space is right-handed with Y up; the ground is the XZ plane.
#pragma once

#include <mist/animation.h>
#include <mist/audio.h>
#include <mist/camera.h>
#include <mist/collision.h>
#include <mist/components.h>
#include <mist/light.h>
#include <mist/model.h>
#include <mist/pointer.h>
#include <mist/scene.h>
#include <mist/style.h>
#include <mist/ui.h>

#include <SDL3/SDL_scancode.h>

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace mist {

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
    Input input;
    Audio audio;
    TouchControls controls;
    Ui ui; // for Scene::draw

    // Shows a new scene, made from these arguments, in place of the current one: before the
    // next update, so what is running now is still finished.
    //     engine.go_to<Level>(session, 2);
    template <class S, class... Args>
    void go_to(Args&&... args) {
        go_to(std::make_unique<S>(std::forward<Args>(args)...));
    }
    void go_to(std::unique_ptr<Scene> scene);
    void quit();

    // Files are relative to the game's assets/ directory, and stay loaded as long as the game
    // runs. Scene has the same functions for what only one scene needs. Loading a file again
    // costs nothing. A file that is missing or broken ends the game with a message.
    //
    // A default handle, such as Texture{}, stands for nothing and may be used anywhere.
    Texture load_texture(const std::string& path, Filter filter = Filter::Nearest); // a PNG
    // `rgba` holds width * height sRGB pixels, 4 bytes each, top row first.
    Texture create_texture(int width, int height, const uint8_t* rgba, Filter filter = Filter::Nearest);
    // A static model from a .glb or .gltf file, with its textures.
    Model load_model(const std::string& path);
    // WAV, MP3 or FLAC, decoded at once. Mono is best for sounds in the world.
    Sound load_sound(const std::string& path);
    // The same for long pieces, which are kept compressed and decoded while they play.
    // MP3 can leave a short gap where it loops; WAV and FLAC do not.
    Music load_music(const std::string& path);
    // A .ttf. The first one is used wherever no font is named.
    Font load_font(const std::string& path);
    // Load shaders/<name>.surface.slang and shaders/<name>.effect.slang of the game, which
    // the build has compiled. See shaders/mist/ in the engine for what they can use.
    SurfaceShader load_surface(const std::string& name);
    EffectShader load_effect(const std::string& name);

    // Draws something that is not an entity, for one frame. Call from Scene::draw.
    void draw(const Transform& transform, const Sprite& sprite);
    void draw(const Transform& transform, const Mesh& mesh);
    void draw(const Transform& transform, const PointLight& light);
    // Where a point in the world is on the screen, in UI units, to put a name or a number
    // there. Set the camera first. Nothing if the point is behind the camera.
    std::optional<vec2> to_ui(vec3 point) const;

    ~Engine();

private:
    friend struct Internal;
    struct Impl;
    explicit Engine(Renderer& renderer);
    std::unique_ptr<Impl> impl_;
};

// The game as a whole. Its members live as long as it runs.
class Game {
public:
    virtual ~Game() = default;
    virtual void configure(Config&) {}
    // Loads what all scenes need and goes to the first one.
    virtual void init(Engine&) = 0;
};

std::unique_ptr<Game> create_game(); // defined by MIST_GAME

} // namespace mist

#define MIST_GAME(Type) \
    std::unique_ptr<mist::Game> mist::create_game() { return std::make_unique<Type>(); }
