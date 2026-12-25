// Everything here is checked by measuring what comes out of the mixer, one update at a
// time and without a device, except for the tests of threads at the end.
#include <mist/audio.h>

#include "internal.h"
#include "test.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <numbers>
#include <stdexcept>
#include <thread>

using namespace mist;

namespace {

using Bytes = std::vector<uint8_t>;

Bytes file(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("no file " + path.string());
    return {std::istreambuf_iterator<char>(in), {}};
}

Bytes wav(const std::vector<int16_t>& samples, int channels, int rate) {
    Bytes out;
    auto put = [&](const void* data, size_t size) {
        const auto* bytes = static_cast<const uint8_t*>(data);
        out.insert(out.end(), bytes, bytes + size);
    };
    auto u32 = [&](uint32_t v) { put(&v, 4); };
    auto u16 = [&](int v) { const uint16_t n = uint16_t(v); put(&n, 2); };
    const uint32_t size = uint32_t(samples.size() * 2);
    put("RIFF", 4), u32(36 + size), put("WAVEfmt ", 8), u32(16);
    u16(1), u16(channels), u32(uint32_t(rate)), u32(uint32_t(rate * channels * 2)), u16(channels * 2), u16(16);
    put("data", 4), u32(size), put(samples.data(), size);
    return out;
}

Bytes tone(float seconds, float hertz, float amplitude, int rate = 48000) {
    std::vector<int16_t> s(size_t(std::lround(seconds * float(rate))));
    for (size_t i = 0; i < s.size(); ++i)
        s[i] = int16_t(std::lround(32767 * amplitude * std::sin(2 * std::numbers::pi * hertz * double(i) / rate)));
    return wav(s, 1, rate);
}

// The same value throughout, so that the output shows the gain at every moment.
Bytes flat(float seconds, float value) {
    return wav(std::vector<int16_t>(size_t(seconds * 48000), int16_t(value * 32767)), 1, 48000);
}

struct Range {
    size_t from, to; // in frames
};

struct Rig {
    World world;
    Audio audio;
    std::vector<float> out;
    Listener camera;

    Rig() {
        Internal::start(audio, {.tap = [this](const float* s, uint32_t frames) { out.insert(out.end(), s, s + frames * 2); }});
    }
    void step(int updates = 1) {
        for (int i = 0; i < updates; ++i) Internal::step(audio, world, camera);
    }
    Sound add(const Bytes& bytes) {
        return Internal::load_sound(audio, bytes, "x");
    }
    Music add_music(const Bytes& bytes) {
        return Internal::load_music(audio, bytes, "x");
    }
    size_t frames() const { return out.size() / 2; }

    // Of the last update, by channel.
    float level(int channel = 0) const {
        double sum = 0;
        for (size_t i = frames() - kFramesPerStep; i < frames(); ++i) sum += out[i * 2 + size_t(channel)] * out[i * 2 + size_t(channel)];
        return float(std::sqrt(sum / kFramesPerStep));
    }
    // The largest change between two samples: clicks are large ones.
    float jump(Range r) const {
        float most = 0;
        for (size_t i = r.from + 1; i < r.to; ++i)
            most = std::max(most, std::abs(out[i * 2] - out[i * 2 - 2]));
        return most;
    }
};

bool close_to(float a, float b, float tolerance = 0.01f) { return std::abs(a - b) <= tolerance; }

template <class F>
std::string error_of(F&& f) {
    try {
        f();
    } catch (const std::exception& e) {
        return e.what();
    }
    return "";
}

} // namespace

TEST(sounds_load_from_wav_mp3_and_flac) {
    const std::filesystem::path data = TEST_DATA;
    for (const char* name : {"tone.mp3", "tone.flac"}) {
        Rig r;
        r.audio.play(r.add(file(data / name)));
        r.audio.play_music(r.add_music(file(data / name)), 0);
        r.audio.effects_volume = 0;
        r.step(20);
        CHECK(close_to(r.level(), 16000 / 32768.0f / std::sqrt(2.0f), 0.02f)); // streamed
        r.audio.effects_volume = 1;
        r.audio.music_volume = 0;
        r.step(5);
        CHECK(close_to(r.level(), 16000 / 32768.0f / std::sqrt(2.0f), 0.02f)); // decoded at once
        r.step(15);
        CHECK(r.level() == 0); // half a second is over, and what MP3 adds to it
    }
}

