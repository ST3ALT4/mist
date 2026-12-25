// Owns the GPU objects and puts a frame together from the render passes.
#pragma once

#include "sprite_pass.h"
#include "swapchain.h"
#include "textures.h"

#include <array>
#include <string>

namespace eng {

class Renderer {
public:
    Renderer(SDL_Window* window, vec3 clear_color, const std::string& gpu);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    Texture create_texture(int width, int height, const uint8_t* rgba, Filter filter) {
        return textures_.create(width, height, rgba, filter);
    }
    void submit(const Transform& transform, const Sprite& sprite) { sprites_.submit(transform, sprite); }
    // Draws and clears what was submitted. Returns false if no frame was shown
    // (minimised, suspended, or the swapchain was being rebuilt).
    bool render(const Camera& camera);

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

    void create_frames();
    void record(VkCommandBuffer cmd, uint32_t image_index, const mat4& view_proj, const Buffer* readback);
    void save_capture(const Buffer& readback);

    // Destroyed bottom to top, so the device goes last.
    Gpu gpu_;
    Swapchain swapchain_;
    Textures textures_;
    SpritePass sprites_;

    vec3 clear_color_;
    bool stale_ = true; // the swapchain must be rebuilt
    std::array<Frame, kFramesInFlight> frames_{};
    int frame_index_ = 0;
    std::string capture_path_;
};

} // namespace eng
