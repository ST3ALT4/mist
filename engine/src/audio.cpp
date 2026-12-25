#include <mist/audio.h>

#include "audio_output.h"
#include "log.h"
#include "slots.h"

#include <miniaudio.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace mist {

namespace {

constexpr size_t kMaxVoices = 32;
constexpr uint32_t kChunk = 480;    // frames mixed at a time, 10 ms
constexpr uint32_t kDeclick = 480;  // frames over which a sound that is cut off fades out
constexpr float kMaxVolume = 16, kMinPitch = 1.0f / 16, kMaxPitch = 16;
constexpr ma_uint64 kNever = ~ma_uint64(0);

// Also turns NaN into `low`: a single one would stay in the mix for ever.
float clean(float v, float low, float high) { return v >= low ? std::min(v, high) : low; }

void require(ma_result r, const std::string& what) {
    if (r != MA_SUCCESS) throw std::runtime_error(what + ": " + ma_result_description(r));
}

// A short sound, decoded. Never changes once loaded, so the mixing thread may read it freely.
struct Samples {
    std::vector<int16_t> pcm;
    uint32_t channels = 0, rate = 0;
    uint64_t frames = 0;
};

// Something in the mix. Destroying it is safe while the mixing thread runs:
// ma_sound_uninit() waits until that is done with it.
struct Node {
    ma_sound sound{};
    bool attached = false;
    bool paused = false; // by the game
    bool held = false;   // by pause_effects()

    Node() = default;
    Node(const Node&) = delete;
    virtual ~Node() = default;

    void detach() {
        if (std::exchange(attached, false)) ma_sound_uninit(&sound);
    }

    bool heard() const { return ma_sound_get_time_in_pcm_frames(&sound) > 0; }

    // Fades out on the mixing thread, then stops. The stop is a chunk late in case one is
    // being mixed right now, which would otherwise cut the fade short.
    void halt(uint64_t fade_frames) {
        if (!heard()) {
            ma_sound_stop(&sound);
            return;
        }
        ma_sound_set_fade_in_pcm_frames(&sound, -1, 0, fade_frames);
        ma_sound_set_stop_time_in_pcm_frames(
            &sound, ma_engine_get_time_in_pcm_frames(ma_sound_get_engine(&sound)) + fade_frames + kChunk);
    }

    void go_on() {
        ma_sound_set_fade_in_pcm_frames(&sound, -1, 1, kDeclick);
        ma_sound_set_stop_time_in_pcm_frames(&sound, kNever);
        ma_sound_start(&sound);
    }

    void set_pause(bool Node::* reason, bool on) {
        const bool was = paused || held;
        this->*reason = on;
        const bool is = paused || held;
        if (is && !was) halt(kDeclick);
        if (was && !is) go_on();
    }

    // miniaudio applies the first volume it is given at once and smooths the later ones,
    // but does not notice being given the 1 it starts with.
    void set_first_volume(float volume) { ma_sound_set_volume(&sound, volume == 1 ? 0.99999f : volume); }
};

struct Playing : Node {
    std::shared_ptr<const Samples> samples; // may be unloaded meanwhile
    ma_audio_buffer_ref source{};
    bool in_world = false;
    vec3 position{0};
    float volume = 1, min_distance = 0, max_distance = 0;
    float even = 1; // see Audio::Impl::place
    uint64_t order = 0; // of starting

    ~Playing() override {
        detach();
        ma_audio_buffer_ref_uninit(&source);
    }
};

struct Track : Node {
    Music music;
    std::shared_ptr<const std::vector<uint8_t>> file;
    ma_decoder decoder{}; // only touched by the mixing thread once attached
    bool has_decoder = false;
    float level = 0; // 0 to 1, how far it is faded in
    float change = 0; // of the level, per update

    ~Track() override {
        detach();
        if (has_decoder) ma_decoder_uninit(&decoder);
    }
};

struct Emitter {
    Entity entity;
    Sound sound;
    Voice voice;
    bool started = false;
    uint64_t seen = 0; // the last update that found the component
};

struct Decoder {
    ma_decoder decoder;
    ma_uint32 channels = 0, rate = 0;

