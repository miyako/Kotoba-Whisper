#include "kotoba/platform.hpp"

#include <cstring>

#if defined(_WIN32)
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#include <sys/types.h>
#include <sys/sysctl.h>
#include <sys/utsname.h>
#else
#include <unistd.h>
#include <sys/utsname.h>
#endif

namespace kotoba {

std::string executable_path() {
#if defined(_WIN32)
  wchar_t buffer[MAX_PATH * 4];
  DWORD length = GetModuleFileNameW(nullptr, buffer, sizeof(buffer) / sizeof(buffer[0]));
  if (length == 0 || length >= sizeof(buffer) / sizeof(buffer[0])) {
    return std::string();
  }
  int size = WideCharToMultiByte(CP_UTF8, 0, buffer, static_cast<int>(length), nullptr, 0,
                                 nullptr, nullptr);
  if (size <= 0) {
    return std::string();
  }
  std::string path(static_cast<size_t>(size), '\0');
  WideCharToMultiByte(CP_UTF8, 0, buffer, static_cast<int>(length), &path[0], size, nullptr,
                      nullptr);
  return path;
#elif defined(__APPLE__)
  uint32_t size = 0;
  _NSGetExecutablePath(nullptr, &size);
  if (size == 0) {
    return std::string();
  }
  std::string buffer(size, '\0');
  if (_NSGetExecutablePath(&buffer[0], &size) != 0) {
    return std::string();
  }
  char resolved[4096];
  if (realpath(buffer.c_str(), resolved) == nullptr) {
    return std::string(buffer.c_str());
  }
  return std::string(resolved);
#else
  char buffer[4096];
  ssize_t length = readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
  if (length <= 0) {
    return std::string();
  }
  buffer[length] = '\0';
  return std::string(buffer);
#endif
}

std::string platform_name() {
#if defined(_WIN32)
  return "Windows";
#elif defined(__APPLE__)
  return "macOS";
#else
  return "Linux";
#endif
}

std::string host_architecture() {
#if defined(_WIN32)
#if defined(_M_ARM64) || defined(__aarch64__)
  return "arm64";
#else
  return "x64";
#endif
#elif defined(__APPLE__)
  int value = 0;
  size_t size = sizeof(value);
  if (sysctlbyname("hw.optional.arm64", &value, &size, nullptr, 0) == 0 && value == 1) {
    return "arm64";
  }
  return "x64";
#elif defined(__aarch64__) || defined(__arm64__)
  return "arm64";
#else
  return "x64";
#endif
}

std::string platform_version() {
#if defined(_WIN32)
  return "Windows";
#else
  struct utsname info;
  if (uname(&info) != 0) {
    return std::string();
  }
  return std::string(info.sysname) + " " + info.release;
#endif
}

}  // namespace kotoba