TEST(a_sound_plays_from_the_first_sample_and_ends) {
    Rig r;
    const Voice v = r.audio.play(r.add(flat(0.05f, 0.5f)));
    CHECK(r.audio.playing(v));
    r.step(5);
    CHECK(close_to(r.out[2], 0.5f)); // the resampler holds back one sample
    CHECK(close_to(r.out[2 * 2399], 0.5f) && close_to(r.out[2 * 2399 + 1], 0.5f));
    CHECK(r.out[2 * 2402] == 0);
    CHECK(!r.audio.playing(v));
}

TEST(stereo_and_other_rates) {
    Rig r;
    std::vector<int16_t> s;
    for (int i = 0; i < 22050; ++i) s.push_back(16384), s.push_back(-8192);
    r.audio.play(r.add(wav(s, 2, 22050)));
    r.step(30);
    CHECK(close_to(r.out[30000], 0.5f) && close_to(r.out[30001], -0.25f));
    r.step(29);
    CHECK(r.level() > 0.1f); // a second long, not half
    r.step(2);
    CHECK(r.level() == 0);
    std::vector<int16_t> surround(4 * 4800, 8192);
    r.audio.play(r.add(wav(surround, 4, 48000)));
    r.step();
    CHECK(r.level() > 0.1f);
}

TEST(files_that_cannot_be_played_are_refused) {
    Rig r;
    const Bytes good = tone(0.1f, 440, 0.5f);
    const Bytes text(1000, 'x'), empty, header(good.begin(), good.begin() + 20), silent = wav({}, 1, 48000);
    for (const Bytes& bad : {text, empty, header, silent}) {
        CHECK(error_of([&] { r.add(bad); }).find("cannot load sound 'x'") == 0);
        CHECK(error_of([&] { r.add_music(bad); }).find("cannot load music 'x'") == 0);
    }
    // One cut short plays as far as it goes.
    const Voice v = r.audio.play(r.add(Bytes(good.begin(), good.begin() + 2000)));
    r.step(5);
    CHECK(!r.audio.playing(v));
    for (int i = 0; i < 200; ++i) { // damaged in any way: refused or played, but no crash
        Bytes bad = file(std::filesystem::path(TEST_DATA) / (i % 2 ? "tone.mp3" : "tone.flac"));
        for (int n = 0; n < 5; ++n) bad[size_t(i * 7919 + n * 104729) % bad.size()] ^= uint8_t(37 * (i + n) + 1);
        error_of([&] {
            r.audio.play_music(r.add_music(bad), 0);
            r.audio.play(r.add(bad));
            r.step(2);
        });
    }
}

TEST(volume_and_pitch) {
    Rig r;
    const Sound s = r.add(flat(1, 0.5f));
    const Voice v = r.audio.play(s, {.volume = 0.5f, .pitch = 2});
    r.step(2);
    CHECK(close_to(r.level(), 0.25f));
    r.audio.set_volume(v, 1);
    r.step(3);
    CHECK(close_to(r.level(), 0.5f));
    CHECK(r.jump({10, r.frames()}) < 0.002f); // smooth
    r.step(26);
    CHECK(!r.audio.playing(v)); // over in half the time
    // Not even nonsense may spoil the mix.
    for (const float bad : {NAN, INFINITY, -INFINITY, -1.0f, 0.0f}) {
        r.audio.play(s, {.volume = bad});
        r.audio.play(s, {.volume = 0, .pitch = bad});
        r.audio.play_at(s, vec3(bad), {.volume = 0.1f, .min_distance = bad, .max_distance = bad});
    }
    r.audio.master_volume = NAN;
    r.step(5);
    r.audio.master_volume = 1;
    r.step(100);
    CHECK(std::all_of(r.out.begin(), r.out.end(), [](float x) { return std::isfinite(x); }));
    r.audio.play(s);
    r.step(2);
    CHECK(close_to(r.level(), 0.5f));
}

