// Compiles the game's shaders again when their files change, while it runs.
#pragma once

#include <SDL3/SDL.h>

#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace mist {

// Only does something in debug builds on the computer that built them: those have a file
// shaders/watch beside the program, written by cmake/mist.cmake.
class ShaderWatch {
public:
    ShaderWatch();
    ~ShaderWatch();
    ShaderWatch(const ShaderWatch&) = delete;
    ShaderWatch& operator=(const ShaderWatch&) = delete;

    // Call once per frame. True when compiled shaders may have changed. What the compiler
    // says goes to the terminal.
    bool poll();

private:
    using Times = std::map<std::filesystem::path, std::filesystem::file_time_type>;
    Times look() const;

    std::vector<std::string> command_;
    std::vector<std::filesystem::path> directories_;
    Times seen_;
    uint64_t next_look_ = 0; // milliseconds
    SDL_Process* build_ = nullptr;
};

} // namespace mist
