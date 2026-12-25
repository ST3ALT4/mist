// What the engine does with the public classes and games cannot. The classes make this
// struct their friend.
#pragma once

#include "audio_output.h"
#include "input_state.h"
#include "library.h"
#include "ui.h"

#include <mist/mist.h>

namespace mist {

struct Scene::Impl {
    Library* library = nullptr;
    Library::Owner files;
    bool frozen = false;
};

struct Engine::Impl {
    Library library;
    Library::Owner files; // for as long as the game runs
    std::unique_ptr<Scene> scene, next;
    bool quit = false;

    Impl(Renderer& renderer, Audio& audio) : library(renderer, audio) {}
};

struct Internal {
    using InputState = Input::Impl;
    using UiState = Ui::Impl;

    static Engine::Impl& of(Engine& engine) { return *engine.impl_; }
    static Input::Impl& of(Input& input) { return *input.impl_; }
    static const Input::Impl& of(const Input& input) { return *input.impl_; }
    static Ui::Impl& of(Ui& ui) { return *ui.impl_; }
    static Scene::Impl& of(Scene& scene) { return *scene.impl_; }
    static std::unique_ptr<Engine> make_engine(Renderer& renderer) {
        return std::unique_ptr<Engine>(new Engine(renderer));
    }

    // Moves the characters, then finds the touches.
    static void step(Collision& collision, float dt) { collision.step(dt); }
    static void use(Collision& collision, std::shared_ptr<SolidModels> models);

    static Sound load_sound(Audio& audio, const std::vector<uint8_t>& file, const std::string& name) {
        return audio.load_sound(file, name);
    }
    static Music load_music(Audio& audio, std::vector<uint8_t> file, const std::string& name) {
        return audio.load_music(std::move(file), name);
    }
    // A sound that is playing is heard to its end. Music fades out.
    static void unload(Audio& audio, Sound sound) { audio.unload(sound); }
    static void unload(Audio& audio, Music music) { audio.unload(music); }
    static void start(Audio& audio, const AudioSettings& settings) { audio.start(settings); }
    static void step(Audio& audio, World& world, const Listener& camera) { audio.step(world, camera); }
    static void end_scene(Audio& audio) { audio.end_scene(); }
    static void suspend(Audio& audio) { audio.suspend(); }
    static void resume(Audio& audio) { audio.resume(); }

    // Puts the next scene, if there is one, in the place of the current one.
    static void change_scene(Engine& engine);
};

// Puts everything Attached where it belongs, and destroys what has lost its parent. True if
// anything solid has changed.
bool follow(World& world);
// What the entity is attached to in the end: itself if to nothing.
Entity root_of(World& world, Entity entity);

// Sets the Sprite of every Animation.
void animate(World& world, float dt);

} // namespace mist
