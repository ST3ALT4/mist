#include "slots.h"
#include "test.h"

#include <set>
#include <string>

using namespace mist;

TEST(handles_never_find_what_took_their_place) {
    Slots<std::string> slots;
    CHECK(!slots.find(0) && !slots.find(1) && !slots.find(UINT32_MAX));
    const uint32_t a = slots.add("a"), b = slots.add("b");
    CHECK(a && b && a != b && *slots.find(a) == "a" && *slots.find(b) == "b");
    CHECK(slots.take(a) == "a" && !slots.take(a) && !slots.find(a));
    std::set<uint32_t> seen{a, b};
    for (int i = 0; i < 1000; ++i) {
        const uint32_t c = slots.add("c");
        CHECK(seen.insert(c).second && !slots.find(a) && *slots.find(b) == "b");
        slots.take(c);
    }
}
