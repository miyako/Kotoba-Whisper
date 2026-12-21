#pragma once

#include <string>

namespace kotoba {

// Absolute path of the running executable (empty when it cannot be resolved).
std::string executable_path();

// "macOS", "Windows" or the raw OS name.
std::string platform_name();

// Host CPU family as reported by the OS: "arm64" or "x64".
std::string host_architecture();

// Human readable OS version string.
std::string platform_version();

}  // namespace kotoba
