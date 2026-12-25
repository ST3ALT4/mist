// Puts named settings where a compiled shader expects them.
#pragma once

#include <mist/style.h>

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace mist {

// Every GPU allows blocks of this size to start at multiples of it.
inline constexpr uint32_t kSettingsBytes = 256;

struct SettingSlot {
    enum class Type { Float, Int, Uint };
    std::string name;
    uint32_t offset; // in bytes
    int count;       // of numbers
    Type type;
};

// The members of the uniform block at binding 0 of set 2, read from SPIR-V. Empty if the
// shader has none. Throws if it has a member that cannot be set, or is no SPIR-V.
std::vector<SettingSlot> find_settings(std::span<const uint32_t> spirv);

// Writes kSettingsBytes to `out`. Returns what is wrong with the settings, or nothing.
std::string pack_settings(const Settings& settings, const std::vector<SettingSlot>& slots, uint8_t* out);

} // namespace mist
