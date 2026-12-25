#include "style_shaders.h"

#include "assets.h"

#include <stdexcept>
#include <utility>

#include "enlarge_effect.spv.h"
#include "lit_mesh.spv.h"
#include "lit_sprite.spv.h"

namespace mist {
namespace {

template <size_t N>
std::vector<uint32_t> embedded(const unsigned int (&code)[N]) {
    return {code, code + N};
}

} // namespace

StyleShaders::StyleShaders(Gpu& gpu, MeshPass& meshes, SpritePass& sprites, EffectPass& effects,
                           SettingsBuffer& settings)
    : gpu_(gpu), meshes_(meshes), sprites_(sprites), effects_(effects), settings_(settings) {
    use_surface(0, {{}, {embedded(lit_mesh_spv), embedded(lit_sprite_spv)}, {}, {}});
    use_effect(kEnlarge.id, {{}, {embedded(enlarge_effect_spv)}, {}, {}});
}

StyleShaders::Entry StyleShaders::read(const std::string& name, bool surface) {
    Entry entry{name, {}, {}, {}};
    if (surface) entry.code = {read_shader(name + ".mesh.spv"), read_shader(name + ".sprite.spv")};
    else entry.code = {read_shader(name + ".effect.spv")};
    return entry;
}

// Both keep the old one if anything throws.
void StyleShaders::use_surface(uint32_t id, Entry entry) {
    // The compiler leaves the settings out where they make no difference.
    entry.slots = find_settings(entry.code[0]);
    if (entry.slots.empty()) entry.slots = find_settings(entry.code[1]);
    if (id < surface_entries_.size()) vkDeviceWaitIdle(gpu_.device);
    meshes_.set_shader(id, entry.code[0]);
    sprites_.set_shader(id, entry.code[1]);
    if (id == surface_entries_.size()) surface_entries_.emplace_back();
    surface_entries_[id] = std::move(entry);
}

void StyleShaders::use_effect(uint32_t id, Entry entry) {
    entry.slots = find_settings(entry.code[0]);
    if (id < effect_entries_.size()) vkDeviceWaitIdle(gpu_.device);
    effects_.set_shader(id, entry.code[0]);
    if (id == effect_entries_.size()) effect_entries_.emplace_back();
    effect_entries_[id] = std::move(entry);
}

SurfaceShader StyleShaders::load_surface(const std::string& name) {
    const uint32_t count = uint32_t(surface_entries_.size());
    for (uint32_t i = 1; i < count; ++i)
        if (surface_entries_[i].name == name) return {i};
    try {
        use_surface(count, read(name, true));
    } catch (const std::exception& e) {
        throw std::runtime_error("surface shader '" + name + "': " + e.what());
    }
    return {count};
}

EffectShader StyleShaders::load_effect(const std::string& name) {
    const uint32_t count = uint32_t(effect_entries_.size());
    for (uint32_t i = kEnlarge.id + 1; i < count; ++i)
        if (effect_entries_[i].name == name) return {i};
    try {
        use_effect(count, read(name, false));
    } catch (const std::exception& e) {
        throw std::runtime_error("effect shader '" + name + "': " + e.what());
    }
    return {count};
}

void StyleShaders::reload() {
    for (const bool surface : {true, false}) {
        std::vector<Entry>& entries = surface ? surface_entries_ : effect_entries_;
        for (uint32_t i = 0; i < entries.size(); ++i) {
            const std::string name = entries[i].name;
            if (name.empty()) continue;
            try {
                Entry fresh = read(name, surface);
                if (fresh.code == entries[i].code) continue;
                if (surface) use_surface(i, std::move(fresh));
                else use_effect(i, std::move(fresh));
                SDL_Log("reloaded shader '%s'", name.c_str());
            } catch (const std::exception& e) {
                SDL_LogError(SDL_LOG_CATEGORY_RENDER, "shader '%s' stays as it was: %s", name.c_str(), e.what());
            }
        }
    }
}

uint32_t StyleShaders::add_settings(SurfaceShader shader, const Settings& settings) {
    if (shader.id >= surface_entries_.size()) throw std::runtime_error("invalid surface shader handle");
    return add(surface_entries_[shader.id], settings);
}

uint32_t StyleShaders::add_settings(EffectShader shader, const Settings& settings) {
    if (shader.id >= effect_entries_.size()) throw std::runtime_error("invalid effect shader handle");
    return add(effect_entries_[shader.id], settings);
}

uint32_t StyleShaders::add(Entry& entry, const Settings& settings) {
    std::string problem = pack_settings(settings, entry.slots, settings_.add());
    if (problem != entry.problem) {
        if (!problem.empty())
            SDL_LogWarn(SDL_LOG_CATEGORY_RENDER, "shader '%s' %s", entry.name.c_str(), problem.c_str());
        entry.problem = std::move(problem);
    }
    return settings_.count() - 1;
}

} // namespace mist