TEST(volume_groups) {
    Rig r;
    r.audio.play(r.add(flat(5, 0.25f)));
    r.audio.play_music(r.add_music(flat(5, 0.5f)), 0);
    r.step(3);
    CHECK(close_to(r.level(), 0.75f));
    r.audio.music_volume = 0.5f;
    r.step(3);
    CHECK(close_to(r.level(), 0.5f));
    r.audio.effects_volume = 0;
    r.step(3);
    CHECK(close_to(r.level(), 0.25f));
    r.audio.master_volume = 0.5f;
    r.step(3);
    CHECK(close_to(r.level(), 0.125f));
    CHECK(r.jump({10, r.frames()}) < 0.002f);
}

TEST(stale_handles_do_nothing) {
    Rig r;
    const Sound beep = r.add(flat(0.02f, 0.5f)), drone = r.add(flat(5, 0.25f));
    const Voice old = r.audio.play(beep);
    r.step(3);
    const Voice now = r.audio.play(drone);
    CHECK(now.index == old.index); // the same place, so this does test something
    r.audio.stop(old);
    r.audio.pause(old);
    r.audio.set_volume(old, 0);
    r.audio.set_position(old, vec3(1000));
    r.step(3);
    CHECK(!r.audio.playing(old) && r.audio.playing(now));
    CHECK(close_to(r.level(), 0.25f));
    CHECK(!r.audio.playing({}) && !r.audio.playing({7, 0}));
    r.audio.stop({});
    CHECK(!r.audio.playing(r.audio.play({}))); // no sound at all
}

TEST(stop_fades_instead_of_clicking) {
    Rig r;
    const Sound drone = r.add(flat(5, 0.5f));
    r.audio.play(drone);
    const Voice v = r.audio.play(drone);
    r.step(3);
    size_t from = r.frames();
    r.audio.stop(v);
    CHECK(!r.audio.playing(v));
    r.step(3);
    CHECK(close_to(r.level(), 0.5f) && r.jump({from - 1, r.frames()}) < 0.002f);

    const Voice slow = r.audio.play(drone);
    r.step(3);
    r.audio.stop(slow, 1);
    r.step(30);
    CHECK(close_to(r.level(), 0.75f, 0.03f));
    r.step(32);
    CHECK(close_to(r.level(), 0.5f));
}

TEST(pause_keeps_the_place) {
    Rig r;
    std::vector<int16_t> ramp(48000);
    for (size_t i = 0; i < ramp.size(); ++i) ramp[i] = int16_t(i / 2);
    const Voice v = r.audio.play(r.add(wav(ramp, 1, 48000)));
    r.step(10);
    r.audio.pause(v);
    r.step(3);
    CHECK(r.level() == 0 && r.audio.playing(v));
    r.step(100);
    r.audio.resume(v);
    r.step(3);
    CHECK(close_to(r.out.back(), 13.0f * 800 / 2 / 32768, 0.02f)); // not a hundred updates later
    r.audio.pause(v); // and at once back, before it has fallen silent
    r.audio.resume(v);
    r.step(3);
    CHECK(close_to(r.out.back(), 16.0f * 800 / 2 / 32768, 0.02f));
    CHECK(r.jump({10, r.frames()}) < 0.002f);

    const Voice w = r.audio.play(r.add(flat(1, 0.5f))); // paused before it was heard
    r.audio.stop(v);
    r.audio.pause(w);
    r.step(5);
    CHECK(r.level() == 0);
    r.audio.resume(w);
    r.step();
    CHECK(close_to(r.out.back(), 0.5f));
}

TEST(pausing_effects_leaves_music_and_the_menu) {
    Rig r;
    const Sound drone = r.add(flat(5, 0.25f));
    const Voice v = r.audio.play(drone);
    const Voice own = r.audio.play(drone);
    const Entity lamp = r.world.create(Transform{}, SoundSource{.sound = drone});
    r.audio.play_music(r.add_music(flat(5, 0.125f)), 0);
    r.audio.pause(own);
    r.step(3);
    r.audio.pause_effects();
    r.world.create(Transform{}, SoundSource{.sound = drone}); // waits too
    r.step(3);
    CHECK(close_to(r.level(), 0.125f));
    r.audio.play(r.add(flat(0.1f, 0.5f)));
    r.step(2);
    CHECK(close_to(r.level(), 0.625f));
    r.step(10);
    r.world.destroy(lamp);
    r.audio.resume_effects();
    r.step(3);
    CHECK(close_to(r.level(), 0.125f + 0.25f + 0.25f * 0.7071f)); // straight ahead is -3 dB
    CHECK(r.audio.playing(v) && r.audio.playing(own));
}

