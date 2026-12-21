#include "kotoba/log.hpp"

#include <cstdio>
#include <mutex>

namespace kotoba {
namespace {

std::mutex g_mutex;
LogLevel g_level = LogLevel::Warn;

const char* name(LogLevel level) {
  switch (level) {
    case LogLevel::Debug:
      return "debug";
    case LogLevel::Info:
      return "info";
    case LogLevel::Warn:
      return "warn";
    case LogLevel::Error:
      return "error";
  }
  return "info";
}

}  // namespace

void Log::set_level(LogLevel level) { g_level = level; }

LogLevel Log::level() { return g_level; }

void Log::write(LogLevel level, const std::string& message) {
  if (static_cast<int>(level) < static_cast<int>(g_level)) {
    return;
  }
  std::lock_guard<std::mutex> guard(g_mutex);
  std::fprintf(stderr, "[%s] %s\n", name(level), message.c_str());
  std::fflush(stderr);
}

void Log::debug(const std::string& message) { write(LogLevel::Debug, message); }
void Log::info(const std::string& message) { write(LogLevel::Info, message); }
void Log::warn(const std::string& message) { write(LogLevel::Warn, message); }
void Log::error(const std::string& message) { write(LogLevel::Error, message); }

}  // namespace kotoba
