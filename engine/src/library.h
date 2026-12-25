// All loaded files. Each belongs to the game or to scenes, and goes when its last owner does.
#pragma once

#include <mist/scene.h>

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace mist {

class Renderer;
class SolidModels;

class Library {
public:
    // What one owner has loaded. Must be given to release() in the end.
    struct Owner {
        std::vector<std::string> keys;
    };

    Library(Renderer& renderer, Audio& audio);

    // Something that is loaded already is not read again.
    Texture load_texture(Owner& owner, const std::string& path, Filter filter);
    Texture create_texture(Owner& owner, int width, int height, const uint8_t* rgba, Filter filter);
    Model load_model(Owner& owner, const std::string& path);
    Sound load_sound(Owner& owner, const std::string& path);
    Music load_music(Owner& owner, const std::string& path);
    // Not while a frame is being put together.
    void release(Owner& owner);

    const std::shared_ptr<SolidModels>& solid_models() const { return solid_; }
    Renderer& renderer() { return renderer_; }

private:
    struct Entry {
        uint32_t id;
        int owners;
        std::function<void()> unload;
    };
    template <class Handle, class Load, class Unload>
    Handle get(Owner& owner, const std::string& key, Load&& load, Unload&& unload);

    Renderer& renderer_;
    Audio& audio_;
    std::shared_ptr<SolidModels> solid_;
    std::map<std::string, Entry> entries_;
    uint64_t created_ = 0;
};

} // namespace mist
