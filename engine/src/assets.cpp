#include "assets.h"

#include <SDL3/SDL.h>

#include <stdexcept>

namespace mist {

static std::string asset_path(const std::string& path) {
#ifdef __ANDROID__
    return path; // SDL resolves relative paths inside the APK's assets
#else
    return std::string(SDL_GetBasePath()) + "assets/" + path;
#endif
}

std::vector<uint8_t> read_asset(const std::string& path) {
    size_t size = 0;
    void* data = SDL_LoadFile(asset_path(path).c_str(), &size);
    if (!data) throw std::runtime_error("cannot read '" + path + "': " + SDL_GetError());
    const auto* bytes = static_cast<const uint8_t*>(data);
    std::vector<uint8_t> result(bytes, bytes + size);
    SDL_free(data);
    return result;
}

Pixels decode_png(const void* data, size_t size, const std::string& name) {
    SDL_Surface* loaded = SDL_LoadPNG_IO(SDL_IOFromConstMem(data, size), true);
    if (!loaded) throw std::runtime_error("cannot load texture '" + name + "': " + SDL_GetError());
    SDL_Surface* rgba = SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(loaded);
    if (!rgba) throw std::runtime_error("cannot convert texture '" + name + "': " + SDL_GetError());

    // Surfaces may pad their rows; the GPU upload wants them tight.
    Pixels out{rgba->w, rgba->h, std::vector<uint8_t>(size_t(rgba->w) * rgba->h * 4)};
    for (int y = 0; y < rgba->h; ++y) {
        SDL_memcpy(out.rgba.data() + size_t(y) * rgba->w * 4,
                   static_cast<const uint8_t*>(rgba->pixels) + size_t(y) * rgba->pitch, size_t(rgba->w) * 4);
    }
    SDL_DestroySurface(rgba);
    return out;
}

} // namespace mist
