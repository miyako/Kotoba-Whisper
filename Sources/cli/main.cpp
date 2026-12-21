#include <cstdio>
#include <string>

#include "kotoba/cli.hpp"
#include "kotoba/error.hpp"

#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#endif

#if !defined(KOTOBA_CLI_VERSION)
#define KOTOBA_CLI_VERSION "0.0.0"
#endif

namespace {

std::string executable_basename(const char* path) {
  if (path == nullptr) {
    return "kotoba-cli";
  }
  std::string value(path);
  size_t slash = value.find_last_of("/\\");
  if (slash != std::string::npos) {
    value = value.substr(slash + 1);
  }
  size_t dot = value.find_last_of('.');
  if (dot != std::string::npos && dot > 0) {
    std::string extension = value.substr(dot);
    if (extension == ".exe" || extension == ".EXE") {
      value = value.substr(0, dot);
    }
  }
  return value.empty() ? std::string("kotoba-cli") : value;
}

}  // namespace

int main(int argc, char** argv) {
#if defined(_WIN32)
  // The protocol requires LF framing on stdout and stderr and binary PCM on
  // stdin, so every standard stream must bypass CRT text-mode translation.
  _setmode(_fileno(stdout), _O_BINARY);
  _setmode(_fileno(stderr), _O_BINARY);
  _setmode(_fileno(stdin), _O_BINARY);
  SetConsoleOutputCP(CP_UTF8);
#endif

  kotoba::cli::Arguments arguments;
  arguments.executable_name = executable_basename(argc > 0 ? argv[0] : nullptr);

  kotoba::Error error;
  if (!kotoba::cli::parse(argc, argv, arguments, error)) {
    return kotoba::cli::report_error(error, true);
  }
  return kotoba::cli::run(arguments, KOTOBA_CLI_VERSION);
}
