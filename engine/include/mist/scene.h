// A part of a game with a world of its own: a level, a menu.
#pragma once

#include <mist/audio.h>
#include <mist/camera.h>
#include <mist/collision.h>
#include <mist/light.h>
#include <mist/model.h>
#include <mist/style.h>

#include <memory>
#include <string>

namespace mist {

class Engine;

// Shown by Engine::go_to, and destroyed when the next one is. What several scenes share is
// best kept in a struct that lives in the Game and is given to each scene's constructor.
class Scene {
public:
    static constexpr float dt = 1.0f / 60.0f; // seconds between updates

    World world;
    Collision collision{world};
    Camera camera;
    Sun sun;
    Style style; // how the scene is drawn; may be changed at any time

    Scene();
    virtual ~Scene();
    Scene(const Scene&) = delete;
    Scene& operator=(const Scene&) = delete;

    // Runs once, before the first update. Files can be loaded from here on, but not in the
    // constructor.
    virtual void init(Engine&) {}
    // Runs at a fixed 60 Hz whatever the display's refresh rate. After it returns,
    // and in the same step, the engine moves every Character and what is Attached,
    // then finds the touches, then sets the Sprite of every Animation, then moves the sounds.
    virtual void update(Engine&) {}
    // Runs once per displayed frame, before the engine draws every entity that has
    // a Transform and a Sprite, Mesh or PointLight. Move the camera and draw the UI here.
    // `alpha` in [0, 1) is how far time has moved from the previous update to the
    // current one: pass it to World::drawn_at() to find where an entity is drawn.
    virtual void draw(Engine&, float /*alpha*/) {}

    // These work as those of Engine do, but the files are unloaded with the scene, unless
    // the next scene has loaded them too.
    Texture load_texture(const std::string& path, Filter filter = Filter::Nearest);
    Texture create_texture(int width, int height, const uint8_t* rgba, Filter filter = Filter::Nearest);
    Model load_model(const std::string& path);
    Sound load_sound(const std::string& path);
    Music load_music(const std::string& path);
    // Shaders are small, and stay loaded as long as the game runs.
    SurfaceShader load_surface(const std::string& name);
    EffectShader load_effect(const std::string& name);

    // For a pause menu. Call it in every update that is to be skipped: the engine then moves
    // no characters, plays no animations, and holds the sounds that were playing, but not
    // the music. Collision::touches() stays as it was.
    void freeze();

private:
    friend struct Internal;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mist
