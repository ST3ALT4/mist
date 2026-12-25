#include "glyph_atlas.h"

#include <algorithm>

namespace mist {

GlyphAtlas::GlyphAtlas(int size, int max_size) : max_size_(max_size) { start_over(size); }

void GlyphAtlas::start_over(int size) {
    size_ = size;
    pixels_.assign(size_t(size) * size_t(size), 0);
    spots_.clear();
    constexpr int kSide = int(kWhite) * 2;
    for (int y = 0; y < kSide; ++y) std::fill_n(&pixels_[size_t(y) * size_t(size)], kSide, uint8_t(255));
    shelves_ = {{0, kSide + 1, kSide + 1}};
    dirty_begin_ = 0;
    dirty_end_ = size;
}

bool GlyphAtlas::allocate(glm::ivec2 size, glm::ivec2& at) {
    size += 1; // a gap, so that neighbours do not bleed into each other
    if (size.x > size_) return false;
    // The lowest shelf that fits, unless that wastes much and there is room for a new one.
    Shelf* best = nullptr;
    for (Shelf& s : shelves_)
        if (s.height >= size.y && s.used + size.x <= size_ && (!best || s.height < best->height)) best = &s;
    const int top = shelves_.back().y + shelves_.back().height;
    if ((!best || best->height > size.y * 3 / 2) && top + size.y <= size_)
        best = &shelves_.emplace_back(top, size.y, 0);
    if (!best) return false;
    at = {best->used, best->y};
    best->used += size.x;
    return true;
}

bool GlyphAtlas::add_all(const Fonts& fonts, std::span<const GlyphKey> keys) {
    bool complete = true;
    for (const GlyphKey& key : keys) {
        if (spots_.contains(key)) continue;
        const GlyphBitmap bitmap = fonts.draw(key);
        Spot spot{.size = {bitmap.width, bitmap.height}, .offset = {bitmap.left, bitmap.top}};
        if (bitmap.width && !allocate(spot.size, spot.at)) {
            complete = false;
            continue;
        }
        for (int y = 0; y < bitmap.height; ++y)
            std::copy_n(&bitmap.coverage[size_t(y) * size_t(bitmap.width)], bitmap.width,
                        &pixels_[size_t(spot.at.y + y) * size_t(size_) + size_t(spot.at.x)]);
        if (bitmap.height) {
            dirty_begin_ = std::min(dirty_begin_, spot.at.y);
            dirty_end_ = std::max(dirty_end_, spot.at.y + bitmap.height);
        }
        spots_.emplace(key, spot);
    }
    return complete;
}

void GlyphAtlas::require(const Fonts& fonts, std::span<const GlyphKey> keys) {
    if (add_all(fonts, keys)) return;
    start_over(size_);
    // More than half full at once would soon mean starting over in every frame.
    auto crowded = [&] { return shelves_.back().y + shelves_.back().height > size_ / 2; };
    while ((!add_all(fonts, keys) || crowded()) && size_ < max_size_) start_over(std::min(size_ * 2, max_size_));
}

GlyphAtlas::Spot GlyphAtlas::find(const GlyphKey& key) const {
    const auto it = spots_.find(key);
    return it != spots_.end() ? it->second : Spot{};
}

} // namespace mist
