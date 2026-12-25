// Reads files from the game's assets, wherever the platform keeps them.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace mist {

// `path` is relative to the assets directory. Throws if it cannot be read.
std::vector<uint8_t> read_asset(const std::string& path);

// A compiled shader of the game, by its file name. Throws if it cannot be read.
std::vector<uint32_t> read_shader(const std::string& file);

struct Pixels {
    int width = 0, height = 0;
    std::vector<uint8_t> rgba; // sRGB, 4 bytes each, top row first, no padding
};

// `name` is only used in errors.
Pixels decode_png(const void* data, size_t size, const std::string& name);

// `pixels` are 4 bytes each, sRGB, top row first; their alpha is kept.
void save_png(const std::string& path, int width, int height, void* pixels, bool bgra);

} // namespace mist
