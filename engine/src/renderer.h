// Owns the GPU objects and puts a frame together from the render passes.
#pragma once

#include "canvas.h"
#include "effect_pass.h"
#include "lighting.h"
#include "mesh_pass.h"
#include "overlay_pass.h"
#include "settings_buffer.h"
#include "sprite_pass.h"
#include "style_shaders.h"
#include "swapchain.h"
#include "textures.h"

#include <array>
#include <string>
#include <vector>

namespace mist {

// What a frame shows, besides what was submitted.
struct View {
    const Camera& camera;
    const Sun& sun;
    const Style& style;
    float time; // seconds, for shaders
    std::span<const OverlayItem> overlay;
    const Fonts& fonts;
};

class Renderer {
public:
    Renderer(SDL_Window* window, const std::string& gpu);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    Texture create_texture(int width, int height, const uint8_t* rgba, Filter filter) {
        return textures_.create(width, height, rgba, filter);
    }
    SurfaceShader load_surface(const std::string& name) { return shaders_.load_surface(name); }
    EffectShader load_effect(const std::string& name) { return shaders_.load_effect(name); }
    void reload_shaders() { shaders_.reload(); }
    void destroy(Texture texture) { textures_.destroy(texture); }
    void destroy(Model model) { meshes_.destroy(model); }
    void wait() { vkDeviceWaitIdle(gpu_.device); } // for the GPU to finish; destroying things needs it
    Model create_model(const ModelData& data) { return meshes_.create(data); }
    void submit(const Transform& transform, const Sprite& sprite) { sprites_.submit(transform, sprite); }
    void submit(const Transform& transform, const Mesh& mesh) { meshes_.submit(transform, mesh); }
    void submit(const Transform& transform, const PointLight& light) { lighting_.submit(transform.position, light); }
    // Draws and clears what was submitted, with the overlay on top. Returns false if no frame was shown
    // (minimised, suspended, or the swapchain was being rebuilt).
    bool render(const View& view);

    // Mobile systems destroy the window surface while the app is in the background.
    void suspend();
    void resume();

    void resized() { stale_ = true; }
    // Saves the next rendered frame as a PNG.
    void capture(std::string path) { capture_path_ = std::move(path); }

private:
    struct Frame {
        VkCommandPool pool;
        VkCommandBuffer cmd;
        VkFence done;
        VkSemaphore acquired;
    };

    // How the style is carried out in this frame.
    struct Plan {
        Picture picture; // what the scene is drawn into
        vec3 background;
        uint32_t surface, surface_settings;
        struct Step {
            uint32_t effect, settings;
        };
        std::vector<Step> steps; // with none, the scene goes directly to the screen
    };

    void create_frames();
    Plan make_plan(const Style& style, float time);
    void record(VkCommandBuffer cmd, uint32_t image_index, const Plan& plan, const Buffer* readback);
    void begin_target(VkCommandBuffer cmd, VkImage image, VkImageView view, VkExtent2D extent, const vec3* background,
                      const Image* depth);
    void draw_scene(VkCommandBuffer cmd, const Plan& plan, Target target);
    void draw_effects(VkCommandBuffer cmd, uint32_t image_index, const Plan& plan);
    void save_capture(const Buffer& readback);

    // Destroyed bottom to top, so the device goes last.
    Gpu gpu_;
    Swapchain swapchain_;
    Textures textures_;
    Lighting lighting_;
    SettingsBuffer settings_;
    Canvas canvas_;
    MeshPass meshes_;
    SpritePass sprites_;
    EffectPass effects_;
    OverlayPass overlay_;
    StyleShaders shaders_;

    bool stale_ = true; // the swapchain must be rebuilt
    std::array<Frame, kFramesInFlight> frames_{};
    int frame_index_ = 0;
    std::string capture_path_;
};

} // namespace mist
