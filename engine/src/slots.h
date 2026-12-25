// Keeps things by handle. A handle names one thing for ever: once that is gone, the
// handle finds nothing, even if something else has taken the place.
#pragma once

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace mist {

template <class T>
class Slots {
public:
    // Never 0, which is the empty handle.
    uint32_t add(T value) {
        uint32_t index;
        if (free_.empty()) {
            index = uint32_t(slots_.size());
            if (index >= kIndexMask) throw std::runtime_error("too many files are loaded at once");
            slots_.emplace_back();
        } else {
            index = free_.back();
            free_.pop_back();
        }
        slots_[index].value = std::move(value);
        return slots_[index].generation << kIndexBits | (index + 1);
    }

    T* find(uint32_t id) {
        const uint32_t index = (id & kIndexMask) - 1; // of an empty handle: far too large
        if (index >= slots_.size() || slots_[index].generation != id >> kIndexBits) return nullptr;
        return slots_[index].value ? &*slots_[index].value : nullptr;
    }
    const T* find(uint32_t id) const { return const_cast<Slots*>(this)->find(id); }

    // Nothing if it is gone already.
    std::optional<T> take(uint32_t id) {
        if (!find(id)) return {};
        const uint32_t index = (id & kIndexMask) - 1;
        slots_[index].generation = (slots_[index].generation + 1) & (UINT32_MAX >> kIndexBits);
        free_.push_back(index);
        return std::exchange(slots_[index].value, std::nullopt);
    }

    template <class Fn>
    void each(Fn&& fn) {
        for (Slot& slot : slots_)
            if (slot.value) fn(*slot.value);
    }

private:
    static constexpr uint32_t kIndexBits = 20, kIndexMask = (1u << kIndexBits) - 1;
    struct Slot {
        std::optional<T> value;
        uint32_t generation = 0;
    };
    std::vector<Slot> slots_;
    std::vector<uint32_t> free_;
};

} // namespace mist