    Decoder(const std::vector<uint8_t>& bytes, const std::string& name, ma_format format) {
        ma_decoder_config config = ma_decoder_config_init(format, 0, 0);
        ma_result r = ma_decoder_init_memory(bytes.data(), bytes.size(), &config, &decoder);
        if (r != MA_SUCCESS) throw std::runtime_error(name + ": not a WAV, MP3 or FLAC file, or a broken one");
        ma_decoder_get_data_format(&decoder, nullptr, &channels, &rate, nullptr, 0);
        if (channels > kChannels) { // mixed down to stereo
            ma_decoder_uninit(&decoder);
            config.channels = channels = kChannels;
            require(ma_decoder_init_memory(bytes.data(), bytes.size(), &config, &decoder), name);
        }
    }
    ~Decoder() { ma_decoder_uninit(&decoder); }
    Decoder(const Decoder&) = delete;
};

} // namespace

struct Audio::Impl {
    ma_engine engine{};
    ma_sound_group master{}, effects{}, music{};
    Slots<std::shared_ptr<const Samples>> sounds;
    Slots<std::shared_ptr<const std::vector<uint8_t>>> pieces; // of music, as in their files

    struct Slot {
        std::unique_ptr<Playing> playing;
        uint32_t generation = 0;
    };
    std::array<Slot, kMaxVoices> slots;
    std::vector<std::unique_ptr<Track>> tracks; // the current one is last, if `current` is set
    std::vector<std::unique_ptr<Node>> fading;  // stopped, and only here until that is no longer heard
    std::unordered_map<uint32_t, Emitter> emitters; // by entity index
    Listener ears;
    bool current = false, effects_held = false, music_paused = false;
    uint64_t started = 0, updates = 0;

    std::unique_ptr<AudioOutput> output; // last, so that nothing mixes while the rest is destroyed

    Impl() {
        ma_engine_config config = ma_engine_config_init();
        config.noDevice = true; // AudioOutput has it
        config.channels = kChannels;
        config.sampleRate = kSampleRate;
        config.gainSmoothTimeInFrames = kChunk;
        config.defaultVolumeSmoothTimeInPCMFrames = kFramesPerStep; // volumes are set once per update
        require(ma_engine_init(&config, &engine), "cannot start the sound mixer");
        add_group(master, nullptr);
        add_group(effects, &master);
        add_group(music, &master);
        output = std::make_unique<AudioOutput>(mixer(), AudioSettings{});
    }

    ~Impl() {
        output.reset();
        fading.clear();
        tracks.clear();
        for (Slot& slot : slots) slot.playing.reset();
        for (ma_sound_group* group : {&music, &effects, &master}) ma_sound_group_uninit(group);
        ma_engine_uninit(&engine);
    }

    void add_group(ma_sound_group& group, ma_sound_group* parent) {
        require(ma_sound_group_init(&engine, MA_SOUND_FLAG_NO_PITCH | MA_SOUND_FLAG_NO_SPATIALIZATION, parent, &group),
                "cannot start the sound mixer");
        ma_sound_group_set_volume(&group, 0.99999f); // see Node::set_first_volume
    }

    AudioOutput::Mix mixer() {
        return [this](float* out, uint32_t frames) {
            for (uint32_t n = 0; frames > 0; frames -= n, out += n * kChannels) {
                n = std::min(frames, kChunk);
                ma_engine_read_pcm_frames(&engine, out, n, nullptr);
            }
        };
    }

    // Creates the ma_sound of `node`, not started yet.
    bool attach(Node& node, ma_data_source* source, ma_sound_group& group, ma_uint32 flags, bool loop) {
        ma_sound_config config = ma_sound_config_init_2(&engine);
        config.pDataSource = source;
        config.pInitialAttachment = &group;
        config.flags = flags;
        config.isLooping = loop;
        node.attached = ma_sound_init_ex(&engine, &config, &node.sound) == MA_SUCCESS;
        return node.attached;
    }

    void retire(std::unique_ptr<Node> node, uint64_t fade_frames) {
        if (node->paused || node->held || !node->heard()) return; // silent already
        node->halt(std::max<uint64_t>(fade_frames, kDeclick));
        fading.push_back(std::move(node));
    }

