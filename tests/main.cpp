#include "test.h"

#include <cstring>
#include <exception>

// Runs the tests whose names contain the argument, or with -NAME, those that do not. ctest
// runs both halves at once.
int main(int argc, char** argv) {
    const char* filter = argc > 1 ? argv[1] : "";
    const bool leave_out = filter[0] == '-';
    for (const Test& test : tests()) {
        if (argc > 1 && (std::strstr(test.name, filter + leave_out) != nullptr) == leave_out) continue;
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
