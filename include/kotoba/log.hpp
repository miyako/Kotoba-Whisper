#pragma once

#include <string>

namespace kotoba {

enum class LogLevel { Debug, Info, Warn, Error };

// Diagnostics always go to stderr; stdout is reserved for protocol events and
// command results (DESIGN.md section 7.2 item 8).
class Log {
 public:
  static void set_level(LogLevel level);
  static LogLevel level();
  static void write(LogLevel level, const std::string& message);
  static void debug(const std::string& message);
  static void info(const std::string& message);
  static void warn(const std::string& message);
  static void error(const std::string& message);
};

}  // namespace kotoba
