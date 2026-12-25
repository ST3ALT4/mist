#include "shader_watch.h"

#include <fstream>
#include <system_error>

namespace mist {

namespace fs = std::filesystem;

ShaderWatch::ShaderWatch() {
#ifndef __ANDROID__
    const char* base = SDL_GetBasePath();
    std::ifstream file(fs::path(base ? base : "") / "shaders" / "watch");
    std::string cmake, build, target;
    if (!std::getline(file, cmake) || !std::getline(file, build) || !std::getline(file, target)) return;
    command_ = {cmake, "--build", build, "--target", target};
    for (std::string line; std::getline(file, line);) directories_.push_back(line);
    seen_ = look();
#endif
}

ShaderWatch::~ShaderWatch() { SDL_DestroyProcess(build_); }

ShaderWatch::Times ShaderWatch::look() const {
    Times times;
    for (const fs::path& directory : directories_) {
        std::error_code error; // files may come and go while an editor saves them
        for (fs::recursive_directory_iterator i(directory, error), end; !error && i != end; i.increment(error)) {
            if (i->path().extension() != ".slang") continue;
            std::error_code gone;
            const auto time = i->last_write_time(gone);
            if (!gone) times[i->path()] = time;
        }
    }
    return times;
}

bool ShaderWatch::poll() {
    if (command_.empty()) return false;
    if (build_) {
        int status = 0;
        if (!SDL_WaitProcess(build_, false, &status)) return false;
        SDL_DestroyProcess(build_);
        build_ = nullptr;
        if (status) SDL_LogError(SDL_LOG_CATEGORY_RENDER, "shaders did not compile; the old ones stay in use");
        return status == 0;
    }
    const uint64_t now = SDL_GetTicks();
    if (now < next_look_) return false;
    next_look_ = now + 200;
    Times times = look();
    if (times == seen_) return false;
    seen_ = std::move(times);

    std::vector<const char*> args;
    for (const std::string& a : command_) args.push_back(a.c_str());
    args.push_back(nullptr);
    build_ = SDL_CreateProcess(args.data(), false);
    if (!build_) SDL_LogError(SDL_LOG_CATEGORY_RENDER, "cannot compile shaders: %s", SDL_GetError());
    return false;
}

} // namespace mist