    // ---- effects

    Playing* find(Voice v) const {
        return v.index < slots.size() && slots[v.index].generation == v.generation ? slots[v.index].playing.get()
                                                                                   : nullptr;
    }

    std::unique_ptr<Playing> release(Slot& slot) {
        ++slot.generation;
        return std::move(slot.playing);
    }

    void stop(Voice v, uint64_t fade_frames) {
        if (find(v)) retire(release(slots[v.index]), fade_frames);
    }

    float distance(vec3 at) const {
        const float d = glm::distance(at, ears.position);
        return std::isfinite(d) ? d : 1e9f; // nowhere: too far to be heard
    }

    static std::pair<float, float> range(float min_distance, float max_distance) {
        const float near_by = clean(min_distance, 0.01f, 1e6f);
        return {near_by, clean(max_distance, near_by + 0.01f, 2e6f)};
    }

    // How loud it arrives, to choose what gives way.
    float loudness(float volume, bool in_world, vec3 at, float min_distance, float max_distance) const {
        volume = clean(volume, 0, kMaxVolume);
        if (!in_world) return volume;
        const auto [near_by, far_off] = range(min_distance, max_distance);
        return volume * std::clamp((far_off - distance(at)) / (far_off - near_by), 0.0f, 1.0f);
    }
    float loudness(const Playing& p) const {
        return loudness(p.volume, p.in_world, p.position, p.min_distance, p.max_distance);
    }

    // Tells miniaudio where the sound is, seen from the listener. Taken as it is, that would
    // throw a sound from one ear to the other as the hero walks past it, so within the
    // distance of full volume it moves to the side only gradually.
    void place(Playing& p) {
        const auto [near_by, far_off] = range(p.min_distance, p.max_distance);
        const float d = clean(distance(p.position), 0.01f, 1e9f);
        float x = 0; // -1 is all the way to the left
        if (d < 1e9f) {
            const vec3 right(std::cos(ears.yaw), 0, -std::sin(ears.yaw));
            x = std::clamp(glm::dot(p.position - ears.position, right) / std::max(d, near_by), -1.0f, 1.0f);
        }
        ma_sound_set_min_distance(&p.sound, near_by);
        ma_sound_set_max_distance(&p.sound, far_off);
        ma_sound_set_position(&p.sound, x * d, 0, -std::sqrt(1 - x * x) * d);
        // miniaudio gives the ears (1 - x) / 2 and (1 + x) / 2, but at least 0.2, which is
        // 3 dB quieter in the middle than at the sides. This makes it even.
        p.even = 1 / glm::length(glm::max(vec2(1 - x, 1 + x) / 2.0f, vec2(0.2f)));
    }

    static float gain(const Playing& p) { return clean(p.volume, 0, kMaxVolume) * p.even; }

