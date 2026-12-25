#include "log.h"

#include <SDL3/SDL_log.h>

#include <unordered_set>

namespace mist {

void warn_once(const std::string& message) {
    static std::unordered_set<std::string> seen;
    if (seen.insert(message).second) SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "%s", message.c_str());
}

} // namespace mist
