// Sound effects and music. Sounds play by themselves (Audio::play), at a place in the
// world (Audio::play_at) or from an entity (the SoundSource component).
#pragma once

#include <mist/components.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace mist {

// Handle to a short sound, from Engine::load_sound. The default handle plays nothing.
struct Sound {
    uint32_t id = 0;
};

// Handle to a piece of music, from Engine::load_music. The default handle is no music.
struct Music {
    uint32_t id = 0;
    bool operator==(const Music&) const = default;
};

// One playing of a sound. It may be kept and used after that has ended: it then refers
// to nothing, never to what plays in its place.
struct Voice {
    uint32_t index = UINT32_MAX;
    uint32_t generation = 0;
};

struct PlayOptions {
    float volume = 1; // 1 is as recorded
    float pitch = 1;  // 2 is an octave up and twice as fast
    bool loop = false;
    // For sounds in the world: full volume up to the first distance from the listener,
    // then evenly down to silence at the second.
    float min_distance = 4;
    float max_distance = 30;
};

// A sound that comes from an entity: a humming lamp, a waterfall. It plays from the
// entity's Transform, follows it, and stops when either component or the entity goes
// away. All of it may be changed at any time; another `sound` starts from its beginning.
struct SoundSource {
    Sound sound{};
    float volume = 1;
    float pitch = 1;
    bool loop = true; // false: plays once
    float min_distance = 4; // as in PlayOptions
    float max_distance = 30;
};

struct Listener {
    vec3 position{0};
    float yaw = 0; // which way it faces, as in Camera
};

struct AudioSettings;

// At most 32 sounds play at once, besides the music. One more takes the place of the
// quietest, counting its volume and distance, or of the oldest of those. If the new one
// is itself the quietest, it is not played.
class Audio {
public:
    // Take effect at the next update, without a click. Between 0 and 1, normally.
    float master_volume = 1;
    float effects_volume = 1;
    float music_volume = 1;

    // Where the game hears from. If unset, at the camera's target and facing as the camera
    // does: the camera itself stands so far back that everything would be quiet.
    std::optional<Listener> listener;

    // When a scene ends, its sounds in the world and all that loop stop. Others, such as
    // the click of the button that ended it, are heard to their end. Music that only this
    // scene had loaded fades out.
    Voice play(Sound sound, const PlayOptions& options = {});
    Voice play_at(Sound sound, vec3 position, const PlayOptions& options = {});

    // These do nothing if the voice has ended. A paused voice counts as playing.
    bool playing(Voice voice) const;
    void stop(Voice voice, float fade_seconds = 0);
    void pause(Voice voice);
    void resume(Voice voice);
    void set_volume(Voice voice, float volume);
    void set_pitch(Voice voice, float pitch);
    void set_position(Voice voice, vec3 position); // only for play_at

    // For a pause menu: holds every sound that is playing, those of entities included, but
    // not the music. Sounds played after that are heard, such as the menu's own.
    void pause_effects();
    void resume_effects();

    // Fades from what is playing to `music`. Does nothing if it is already the current
    // one, so it can be called on every update.
    void play_music(Music music, float fade_seconds = 1, bool loop = true);
    void stop_music(float fade_seconds = 1);
    void pause_music();
    void resume_music(); // so does play_music
    Music music() const; // the current one, if any; not one that is fading out

    Audio();
    ~Audio();

private:
    friend struct Internal;
    // The engine calls these. `name` is only used in errors.
    Sound load_sound(const std::vector<uint8_t>& file, const std::string& name);
    Music load_music(std::vector<uint8_t> file, const std::string& name);
    void unload(Sound sound);
    void unload(Music music);
    void start(const AudioSettings& settings);
    void step(World& world, const Listener& camera); // after each Scene::update
    void end_scene();
    void suspend(); // silent, and time stands still
    void resume();

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mist
