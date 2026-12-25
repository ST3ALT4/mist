// The shaders games load: from files to the passes that draw with them, again when the
// files change.
#pragma once

#include "effect_pass.h"
#include "mesh_pass.h"
#include "settings_buffer.h"
#include "sprite_pass.h"

#include <mist/style.h>

#include <string>
#include <vector>

namespace mist {

class StyleShaders {
public:
    StyleShaders(Gpu& gpu, MeshPass& meshes, SpritePass& sprites, EffectPass& effects, SettingsBuffer& settings);

    // Loading a name again gives the same handle. Throws if the shader cannot be used.
    SurfaceShader load_surface(const std::string& name);
    EffectShader load_effect(const std::string& name);
    // Reads all files again. One that cannot be used is logged, and stays as it was.
    void reload();

    // Adds the settings to the SettingsBuffer and returns the number of the block. Those
    // that do not fit the shader are logged. Throws if the handle is invalid.
    uint32_t add_settings(SurfaceShader shader, const Settings& settings);
    uint32_t add_settings(EffectShader shader, const Settings& settings);

    // Has the id that means none in a Style, so that no game can name it.
    static constexpr EffectShader kEnlarge{0};

private:
    using Code = std::vector<uint32_t>;
    struct Entry {
        std::string name;       // empty: part of the engine
        std::vector<Code> code; // of a surface: for models, for sprites
        std::vector<SettingSlot> slots;
        std::string problem; // the last one logged
    };
    static Entry read(const std::string& name, bool surface);
    void use_surface(uint32_t id, Entry entry);
    void use_effect(uint32_t id, Entry entry);
    uint32_t add(Entry& entry, const Settings& settings);

    Gpu& gpu_;
    MeshPass& meshes_;
    SpritePass& sprites_;
    EffectPass& effects_;
    SettingsBuffer& settings_;
    std::vector<Entry> surface_entries_, effect_entries_;
};

} // namespace mist
