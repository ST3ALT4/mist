#pragma once

#include <string>

namespace mist {

// Writes a line to the terminal, or to logcat on Android.
void log(const std::string& message);

} // namespace mist