    Voice start(Sound sound, bool in_world, vec3 at, const PlayOptions& o, bool from_entity) {
        const std::shared_ptr<const Samples>* loaded = sounds.find(sound.id);
        if (!loaded) {
            if (sound.id) warn_once("a sound that is no longer loaded was to be played");
            return {};
        }
        size_t index = 0;
        while (index < slots.size() && slots[index].playing) ++index;
        if (index == slots.size()) {
            auto less = [&](const Slot& a, const Slot& b) {
                return std::pair(loudness(*a.playing), a.playing->order) <
                       std::pair(loudness(*b.playing), b.playing->order);
            };
            index = size_t(std::min_element(slots.begin(), slots.end(), less) - slots.begin());
            const float loud = loudness(o.volume, in_world, at, o.min_distance, o.max_distance);
            const float quietest = loudness(*slots[index].playing);
            // Entities ask again on every update, so among equals they must not push each other out.
            if (from_entity ? loud <= quietest : loud < quietest) return {};
            retire(release(slots[index]), kDeclick);
        }

        const Samples& samples = **loaded;
        auto p = std::make_unique<Playing>();
        p->samples = *loaded;
        ma_audio_buffer_ref_init(ma_format_s16, samples.channels, samples.pcm.data(), samples.frames, &p->source);
        p->source.sampleRate = samples.rate;
        // Loops of entities begin anywhere, or a row of the same torches would sound as one loud one.
        const bool anywhere = from_entity && o.loop;
        if (anywhere)
            ma_audio_buffer_ref_seek_to_pcm_frame(&p->source,
                                                  (started * 0x9E3779B1u & 0xFFFFFFFFu) * samples.frames >> 32);
        if (!attach(*p, &p->source, effects, in_world ? 0 : MA_SOUND_FLAG_NO_SPATIALIZATION, o.loop)) return {};
        p->in_world = in_world;
        p->position = at;
        p->volume = o.volume;
        p->min_distance = o.min_distance;
        p->max_distance = o.max_distance;
        p->order = started++;
        ma_sound_set_pitch(&p->sound, clean(o.pitch, kMinPitch, kMaxPitch));
        if (in_world) {
            ma_sound_set_positioning(&p->sound, ma_positioning_relative);
            ma_sound_set_attenuation_model(&p->sound, ma_attenuation_model_linear);
            ma_sound_set_doppler_factor(&p->sound, 0);
            place(*p);
        }
        p->set_first_volume(gain(*p));
        if (anywhere) ma_sound_set_fade_in_pcm_frames(&p->sound, 0, 1, kDeclick);
        ma_sound_start(&p->sound);
        slots[index].playing = std::move(p);
        return {uint32_t(index), slots[index].generation};
    }

    void update_source(Entity entity, const Transform& t, const SoundSource& s) {
        Emitter& it = emitters[entity.index];
        if (it.entity != entity || it.sound.id != s.sound.id) {
            stop(it.voice, kDeclick);
            it = {.entity = entity, .sound = s.sound};
        }
        it.seen = updates;
        const float loud = loudness(s.volume, true, t.position, s.min_distance, s.max_distance);
        if (Playing* p = find(it.voice)) {
            p->position = t.position;
            p->volume = s.volume;
            p->min_distance = s.min_distance;
            p->max_distance = s.max_distance;
            ma_sound_set_pitch(&p->sound, clean(s.pitch, kMinPitch, kMaxPitch));
            ma_sound_set_looping(&p->sound, s.loop);
            if (s.loop && loud == 0) stop(it.voice, kDeclick); // out of earshot: leaves its place to others
        } else if (!effects_held && (s.loop ? loud > 0 : !it.started)) {
            it.voice = start(s.sound, true, t.position,
                             {s.volume, s.pitch, s.loop, s.min_distance, s.max_distance}, true);
            it.started = true;
        }
    }

    // ---- music

    void add_track(Music which, float level, float change, bool loop) {
        auto t = std::make_unique<Track>();
        t->file = *pieces.find(which.id);
        const std::vector<uint8_t>& bytes = *t->file;
        t->music = which;
        t->level = level;
        t->change = change;
        ma_uint32 channels = 0;
        ma_decoder_config config = ma_decoder_config_init(ma_format_f32, 0, 0);
        t->has_decoder = ma_decoder_init_memory(bytes.data(), bytes.size(), &config, &t->decoder) == MA_SUCCESS;
        if (!t->has_decoder) return; // it could be read in load_music
        ma_decoder_get_data_format(&t->decoder, nullptr, &channels, nullptr, nullptr, 0);
        if (channels > kChannels) return;
        if (!attach(*t, &t->decoder, music, MA_SOUND_FLAG_NO_PITCH | MA_SOUND_FLAG_NO_SPATIALIZATION, loop)) return;
        t->set_first_volume(gain(*t));
        ma_sound_start(&t->sound);
        tracks.push_back(std::move(t));
        current = true;
    }

    // Two tracks that cross are as loud together as each is alone.
    static float gain(const Track& t) { return std::sin(t.level * std::numbers::pi_v<float> / 2); }

