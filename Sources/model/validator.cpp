#include "kotoba/model.hpp"

#include <algorithm>
#include <system_error>

#include "kotoba/log.hpp"
#include "kotoba/sha256.hpp"

namespace kotoba::model {

ValidationResult ModelValidator::validate(const std::filesystem::path& directory,
                                          const ModelManifest& manifest, bool verify_hashes,
                                          Error& error) {
  ValidationResult result;
  if (!std::filesystem::is_directory(directory)) {
    error = {ErrorCategory::Model, "model_missing", "Model directory does not exist", true,
             directory.string()};
    return result;
  }
  if (manifest.architecture != "whisper") {
    error = {ErrorCategory::Model, "incompatible_model",
             "Only the Whisper architecture is supported by this engine", true,
             "architecture=" + manifest.architecture};
    return result;
  }

  for (const auto& file : manifest.files) {
    std::filesystem::path path = directory / std::filesystem::path(file.path);
    std::error_code status_error;
    bool exists = std::filesystem::is_regular_file(path, status_error);
    if (!exists) {
      if (file.required) {
        result.missing_files.push_back(file.path);
      } else {
        result.warnings.push_back("optional file missing: " + file.path);
      }
      continue;
    }
    std::uintmax_t size = std::filesystem::file_size(path, status_error);
    if (status_error) {
      result.invalid_files.push_back(file.path + " (unreadable)");
      continue;
    }
    result.total_bytes += static_cast<uint64_t>(size);
    if (file.has_size && static_cast<uint64_t>(size) != file.size_bytes) {
      result.invalid_files.push_back(file.path + " (size " + std::to_string(size) +
                                     " != " + std::to_string(file.size_bytes) + ")");
      continue;
    }
    if (verify_hashes && !file.sha256.empty()) {
      std::string digest;
      std::string failure;
      if (!sha256_file(path, digest, failure)) {
        result.invalid_files.push_back(file.path + " (" + failure + ")");
        continue;
      }
      std::string expected = file.sha256;
      std::transform(expected.begin(), expected.end(), expected.begin(),
                     [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
      if (digest != expected) {
        result.invalid_files.push_back(file.path + " (sha256 mismatch)");
        continue;
      }
    } else if (!verify_hashes) {
      result.warnings.push_back("digest not verified for " + file.path);
    }
    ++result.verified_files;
  }

  result.valid = result.missing_files.empty() && result.invalid_files.empty();
  if (!result.valid) {
    std::string detail;
    for (const auto& missing : result.missing_files) {
      if (!detail.empty()) detail += "; ";
      detail += "missing: " + missing;
    }
    for (const auto& invalid : result.invalid_files) {
      if (!detail.empty()) detail += "; ";
      detail += "invalid: " + invalid;
    }
    error = {ErrorCategory::Model, "model_incomplete",
             "The model directory does not match its manifest", true, detail};
  }
  Log::debug("model validation: " + std::to_string(result.verified_files) + " files, " +
             std::to_string(result.total_bytes) + " bytes");
  return result;
}

}  // namespace kotoba::model
