#pragma once

#include <mist/log.h>

namespace mist {

void warn(const std::string& message);
// For mistakes that would otherwise be reported on every frame.
void warn_once(const std::string& message);
void log_error(const std::string& message);

} // namespace mist
