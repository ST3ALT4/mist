#pragma once

#include <eng/eng.h>

#include <SDL3/SDL.h>
#include <volk.h>
#include <vk_mem_alloc.h>

#include <array>
#include <string>
#include <vector>

namespace eng {

class Renderer {
public:
    // `gpu` picks the first device whose name contains it; empty means automatic.
    Renderer(SDL_Window* window, vec3 clear_color, const std::string& gpu);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    Texture create_texture(int width, int height, const uint8_t* rgba, Filter filter);
    void submit(const Sprite& sprite) { sprites_.push_back(sprite); }
    // Draws and clears the submitted sprites. Returns false if no frame was
    // shown (minimised, suspended, or the swapchain was being rebuilt).
    bool render(const Camera& camera);

    // Mobile systems destroy the window surface while the app is in the background.
    void suspend();
    void resume();

    void resized() { swapchain_stale_ = true; }
    // Saves the next rendered frame as a PNG.
    void capture(std::string path) { capture_path_ = std::move(path); }

private:
    static constexpr int kFramesInFlight = 2;

    struct Buffer {
        VkBuffer handle = VK_NULL_HANDLE;
        VmaAllocation allocation = nullptr;
        void* mapped = nullptr;
        VkDeviceSize size = 0;
    };
    struct Image {
        VkImage handle = VK_NULL_HANDLE;
        VmaAllocation allocation = nullptr;
        VkImageView view = VK_NULL_HANDLE;
    };
    struct GpuTexture {
        Image image;
        VkDescriptorSet set;
    };
    struct Frame {
        VkCommandPool pool;
        VkCommandBuffer cmd;
        VkFence done;
        VkSemaphore acquired;
        Buffer instances;
    };
    struct Instance {
        vec3 origin, right, up;
        vec4 uv;
        uint32_t color;
    };
    struct Batch {
        uint32_t texture, first, count;
        bool blend;
    };

    void create_instance();
    void create_surface();
    void pick_gpu(const std::string& wanted);
    void create_device();
    void create_frames();
    void create_pipelines();
    VkPipeline create_pipeline(VkShaderModule module, const char* fragment_entry, bool blend);
    bool create_swapchain(); // false if the window currently has no area
    void destroy_swapchain();
    void destroy_surface();

    Buffer create_buffer(VkDeviceSize size, VkBufferUsageFlags usage, bool readback = false);
    Image create_image(VkExtent2D extent, VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect,
                       bool transient);
    void destroy(Buffer& buffer);
    void destroy(Image& image);
    VkDescriptorSet allocate_set();
    void build_batches(const Camera& camera, Frame& frame);
    void record(Frame& frame, uint32_t image_index, const mat4& view_proj, const Buffer* readback);
    void save_capture(const Buffer& readback);

    SDL_Window* window_;
    vec3 clear_color_;

    VkInstance instance_ = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT messenger_ = VK_NULL_HANDLE;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkPhysicalDevice gpu_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    uint32_t queue_family_ = 0;
    VkQueue queue_ = VK_NULL_HANDLE;
    VmaAllocator allocator_ = nullptr;

    VkSurfaceFormatKHR surface_format_{};
    VkFormat depth_format_ = VK_FORMAT_UNDEFINED;
    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    VkExtent2D extent_{};
    bool swapchain_stale_ = false;
    bool can_capture_ = false;
    std::vector<VkImage> images_;
    std::vector<VkImageView> views_;
    std::vector<VkSemaphore> rendered_; // one per swapchain image: presentation holds on to it
    Image depth_;

    std::array<VkSampler, 2> samplers_{};
    VkDescriptorSetLayout set_layout_ = VK_NULL_HANDLE;
    std::vector<VkDescriptorPool> descriptor_pools_;
    VkPipelineLayout pipeline_layout_ = VK_NULL_HANDLE;
    VkPipeline cutout_ = VK_NULL_HANDLE;
    VkPipeline blend_ = VK_NULL_HANDLE;

    std::array<Frame, kFramesInFlight> frames_{};
    int frame_index_ = 0;
    std::vector<GpuTexture> textures_;
    std::vector<Sprite> sprites_;
    std::vector<Batch> batches_;
    std::string capture_path_;
};

} // namespace eng