    void step_music() {
        if (music_paused) return;
        for (size_t i = 0; i < tracks.size();) {
            Track& t = *tracks[i];
            const bool leaving = !current || i + 1 < tracks.size();
            if (ma_sound_at_end(&t.sound) || (leaving && t.level <= 0)) {
                if (!leaving) current = false;
                retire(std::move(tracks[i]), kDeclick);
                tracks.erase(tracks.begin() + long(i));
                continue;
            }
            t.level = std::clamp(t.level + t.change, 0.0f, 1.0f);
            ma_sound_set_volume(&t.sound, gain(t));
            ++i;
        }
    }

    void fade_current(float change) {
        if (current) tracks.back()->change = -change;
        current = false;
    }

    void update(World& world) {
        ++updates;
        std::erase_if(fading, [](const std::unique_ptr<Node>& n) {
            return ma_sound_at_end(&n->sound) || !ma_sound_is_playing(&n->sound);
        });
        for (Slot& slot : slots) {
            if (!slot.playing) continue;
            if (ma_sound_at_end(&slot.playing->sound)) release(slot).reset();
        }
        world.each<const Transform, const SoundSource>(
            [&](Entity e, const Transform& t, const SoundSource& s) { update_source(e, t, s); });
        std::erase_if(emitters, [&](const auto& entry) {
            const bool gone = entry.second.seen != updates;
            if (gone) stop(entry.second.voice, kDeclick);
            return gone;
        });
        for (Slot& slot : slots) {
            if (!slot.playing) continue;
            if (slot.playing->in_world) place(*slot.playing);
            ma_sound_set_volume(&slot.playing->sound, gain(*slot.playing));
        }
        step_music();
    }
};

Audio::Audio() : impl_(std::make_unique<Impl>()) {}
Audio::~Audio() = default;

Sound Audio::load_sound(const std::vector<uint8_t>& file, const std::string& path) {
    const std::string name = "cannot load sound '" + path + "'";
    Decoder d(file, name, ma_format_s16);
    auto samples = std::make_unique<Samples>();
    samples->channels = d.channels;
    samples->rate = d.rate;
    constexpr uint64_t kBlock = 16384;
    for (ma_uint64 read = kBlock; read == kBlock; samples->frames += read) {
        samples->pcm.resize((samples->frames + kBlock) * d.channels);
        read = 0;
        ma_decoder_read_pcm_frames(&d.decoder, samples->pcm.data() + samples->frames * d.channels, kBlock, &read);
    }
    if (samples->frames == 0) throw std::runtime_error(name + ": there is no sound in it");
    samples->pcm.resize(samples->frames * d.channels);
    samples->pcm.shrink_to_fit();
    return {impl_->sounds.add(std::move(samples))};
}

Music Audio::load_music(std::vector<uint8_t> bytes, const std::string& path) {
    auto file = std::make_shared<const std::vector<uint8_t>>(std::move(bytes));
    const std::string name = "cannot load music '" + path + "'";
    Decoder d(*file, name, ma_format_f32);
    float frame[kChannels];
    ma_uint64 read = 0;
    ma_decoder_read_pcm_frames(&d.decoder, frame, 1, &read);
    if (read == 0) throw std::runtime_error(name + ": there is no sound in it");
    return {impl_->pieces.add(std::move(file))};
}

void Audio::unload(Sound sound) { impl_->sounds.take(sound.id); }

void Audio::unload(Music which) {
    if (which.id && music() == which) stop_music();
    impl_->pieces.take(which.id);
}

void Audio::end_scene() {
    for (Impl::Slot& slot : impl_->slots) {
        if (!slot.playing) continue;
        const Playing& p = *slot.playing;
        if (p.in_world || p.paused || p.held || ma_sound_is_looping(&p.sound))
            impl_->retire(impl_->release(slot), kDeclick);
    }
    impl_->emitters.clear(); // the next world has entities of the same numbers
    impl_->effects_held = false;
}

Voice Audio::play(Sound sound, const PlayOptions& options) { return impl_->start(sound, false, {}, options, false); }

Voice Audio::play_at(Sound sound, vec3 position, const PlayOptions& options) {
    return impl_->start(sound, true, position, options, false);
}

bool Audio::playing(Voice voice) const {
    const Playing* p = impl_->find(voice);
    return p && !ma_sound_at_end(&p->sound);
}

