// Where the mixed sound goes: to a device, to a file, or nowhere.
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace mist {

constexpr uint32_t kSampleRate = 48000; // of the mix; miniaudio converts if the device wants another
constexpr uint32_t kChannels = 2;
constexpr uint32_t kFramesPerStep = kSampleRate / 60;

struct AudioSettings {
    enum class Device {
        None,
        Default,
        // For tests:
        Null,    // has a thread of its own like a real one, but makes no sound
        Dead,    // opens, but never asks for anything
        Missing, // cannot be opened
    };
    Device device = Device::None;
    std::string record{};                                     // write a WAV file here, instead of using a device
    std::function<void(const float*, uint32_t frames)> tap{}; // sees what is mixed when there is no device
    uint32_t stall_ms = 2000; // a device that asks for nothing for so long has died without saying so
};

// With a device, `mix` is called on the device's thread, whenever it needs more. Without
// one, or once it has failed, step() calls it for one update's worth and throws the
// result away. So sounds end and loops go round just the same on a machine without sound.
class AudioOutput {
public:
    using Mix = std::function<void(float* out, uint32_t frames)>;

    // Throws if the file cannot be written. A device that cannot be opened is only logged.
    AudioOutput(Mix mix, const AudioSettings& settings);
    ~AudioOutput();

    void step();
    void suspend(); // gives the device back
    void resume();
    bool device_open() const { return device_ != nullptr; }

private:
    struct Device;
    struct File;

    void open();
    void close();

    Mix mix_;
    AudioSettings settings_;
    std::unique_ptr<Device> device_;
    std::unique_ptr<File> file_;
    std::atomic<uint32_t> calls_{0}; // by the device; shows that it is alive
    uint32_t seen_calls_ = 0;
    uint64_t seen_at_ = 0; // milliseconds
    bool reopened_ = false;
};

} // namespace mist
