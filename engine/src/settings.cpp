#include "settings.h"

#include <cstring>
#include <map>
#include <stdexcept>

namespace mist {
namespace {

// From the SPIR-V specification.
enum Op : uint32_t {
    OpMemberName = 6,
    OpTypeInt = 21,
    OpTypeFloat = 22,
    OpTypeVector = 23,
    OpTypeStruct = 30,
    OpTypePointer = 32,
    OpVariable = 59,
    OpDecorate = 71,
    OpMemberDecorate = 72,
};
constexpr uint32_t kMagic = 0x07230203, kDecorationDescriptorSet = 34, kDecorationOffset = 35;
constexpr uint32_t kSettingsSet = 2;

struct Member {
    std::string name;
    uint32_t offset = 0;
};

} // namespace

std::vector<SettingSlot> find_settings(std::span<const uint32_t> spirv) {
    const auto broken = [] { return std::runtime_error("not a valid compiled shader"); };
    if (spirv.size() < 5 || spirv[0] != kMagic) throw broken();

    std::map<uint32_t, std::span<const uint32_t>> types; // by id: the whole instruction
    std::map<uint32_t, std::map<uint32_t, Member>> members;
    std::map<uint32_t, uint32_t> variables; // id -> pointer type
    uint32_t block = 0;                     // the variable that holds the settings
    for (size_t at = 5; at < spirv.size();) {
        const uint32_t length = spirv[at] >> 16, op = spirv[at] & 0xFFFF;
        if (length == 0 || length > spirv.size() - at) throw broken();
        const std::span<const uint32_t> code = spirv.subspan(at, length);
        at += length;
        if (op == OpMemberName && length >= 4) {
            const char* text = reinterpret_cast<const char*>(&code[3]);
            members[code[1]][code[2]].name = std::string(text, strnlen(text, (length - 3) * 4));
        } else if (op == OpMemberDecorate && length >= 5 && code[3] == kDecorationOffset) {
            members[code[1]][code[2]].offset = code[4];
        } else if (op == OpDecorate && length >= 4 && code[2] == kDecorationDescriptorSet && code[3] == kSettingsSet) {
            block = code[1];
        } else if ((op == OpTypeInt || op == OpTypeFloat) && length >= 3) {
            types[code[1]] = code;
        } else if ((op == OpTypeVector || op == OpTypePointer) && length >= 4) {
            types[code[1]] = code;
        } else if (op == OpTypeStruct && length >= 2) {
            types[code[1]] = code;
        } else if (op == OpVariable && length >= 4) {
            variables[code[2]] = code[1];
        }
    }
    if (!block) return {};

    const auto type = [&](uint32_t id) {
        const auto found = types.find(id);
        return found == types.end() ? std::span<const uint32_t>{} : found->second;
    };
    const auto op = [](std::span<const uint32_t> code) { return code.empty() ? 0 : code[0] & 0xFFFF; };
    const std::span<const uint32_t> pointer = type(variables[block]);
    if (op(pointer) != OpTypePointer) throw broken();
    const std::span<const uint32_t> body = type(pointer[3]);
    if (op(body) != OpTypeStruct) throw std::runtime_error("binding 0 of set 2 must be a ConstantBuffer<Settings>");

    std::vector<SettingSlot> slots;
    for (uint32_t i = 0; i + 2 < body.size(); ++i) {
        const Member& member = members[pointer[3]][i];
        SettingSlot slot{member.name, member.offset, 1, SettingSlot::Type::Float};
        std::span<const uint32_t> t = type(body[i + 2]);
        if (op(t) == OpTypeVector) {
            slot.count = int(t[3]);
            t = type(t[2]);
        }
        if ((op(t) != OpTypeFloat && op(t) != OpTypeInt) || t[2] != 32)
            throw std::runtime_error("setting '" + slot.name + "' is not a number, a vector or a bool");
        if (op(t) == OpTypeInt) slot.type = t[3] ? SettingSlot::Type::Int : SettingSlot::Type::Uint;
        if (slot.offset + uint32_t(slot.count) * 4 > kSettingsBytes)
            throw std::runtime_error("its Settings take more than " + std::to_string(kSettingsBytes) + " bytes");
        slots.push_back(std::move(slot));
    }
    return slots;
}

std::string pack_settings(const Settings& settings, const std::vector<SettingSlot>& slots, uint8_t* out) {
    std::memset(out, 0, kSettingsBytes);
    std::string problem;
    for (const auto& [name, setting] : settings) {
        const SettingSlot* slot = nullptr;
        for (const SettingSlot& s : slots)
            if (s.name == name) slot = &s;
        if (!slot) {
            problem = "has no setting '" + name + "', or does not use it";
            continue;
        }
        if (slot->count != setting.count) {
            problem = "setting '" + name + "' takes " + std::to_string(slot->count) + " numbers, not " +
                      std::to_string(setting.count);
            continue;
        }
        for (int i = 0; i < slot->count; ++i) {
            const float value = setting.value[i];
            uint8_t* to = out + slot->offset + i * 4;
            if (slot->type == SettingSlot::Type::Float) {
                std::memcpy(to, &value, 4);
            } else { // both kinds have the same bits for the numbers a uint can hold
                const int32_t whole = int32_t(value);
                std::memcpy(to, &whole, 4);
            }
        }
    }
    return problem;
}

} // namespace mist
