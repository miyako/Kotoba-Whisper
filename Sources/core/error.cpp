#include "kotoba/error.hpp"

namespace kotoba {

int exit_code_for(const Error& error) {
  switch (error.category) {
    case ErrorCategory::Arguments:
    case ErrorCategory::Configuration:
      return kExitArguments;
    case ErrorCategory::Model:
      return kExitModel;
    case ErrorCategory::Audio:
    case ErrorCategory::Permission:
      return kExitAudio;
    case ErrorCategory::Inference:
      return kExitInference;
    case ErrorCategory::Network:
      return kExitNetwork;
    case ErrorCategory::Output:
    case ErrorCategory::Protocol:
      return kExitOutput;
    case ErrorCategory::Internal:
      return 1;
  }
  return 1;
}

void annotate(Error& error, const std::string& field, const std::string& value) {
  std::string clipped = value;
  if (clipped.size() > 120) {
    clipped = clipped.substr(0, 117) + "...";
  }
  std::string text = field + "=" + clipped;
  if (error.detail.has_value() && !error.detail->empty()) {
    error.detail = *error.detail + "; " + text;
  } else {
    error.detail = text;
  }
}

}  // namespace kotoba
