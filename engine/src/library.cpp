#include "library.h"

#include "assets.h"
#include "gltf.h"
#include "internal.h"
#include "renderer.h"
#include "solid_models.h"

#include <algorithm>

namespace mist {

Library::Library(Renderer& renderer, Audio& audio)
    : renderer_(renderer), audio_(audio), solid_(std::make_shared<SolidModels>()) {}

template <class Handle, class Load, class Unload>
Handle Library::get(Owner& owner, const std::string& key, Load&& load, Unload&& unload) {
    auto found = entries_.find(key);
    if (found == entries_.end()) {
        const Handle handle = load();
        found = entries_.emplace(key, Entry{handle.id, 0, [handle, unload] { unload(handle); }}).first;
    }
    if (std::find(owner.keys.begin(), owner.keys.end(), key) == owner.keys.end()) {
        owner.keys.push_back(key);
        ++found->second.owners;
    }
    return Handle{found->second.id};
}

Texture Library::load_texture(Owner& owner, const std::string& path, Filter filter) {
    return get<Texture>(
        owner, (filter == Filter::Nearest ? "texture " : "smooth texture ") + path,
        [&] {
            const std::vector<uint8_t> file = read_asset(path);
            const Pixels p = decode_png(file.data(), file.size(), path);
            return renderer_.create_texture(p.width, p.height, p.rgba.data(), filter);
        },
        [this](Texture t) { renderer_.destroy(t); });
}

Texture Library::create_texture(Owner& owner, int width, int height, const uint8_t* rgba, Filter filter) {
    return get<Texture>(
        owner, "created " + std::to_string(created_++),
        [&] { return renderer_.create_texture(width, height, rgba, filter); },
        [this](Texture t) { renderer_.destroy(t); });
}

Model Library::load_model(Owner& owner, const std::string& path) {
    return get<Model>(
        owner, "model " + path,
        [&] {
            ModelData data = load_gltf(path, read_asset);
            const Model model = renderer_.create_model(data);
            solid_->add(model, std::move(data.solid));
            return model;
        },
        [this](Model m) {
            solid_->remove(m);
            renderer_.destroy(m);
        });
}

Sound Library::load_sound(Owner& owner, const std::string& path) {
    return get<Sound>(
        owner, "sound " + path, [&] { return Internal::load_sound(audio_, read_asset(path), path); },
        [this](Sound s) { Internal::unload(audio_, s); });
}

Music Library::load_music(Owner& owner, const std::string& path) {
    return get<Music>(
        owner, "music " + path, [&] { return Internal::load_music(audio_, read_asset(path), path); },
        [this](Music m) { Internal::unload(audio_, m); });
}

void Library::release(Owner& owner) {
    bool waited = false;
    for (const std::string& key : owner.keys) {
        const auto found = entries_.find(key);
        if (--found->second.owners > 0) continue;
        if (!waited) renderer_.wait(); // frames that show these things may not be finished
        waited = true;
        found->second.unload();
        entries_.erase(found);
    }
    owner.keys.clear();
}

} // namespace mist