void Audio::stop(Voice voice, float fade_seconds) {
    impl_->stop(voice, uint64_t(clean(fade_seconds, 0, 3600) * float(kSampleRate)));
}

void Audio::pause(Voice voice) {
    if (Playing* p = impl_->find(voice)) p->set_pause(&Node::paused, true);
}

void Audio::resume(Voice voice) {
    if (Playing* p = impl_->find(voice)) p->set_pause(&Node::paused, false);
}

void Audio::set_volume(Voice voice, float volume) {
    if (Playing* p = impl_->find(voice)) p->volume = volume; // heard from the next update, as is the position
}

void Audio::set_pitch(Voice voice, float pitch) {
    if (Playing* p = impl_->find(voice)) ma_sound_set_pitch(&p->sound, clean(pitch, kMinPitch, kMaxPitch));
}

void Audio::set_position(Voice voice, vec3 position) {
    if (Playing* p = impl_->find(voice)) p->position = position;
}

void Audio::pause_effects() {
    impl_->effects_held = true;
    for (Impl::Slot& slot : impl_->slots)
        if (slot.playing) slot.playing->set_pause(&Node::held, true);
}

void Audio::resume_effects() {
    impl_->effects_held = false;
    for (Impl::Slot& slot : impl_->slots)
        if (slot.playing) slot.playing->set_pause(&Node::held, false);
}

void Audio::play_music(Music music, float fade_seconds, bool loop) {
    Impl& i = *impl_;
    if (!i.pieces.find(music.id)) {
        if (music.id) warn_once("music that is no longer loaded was to be played");
        stop_music(fade_seconds);
        return;
    }
    const float seconds = clean(fade_seconds, 0, 3600);
    const float change = seconds > 0 ? std::min(float(kFramesPerStep) / float(kSampleRate) / seconds, 1.0f) : 1.0f;
    if (i.music_paused) {
        // What was silent need not fade out.
        if (this->music() != music) {
            i.tracks.clear();
            i.current = false;
        }
        resume_music();
    }
    if (this->music() == music) return;
    i.fade_current(change);
    // One that is still fading out turns round instead of starting over.
    const auto old = std::find_if(i.tracks.begin(), i.tracks.end(), [&](const auto& t) { return t->music == music; });
    if (old != i.tracks.end()) {
        (*old)->change = change;
        ma_sound_set_looping(&(*old)->sound, loop);
        std::rotate(old, old + 1, i.tracks.end());
        i.current = true;
    } else {
        i.add_track(music, seconds > 0 ? 0.0f : 1.0f, change, loop);
    }
}

void Audio::stop_music(float fade_seconds) {
    const float seconds = clean(fade_seconds, 0, 3600);
    impl_->fade_current(seconds > 0 ? std::min(float(kFramesPerStep) / float(kSampleRate) / seconds, 1.0f) : 1.0f);
    if (impl_->music_paused) {
        impl_->tracks.clear();
        impl_->music_paused = false;
    }
}

void Audio::pause_music() {
    impl_->music_paused = true;
    for (auto& t : impl_->tracks) t->set_pause(&Node::paused, true);
}

void Audio::resume_music() {
    impl_->music_paused = false;
    for (auto& t : impl_->tracks) t->set_pause(&Node::paused, false);
}

Music Audio::music() const { return impl_->current ? impl_->tracks.back()->music : Music{}; }

void Audio::start(const AudioSettings& settings) {
    impl_->output.reset();
    impl_->output = std::make_unique<AudioOutput>(impl_->mixer(), settings);
}

void Audio::step(World& world, const Listener& camera) {
    impl_->ears = listener.value_or(camera);
    ma_sound_group_set_volume(&impl_->master, clean(master_volume, 0, kMaxVolume));
    ma_sound_group_set_volume(&impl_->effects, clean(effects_volume, 0, kMaxVolume));
    ma_sound_group_set_volume(&impl_->music, clean(music_volume, 0, kMaxVolume));
    impl_->update(world);
    impl_->output->step();
}

void Audio::suspend() { impl_->output->suspend(); }
void Audio::resume() { impl_->output->resume(); }

} // namespace mist