TEST(the_quietest_gives_way) {
    Rig r;
    const Sound s = r.add(flat(5, 0.01f));
    std::vector<Voice> voices;
    for (int i = 0; i < 32; ++i) voices.push_back(r.audio.play(s, {.volume = i == 20 ? 0.5f : 1}));
    CHECK(!r.audio.playing(r.audio.play(s, {.volume = 0.25f}))); // quieter than all
    CHECK(r.audio.playing(voices[20]));
    const Voice next = r.audio.play(s);
    CHECK(r.audio.playing(next) && !r.audio.playing(voices[20]));
    CHECK(r.audio.playing(r.audio.play(s)) && !r.audio.playing(voices[0])); // among equals the oldest
    CHECK(r.audio.playing(voices[1]));
    CHECK(!r.audio.playing(r.audio.play_at(s, {25, 0, 0})));
    r.step();
    CHECK(close_to(r.level(), 0.32f)); // no more than 32
    // Entities do not push each other out, and come in when there is room.
    const Entity e = r.world.create(Transform{}, SoundSource{.sound = s});
    r.step(3);
    CHECK(close_to(r.level(), 0.32f) && r.audio.playing(next));
    for (const Voice v : voices) r.audio.stop(v);
    r.step(3);
    CHECK(close_to(r.level(), 0.02f + 0.01f * 0.7071f, 0.001f));
    r.world.destroy(e);
}

TEST(sides_and_distance) {
    Rig r;
    const Sound s = r.add(flat(5, 0.5f));
    r.camera = {{100, 0, 50}, 0};
    auto hear = [&](vec3 from_listener) {
        const Voice v = r.audio.play_at(s, r.camera.position + from_listener);
        r.step(3);
        const vec2 heard(r.level(0), r.level(1));
        r.audio.stop(v);
        r.step(3);
        return heard;
    };
    const vec2 here = hear({0, 0, 0}), left = hear({-4, 0, 0}), right = hear({4, 0, 0});
    CHECK(close_to(here.x, here.y) && close_to(here.x, 0.5f * 0.7071f));
    CHECK(left.x > left.y * 4 && right.y > right.x * 4);
    CHECK(close_to(left.x, right.y));
    CHECK(close_to(glm::length(left), glm::length(here), 0.02f)); // no louder to the side
    const vec2 step_left = hear({-0.4f, 0, 0}); // hardly to the side at all
    CHECK(step_left.x > step_left.y && step_left.x < step_left.y * 1.3f);
    const vec2 front = hear({0, 0, -4}), behind = hear({0, 0, 4}), above = hear({0, 4, 0});
    CHECK(close_to(front.x, behind.x) && close_to(front.x, front.y) && close_to(front.x, above.x));
    CHECK(close_to(hear({0, 0, -17}).x, front.x / 2));
    CHECK(close_to(hear({0, 0, 24}).x, front.x * 6 / 26));
    CHECK(hear({0, 0, -31}) == vec2(0));

    r.camera.yaw = std::numbers::pi_v<float> / 2; // looking along -x: what was behind is now on the right
    CHECK(close_to(hear({0, 0, -4}).y, right.y));
    r.audio.listener = Listener{r.camera.position + vec3(0, 0, -20), 0}; // the game's own choice
    CHECK(close_to(hear({4, 0, -20}).y, right.y));
}

