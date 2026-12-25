// A test is a function registered by TEST; CHECK reports a failure and carries on.
#pragma once

#include <cstdio>
#include <vector>

struct Test {
    const char* name;
    void (*run)();
};

inline std::vector<Test>& tests() {
    static std::vector<Test> all;
    return all;
}
inline int failures = 0;

struct Register {
    Register(const char* name, void (*run)()) { tests().push_back({name, run}); }
};

#define TEST(name)                                     \
    static void test_##name();                         \
    static const Register register_##name{#name, test_##name}; \
    static void test_##name()

#define CHECK(...)                                                                \
    do {                                                                          \
        if (!(__VA_ARGS__)) {                                                     \
            ++failures;                                                           \
            std::printf("%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #__VA_ARGS__); \
        }                                                                         \
    } while (0)
