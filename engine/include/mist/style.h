// How the scene is drawn: which shaders, and with which settings. See Engine::style.
#pragma once

#include <mist/components.h>

#include <map>
#include <string>
#include <vector>

namespace mist {

// Handle to shaders/<name>.surface.slang, from Engine::load_surface. It decides how
// models and sprites look. The default is the engine's own look.
struct SurfaceShader {
    uint32_t id = 0;
};

// Handle to shaders/<name>.effect.slang, from Engine::load_effect. It changes the
// finished picture. The default handle is invalid.
struct EffectShader {
    uint32_t id = UINT32_MAX;
};

// A value for a member of a shader's Settings: a number, a vector or a bool.
struct Setting {
    vec4 value{0};
    int count = 1; // of numbers in it

    Setting() = default;
    Setting(float v) : value(v, 0, 0, 0) {}
    Setting(double v) : Setting(float(v)) {}
    Setting(int v) : Setting(float(v)) {}
    Setting(bool v) : Setting(v ? 1.0f : 0.0f) {}
    Setting(vec2 v) : value(v, 0, 0), count(2) {}
    Setting(vec3 v) : value(v, 0), count(3) {}
    Setting(vec4 v) : value(v), count(4) {}
};

// By the name of the member. What is not set is 0.
using Settings = std::map<std::string, Setting>;

struct Effect {
    EffectShader shader{};
    Settings settings{};
};

struct Style {
    SurfaceShader surface{};
    Settings settings{}; // of the surface shader
    // Applied one after the other. Each has a cost, most of all on phones. With none,
    // the scene is drawn directly to the screen.
    std::vector<Effect> effects{};
    // Seen where nothing is drawn. Linear.
    vec3 background{0.35f, 0.62f, 0.80f};
    // About how many rows of pixels the scene and its effects are drawn in, enlarged with
    // hard edges by a whole number. 0 is the full resolution of the screen.
    int resolution = 0;
};

} // namespace mist
