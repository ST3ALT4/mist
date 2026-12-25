#include "log.h"

#include <SDL3/SDL_log.h>

#include <unordered_set>

namespace mist {

void log(const std::string& message) { SDL_Log("%s", message.c_str()); }

void warn(const std::string& message) { SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "%s", message.c_str()); }

void warn_once(const std::string& message) {
    static std::unordered_set<std::string> seen;
    if (seen.insert(message).second) warn(message);
}

void log_error(const std::string& message) { SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", message.c_str()); }

} // namespace mist