TEST(sound_sources_follow_and_stop) {
    Rig r;
    const Sound s = r.add(flat(0.5f, 0.5f)), other = r.add(flat(0.5f, 0.25f));
    const Entity e = r.world.create(Transform{.position = {-4, 0, 0}}, SoundSource{.sound = s});
    r.step(60); // it loops
    CHECK(r.level(0) > r.level(1) * 4);
    r.world.get<Transform>(e).position.x = 4;
    r.step(3);
    CHECK(r.level(1) > r.level(0) * 4);
    r.world.get<Transform>(e).position.x = 0;
    r.step(3);
    const float full = r.level();
    r.world.get<SoundSource>(e).volume = 0.5f;
    r.step(3);
    CHECK(close_to(r.level(), full / 2));
    r.world.get<SoundSource>(e) = {.sound = other};
    r.step(3);
    CHECK(close_to(r.level(), full / 2));

    r.world.remove<SoundSource>(e);
    r.step(3);
    CHECK(r.level() == 0);
    r.world.add(e, SoundSource{.sound = s});
    r.step(3);
    CHECK(close_to(r.level(), full));
    r.world.remove<Transform>(e);
    r.step(3);
    CHECK(r.level() == 0);
    r.world.add(e, Transform{});
    r.step(3);
    CHECK(close_to(r.level(), full));
    // Destroyed, and its index reused by one that hums too, within the same update.
    r.world.destroy(e);
    const Entity next = r.world.create(Transform{}, SoundSource{.sound = other});
    CHECK(next.index == e.index);
    r.step(3);
    CHECK(close_to(r.level(), full / 2));
    // A copy on another entity is a sound of its own.
    const Entity copy = r.world.create(Transform{}, SoundSource(r.world.get<SoundSource>(next)));
    r.step(3);
    CHECK(close_to(r.level(), full));
    r.world.destroy(next);
    r.step(3);
    CHECK(close_to(r.level(), full / 2));
    r.world.get<Transform>(copy).position.z = 100; // out of earshot and back
    r.step(3);
    CHECK(r.level() == 0);
    r.world.get<Transform>(copy).position.z = 0;
    r.step(3);
    CHECK(close_to(r.level(), full / 2));
    r.world.get<SoundSource>(copy).sound = {};
    r.step(3);
    CHECK(r.level() == 0);
    CHECK(r.jump({0, r.frames()}) < 0.004f); // and never a click

    r.world.create(Transform{}, SoundSource{.sound = s, .loop = false});
    r.step(20);
    CHECK(r.level() > 0.1f);
    r.step(60);
    CHECK(r.level() == 0); // once is once
}

TEST(music_loops_without_a_seam) {
    for (const bool flac : {false, true}) {
        Rig r;
        const Bytes bytes = flac ? file(std::filesystem::path(TEST_DATA) / "tone.flac") : tone(0.5f, 440, 0.5f, 22050);
        r.audio.play_music(r.add_music(bytes), 0);
        r.step(120);
        CHECK(r.jump({0, r.frames()}) < 0.5f * 2 * 3.1416f * 440 / 48000 * 1.1f); // no steeper than the wave itself
        CHECK(r.level() > 0.3f);
        r.audio.play_music({}, 0);
        r.step(3);
        CHECK(r.level() == 0 && r.audio.music() == Music{});
    }
}

TEST(music_fades) {
    Rig r;
    // Different heights tell the two apart when both are heard.
    const Music a = r.add_music(flat(20, 0.5f)), b = r.add_music(flat(20, -0.5f));
    r.audio.play_music(a, 1);
    CHECK(r.audio.music() == a);
    r.step(30);
    CHECK(close_to(r.level(), 0.5f * std::sin(0.25f * std::numbers::pi_v<float>), 0.02f));
    for (int i = 0; i < 40; ++i) {
        r.audio.play_music(a, 1); // on every update
        r.step();
    }
    CHECK(close_to(r.level(), 0.5f));
    r.audio.play_music(b, 1);
    r.step(30);
    CHECK(close_to(r.level(), 0, 0.02f)); // as loud as each other
    r.step(35);
    CHECK(close_to(r.out.back(), -0.5f));
    r.audio.play_music(a, 1);
    r.step(15);
    r.audio.play_music(b, 1); // changed its mind: what was fading out comes back
    r.step(20);
    CHECK(close_to(r.out.back(), -0.5f));
    r.audio.pause_music();
    r.step(3);
    CHECK(r.level() == 0 && r.audio.music() == b);
    r.audio.resume_music();
    r.step(3);
    CHECK(close_to(r.out.back(), -0.5f));
    r.audio.pause_music();
    r.step(3);
    r.audio.play_music(a, 0); // leaving a pause menu for the title
    r.step(3);
    CHECK(close_to(r.out.back(), 0.5f));
    r.audio.stop_music(1);
    CHECK(r.audio.music() == Music{});
    r.step(65);
    CHECK(r.level() == 0);

    r.audio.play_music(r.add_music(flat(0.1f, 0.5f)), 0, false);
    r.step(10);
    CHECK(r.level() == 0 && r.audio.music() == Music{});
}

