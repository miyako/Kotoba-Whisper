#pragma once

#include <optional>
#include <string>

namespace kotoba {

enum class ErrorCategory {
  Arguments,
  Configuration,
  Model,
  Audio,
  Permission,
  Inference,
  Protocol,
  Output,
  Network,
  Internal
};

struct Error {
  ErrorCategory category = ErrorCategory::Internal;
  std::string code = "internal_error";
  std::string message;
  bool fatal = true;
  std::optional<std::string> detail;

  bool empty() const { return code.empty(); }
};

// Exit-code contract (DESIGN.md section 6.8).
enum ExitCode : int {
  kExitOk = 0,
  kExitArguments = 2,
  kExitModel = 3,
  kExitAudio = 4,
  kExitInference = 5,
  kExitNetwork = 6,
  kExitOutput = 7,
  kExitInterrupted = 130
};

// Maps a structured error onto the documented process exit status.
int exit_code_for(const Error& error);

// Adds `field` and its received value to the error detail without leaking
// unbounded user input into the message.
void annotate(Error& error, const std::string& field, const std::string& value);

}  // namespace kotoba
