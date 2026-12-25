#include "test.h"

#include <exception>

int main() {
    for (const Test& test : tests()) {
        const int before = failures;
        try {
            test.run();
        } catch (const std::exception& e) {
            ++failures;
            std::printf("threw: %s\n", e.what());
        }
        std::printf("%s  %s\n", failures == before ? "ok  " : "FAIL", test.name);
    }
    return failures ? 1 : 0;
}
