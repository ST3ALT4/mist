#pragma once

#include <string>

namespace mist {

// For mistakes that would otherwise be reported on every frame.
void warn_once(const std::string& message);

} // namespace mist