TEST(recording_is_repeatable) {
    const auto dir = std::filesystem::temp_directory_path();
    const std::string path = (dir / ("mist_test_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".wav")).string();
    std::vector<Bytes> runs;
    for (int run = 0; run < 2; ++run) {
        {
            Rig r;
            const Sound s = r.add(tone(0.3f, 300, 0.4f, 22050));
            const Music m = r.add_music(tone(0.7f, 200, 0.4f, 22050));
            Internal::start(r.audio, {.device = AudioSettings::Device::Default, .record = path}); // the file wins
            r.audio.play_music(m);
            for (int i = 0; i < 4; ++i) r.world.create(Transform{.position = {i * 5, 0, 0}}, SoundSource{.sound = s});
            for (int i = 0; i < 60; ++i) {
                if (i % 7 == 0) r.audio.play(s, {.pitch = 1 + 0.1f * float(i % 5)});
                if (i == 30) Internal::suspend(r.audio), Internal::resume(r.audio);
                r.step();
            }
        }
        runs.push_back(file(path));
        std::filesystem::remove(path);
    }
    CHECK(runs[0].size() >= 60 * 800 * 4 + 44 && runs[0].size() < 60 * 800 * 4 + 200);
    CHECK(runs[0] == runs[1]);
    CHECK(std::any_of(runs[0].begin() + 1000, runs[0].end(), [](uint8_t b) { return b != 0; }));
    Rig r;
    CHECK(error_of([&] { Internal::start(r.audio, {.record = "/no/such/folder/x.wav"}); }).find("/no/such/folder") != std::string::npos);
}

// The null device mixes on a thread of its own, in real time.
TEST(suspend_and_resume_with_a_device) {
    using namespace std::chrono_literals;
    Rig r;
    Internal::start(r.audio, {.device = AudioSettings::Device::Null});
    const Voice v = r.audio.play(r.add(flat(0.3f, 0.5f)));
    std::this_thread::sleep_for(50ms);
    r.step();
    CHECK(r.audio.playing(v));
    Internal::suspend(r.audio);
    std::this_thread::sleep_for(400ms);
    CHECK(r.audio.playing(v)); // time stood still
    Internal::resume(r.audio);
    for (int i = 0; i < 200 && r.audio.playing(v); ++i) std::this_thread::sleep_for(10ms);
    CHECK(!r.audio.playing(v));
    Internal::suspend(r.audio);
    Internal::suspend(r.audio); // twice does no harm
    Internal::resume(r.audio);
    Internal::resume(r.audio);
}

TEST(a_missing_or_dying_device_changes_nothing) {
    for (const auto device : {AudioSettings::Device::Missing, AudioSettings::Device::Dead}) {
        Rig r;
        Internal::start(r.audio, {.device = device, .stall_ms = 30});
        const Sound s = r.add(flat(0.1f, 0.5f));
        for (int round = 0; round < 2; ++round) {
            const Voice v = r.audio.play(s);
            r.audio.play_music(r.add_music(flat(0.1f, 0.5f)), 0, false);
            CHECK(r.audio.playing(v));
            for (int i = 0; i < 100 && (r.audio.playing(v) || r.audio.music() != Music{}); ++i) {
                r.step();
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
            CHECK(!r.audio.playing(v) && r.audio.music() == Music{});
            Internal::suspend(r.audio);
            Internal::resume(r.audio);
        }
    }
}

TEST(the_game_and_the_mixing_thread_do_not_race) {
    Rig r;
    Internal::start(r.audio, {.device = AudioSettings::Device::Null});
    std::vector<Sound> sounds{r.add(tone(0.01f, 440, 0.1f)), r.add(tone(0.2f, 300, 0.1f, 22050))};
    std::vector<Music> pieces{r.add_music(tone(0.1f, 200, 0.1f)),
                              r.add_music(file(std::filesystem::path(TEST_DATA) / "tone.mp3"))};
    std::vector<Voice> voices(64);
    std::vector<Entity> entities(8);
    uint32_t seed = 1;
    auto pick = [&](size_t n) { return (seed = seed * 1664525 + 1013904223, seed >> 8) % n; };
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(700);
    for (int i = 0; std::chrono::steady_clock::now() < end; ++i) {
        for (int n = 0; n < 6; ++n) {
            Voice& v = voices[pick(voices.size())];
            switch (pick(8)) {
            case 0: r.audio.stop(v, float(pick(3)) * 0.01f); break;
            case 1: r.audio.pause(v); break;
            case 2: r.audio.resume(v); break;
            case 3: r.audio.set_volume(v, float(pick(10)) * 0.1f); break;
            case 4: r.audio.set_pitch(v, 0.5f + float(pick(10)) * 0.1f); break;
            case 5: r.audio.set_position(v, vec3(float(pick(40)))); break;
            case 6: v = r.audio.play(sounds[pick(sounds.size())], {.loop = pick(3) == 0}); break;
            case 7: v = r.audio.play_at(sounds[pick(sounds.size())], vec3(float(pick(40))), {.loop = pick(3) == 0});
            }
        }
        Entity& e = entities[pick(entities.size())];
        r.world.destroy(e);
        e = r.world.create(Transform{}, SoundSource{.sound = sounds[pick(sounds.size())], .loop = pick(2) == 0});
        if (i % 5 == 0) r.audio.play_music(pieces[pick(pieces.size())], float(pick(3)) * 0.02f);
        if (i % 31 == 0) r.audio.pause_music();
        if (i % 37 == 0) r.audio.resume_music();
        if (i % 41 == 0) r.audio.pause_effects();
        if (i % 43 == 0) r.audio.resume_effects();
        if (i % 40 == 0) sounds.push_back(r.add(tone(0.05f, 500, 0.1f))); // loading while others play
        if (i % 60 == 0) Internal::suspend(r.audio), Internal::resume(r.audio);
        r.audio.master_volume = float(pick(10)) * 0.1f;
        r.step();
        if (i % 3 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

TEST(unloaded_sounds_are_heard_to_their_end_but_not_played_again) {
    Rig r;
    const Sound first = r.add(flat(0.5f, 0.5f));
    const Voice v = r.audio.play(first);
    r.step(3);
    Internal::unload(r.audio, first);
    const Sound second = r.add(flat(0.5f, 0.25f)); // takes the place of the first
    CHECK(second.id != first.id);
    r.step(3);
    CHECK(r.audio.playing(v) && close_to(r.level(), 0.5f));
    r.audio.stop(v);
    r.step(3);
    CHECK(!r.audio.playing(r.audio.play(first)));
    CHECK(!r.audio.playing(r.audio.play({})));
    CHECK(r.audio.playing(r.audio.play(second)));
}

TEST(unloaded_music_fades_out) {
    Rig r;
    const Music m = r.add_music(flat(20, 0.5f));
    r.audio.play_music(m, 0);
    r.step(3);
    Internal::unload(r.audio, m);
    CHECK(r.audio.music() == Music{});
    r.step(10);
    CHECK(r.level() > 0.1f && r.level() < 0.5f);
    r.step(70);
    CHECK(r.level() == 0);
}

TEST(a_scene_takes_its_world_sounds_and_loops_along) {
    Rig r;
    const Sound s = r.add(flat(5, 0.1f));
    const Voice click = r.audio.play(s), loop = r.audio.play(s, {.loop = true}), there = r.audio.play_at(s, {});
    const Entity e = r.world.create(Transform{}, SoundSource{.sound = s});
    r.audio.pause_effects();
    r.audio.resume_effects();
    r.step(3);
    Internal::end_scene(r.audio);
    r.world.destroy(e);
    r.step(5);
    CHECK(r.audio.playing(click) && !r.audio.playing(loop) && !r.audio.playing(there));
    CHECK(close_to(r.level(), 0.1f));
}
