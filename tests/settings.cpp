#include "settings.h"
#include "test.h"

#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>

using namespace mist;

namespace {

std::vector<uint32_t> compiled(const char* name) {
    std::ifstream file(std::string(SHADERS) + "/" + name, std::ios::binary);
    const std::string bytes{std::istreambuf_iterator<char>(file), {}};
    std::vector<uint32_t> code(bytes.size() / 4);
    std::memcpy(code.data(), bytes.data(), code.size() * 4);
    return code;
}

template <class T>
T read(const uint8_t* block, const std::vector<SettingSlot>& slots, const char* name, int index = 0) {
    T value{};
    for (const SettingSlot& s : slots)
        if (s.name == name) std::memcpy(&value, block + s.offset + index * 4, 4);
    return value;
}

} // namespace

TEST(settings_are_found_and_packed) {
    for (const char* file : {"all.mesh.spv", "all.sprite.spv"}) {
        const std::vector<SettingSlot> slots = find_settings(compiled(file));
        CHECK(slots.size() == 7);
        uint8_t block[kSettingsBytes];
        const Settings settings{{"amount", 0.5}, {"tint", vec3(1, 2, 3)}, {"steps", -4}, {"pair", vec2(5, 6)},
                                {"on", true},    {"whole", 7},            {"four", vec4(8, 9, 10, 11)}};
        CHECK(pack_settings(settings, slots, block).empty());
        CHECK(read<float>(block, slots, "amount") == 0.5f);
        CHECK(read<float>(block, slots, "tint", 2) == 3);
        CHECK(read<int32_t>(block, slots, "steps") == -4);
        CHECK(read<float>(block, slots, "pair", 1) == 6);
        CHECK(read<uint32_t>(block, slots, "on") == 1);
        CHECK(read<uint32_t>(block, slots, "whole") == 7);
        CHECK(read<float>(block, slots, "four", 3) == 11);
    }
}

TEST(settings_that_do_not_fit_are_reported) {
    const std::vector<SettingSlot> slots = find_settings(compiled("all.effect.spv"));
    uint8_t block[kSettingsBytes];
    CHECK(pack_settings({{"mix", 1}}, slots, block).empty());
    CHECK(pack_settings({{"mxi", 1}}, slots, block).find("mxi") != std::string::npos);
    CHECK(pack_settings({{"mix", vec3(1)}}, slots, block).find("not 3") != std::string::npos);
    CHECK(read<float>(block, slots, "mix") == 0); // what is not set is 0
}

TEST(settings_of_damaged_shaders) {
    CHECK(find_settings(compiled("same.effect.spv")).empty());
    std::vector<uint32_t> code = compiled("all.effect.spv");
    const auto refused = [&] {
        try {
            find_settings(code);
        } catch (const std::runtime_error&) {
            return true;
        }
        return false;
    };
    code.back() = 5 << 16; // an instruction longer than what is left
    CHECK(refused());
    code.clear();
    CHECK(refused());
}
