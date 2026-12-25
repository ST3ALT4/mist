#include "audio_output.h"

#include "log.h"

#include <miniaudio.h>

#include <array>
#include <chrono>
#include <stdexcept>

namespace mist {

namespace {

void log_message(void* opened, ma_uint32 level, const char* message) {
    // While opening, miniaudio tries one system after another and complains about each.
    if (level <= MA_LOG_LEVEL_WARNING && static_cast<std::atomic<bool>*>(opened)->load())
        warn(std::string("audio: ") + message);
}

void on_notification(const ma_device_notification* n) {
    if (n->type == ma_device_notification_type_rerouted) log("audio: moved to another output");
}

uint64_t milliseconds() {
    using namespace std::chrono;
    return uint64_t(duration_cast<std::chrono::milliseconds>(steady_clock::now().time_since_epoch()).count());
}

} // namespace

struct AudioOutput::Device {
    ma_log log{};
    std::atomic<bool> opened = false;
    ma_context context{};
    ma_device device{};
    bool has_log = false, has_context = false, has_device = false;

    ~Device() {
        opened = false;
        if (has_device) ma_device_uninit(&device); // waits for the callback to return
        if (has_context) ma_context_uninit(&context);
        if (has_log) ma_log_uninit(&log);
    }
};

struct AudioOutput::File {
    ma_encoder encoder{};
    bool open = false;
    ~File() {
        if (open) ma_encoder_uninit(&encoder); // writes the length into the header
    }
};

AudioOutput::AudioOutput(Mix mix, const AudioSettings& settings) : mix_(std::move(mix)), settings_(settings) {
    if (!settings_.record.empty()) {
        const ma_encoder_config config =
            ma_encoder_config_init(ma_encoding_format_wav, ma_format_s16, kChannels, kSampleRate);
        file_ = std::make_unique<File>();
        const ma_result r = ma_encoder_init_file(settings_.record.c_str(), &config, &file_->encoder);
        if (r != MA_SUCCESS)
            throw std::runtime_error("cannot write '" + settings_.record + "': " + ma_result_description(r));
        file_->open = true;
        settings_.device = AudioSettings::Device::None;
    }
    open();
}

AudioOutput::~AudioOutput() { close(); }

void AudioOutput::open() {
    if (settings_.device == AudioSettings::Device::None) return;
    auto d = std::make_unique<Device>();
    auto check = [](ma_result r) {
        if (r != MA_SUCCESS) log(std::string("audio: no usable device, going on without sound (") + ma_result_description(r) + ")");
        return r == MA_SUCCESS;
    };

    d->has_log = ma_log_init(nullptr, &d->log) == MA_SUCCESS;
    ma_log_register_callback(&d->log, ma_log_callback_init(log_message, &d->opened));
    ma_context_config context = ma_context_config_init();
    context.pLog = d->has_log ? &d->log : nullptr;

    // miniaudio's own list ends with the null device, which would hide that there is no sound.
    std::array<ma_backend, MA_BACKEND_COUNT> backends{ma_backend_null};
    size_t count = 1;
    if (settings_.device == AudioSettings::Device::Default) {
        ma_get_enabled_backends(backends.data(), backends.size(), &count);
        size_t kept = 0;
        for (size_t i = 0; i < count; ++i)
            if (backends[i] != ma_backend_null) backends[kept++] = backends[i];
        count = kept;
    } else if (settings_.device == AudioSettings::Device::Missing) {
        count = 0;
    }
    if (!check(ma_context_init(backends.data(), ma_uint32(count), &context, &d->context))) return;
    d->has_context = true;

    ma_device_config config = ma_device_config_init(ma_device_type_playback);
    config.playback.format = ma_format_f32;
    config.playback.channels = kChannels;
    config.sampleRate = kSampleRate;
    config.noPreSilencedOutputBuffer = true;
    config.aaudio.usage = ma_aaudio_usage_game;
    config.pUserData = this;
    config.notificationCallback = on_notification;
    config.dataCallback = [](ma_device* device, void* out, const void*, ma_uint32 frames) {
        AudioOutput& self = *static_cast<AudioOutput*>(device->pUserData);
        self.mix_(static_cast<float*>(out), frames);
        self.calls_.fetch_add(1, std::memory_order_relaxed);
    };
    if (!check(ma_device_init(&d->context, &config, &d->device))) return;
    d->has_device = true;
    if (settings_.device != AudioSettings::Device::Dead && !check(ma_device_start(&d->device))) return;
    d->opened = true;

    const auto& p = d->device.playback;
    log(std::string("audio: ") + ma_get_backend_name(d->context.backend) + ", " + p.name + ", " +
        std::to_string(p.internalSampleRate) + " Hz, up to " +
        std::to_string(1000 * p.internalPeriodSizeInFrames * p.internalPeriods / p.internalSampleRate) + " ms buffered");
    seen_calls_ = calls_.load(std::memory_order_relaxed);
    seen_at_ = milliseconds();
    device_ = std::move(d);
}

void AudioOutput::close() { device_.reset(); }

void AudioOutput::step() {
    if (device_) {
        const uint32_t calls = calls_.load(std::memory_order_relaxed);
        const uint64_t now = milliseconds();
        if (calls != seen_calls_) {
            seen_calls_ = calls;
            seen_at_ = now;
            reopened_ = false;
        } else if (now - seen_at_ > settings_.stall_ms) {
            log("audio: the device has stopped answering");
            close();
            if (!reopened_) open(); // once: opening may take long, and must not hold up the game again and again
            reopened_ = true;
        }
        if (device_) return;
    }
    float out[kFramesPerStep * kChannels];
    mix_(out, kFramesPerStep);
    if (settings_.tap) settings_.tap(out, kFramesPerStep);
    if (file_) {
        int16_t samples[kFramesPerStep * kChannels];
        ma_pcm_f32_to_s16(samples, out, kFramesPerStep * kChannels, ma_dither_mode_none); // clips
        ma_encoder_write_pcm_frames(&file_->encoder, samples, kFramesPerStep, nullptr);
    }
}

void AudioOutput::suspend() {
    if (device_) log("audio: device released");
    close();
}

// Opens it afresh, so a change of output while the game was away does not matter.
void AudioOutput::resume() {
    reopened_ = false;
    if (!device_) open();
}

} // namespace mist
