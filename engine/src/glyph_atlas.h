// One image that holds every glyph in use, drawn the first time it is needed at a size.
#pragma once

#include "text.h"

#include <glm/glm.hpp>

#include <span>

namespace mist {

class GlyphAtlas {
public:
    explicit GlyphAtlas(int size = 1024, int max_size = 4096);

    struct Spot {
        glm::ivec2 at{0}, size{0}; // in the image; no size if there is nothing to draw or no room for it
        glm::ivec2 offset{0};      // from the glyph's origin on the baseline to its top left
    };

    // Makes room for these. When the image is full it starts over with these alone, in
    // a larger image if they take up much of it. Spots found earlier may then be wrong.
    void require(const Fonts& fonts, std::span<const GlyphKey> keys);
    Spot find(const GlyphKey& key) const;

    int size() const { return size_; } // width and height
    const uint8_t* row(int y) const { return &pixels_[size_t(y) * size_t(size_)]; }
    // The middle of a few pixels that are always white.
    static constexpr float kWhite = 2;

    // The rows that changed since clear_dirty(). None if begin >= end.
    int dirty_begin() const { return dirty_begin_; }
    int dirty_end() const { return dirty_end_; }
    void clear_dirty() { dirty_begin_ = size_, dirty_end_ = 0; }

private:
    struct Hash {
        size_t operator()(const GlyphKey& k) const {
            uint64_t h = uint64_t(uint32_t(k.index)) << 32 | uint32_t(k.size) << 12 | uint32_t(k.outline) << 4;
            h = (h ^ k.font) * 0x9E3779B97F4A7C15u;
            return size_t(h ^ h >> 32);
        }
    };
    struct Shelf {
        int y, height, used;
    };
    void start_over(int size);
    bool add_all(const Fonts& fonts, std::span<const GlyphKey> keys);
    bool allocate(glm::ivec2 size, glm::ivec2& at);

    int size_ = 0, max_size_;
    std::vector<uint8_t> pixels_;
    std::vector<Shelf> shelves_;
    std::unordered_map<GlyphKey, Spot, Hash> spots_;
    int dirty_begin_ = 0, dirty_end_ = 0;
};

} // namespace mist
