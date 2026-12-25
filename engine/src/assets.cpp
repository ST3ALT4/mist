#include "assets.h"

#include <SDL3/SDL.h>

#include <cstring>
#include <stdexcept>

namespace mist {

// Beside the game's program, or in the APK, are the directories assets/ and shaders/.
static std::vector<uint8_t> read_file(const std::string& directory, const std::string& name) {
#ifdef __ANDROID__
    // SDL resolves relative paths inside the APK's assets, which are the game's assets/.
    const std::string path = directory == "assets/" ? name : directory + name;
#else
    const std::string path = SDL_GetBasePath() + directory + name;
#endif
    size_t size = 0;
    void* data = SDL_LoadFile(path.c_str(), &size);
    if (!data) throw std::runtime_error("cannot read '" + name + "': " + SDL_GetError());
    const auto* bytes = static_cast<const uint8_t*>(data);
    std::vector<uint8_t> result(bytes, bytes + size);
    SDL_free(data);
    return result;
}

std::vector<uint8_t> read_asset(const std::string& path) { return read_file("assets/", path); }

std::vector<uint32_t> read_shader(const std::string& file) {
    const std::vector<uint8_t> bytes = read_file("shaders/", file);
    std::vector<uint32_t> code(bytes.size() / 4);
    std::memcpy(code.data(), bytes.data(), code.size() * 4);
    return code;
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

void save_png(const std::string& path, int width, int height, void* pixels, bool bgra) {
    SDL_Surface* surface = SDL_CreateSurfaceFrom(width, height, bgra ? SDL_PIXELFORMAT_BGRA32 : SDL_PIXELFORMAT_RGBA32,
                                                 pixels, width * 4);
    const bool saved = surface && SDL_SavePNG(surface, path.c_str());
    SDL_DestroySurface(surface);
    if (!saved) throw std::runtime_error("cannot save '" + path + "': " + SDL_GetError());
}

} // namespace mist
