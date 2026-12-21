#include "kotoba/model.hpp"

#include <cstdlib>
#include <string>
#include <vector>

#include "kotoba/log.hpp"
#include "kotoba/platform.hpp"

namespace kotoba::model {
namespace {

std::filesystem::path executable_directory() {
  std::string executable = executable_path();
  if (executable.empty()) {
    return std::filesystem::current_path();
  }
  return std::filesystem::path(executable).parent_path();
}

bool is_model_directory(const std::filesystem::path& directory) {
  std::error_code error;
  return std::filesystem::is_regular_file(directory / "manifest.json", error);
}

}  // namespace

std::filesystem::path ModelDiscovery::component_model_directory() {
  std::filesystem::path executable = executable_directory();
  return executable.parent_path().parent_path() / "Resources" / "Models";
}

std::filesystem::path ModelDiscovery::user_model_directory(const std::string& model_id) {
#if defined(_WIN32)
  const char* local = std::getenv("LOCALAPPDATA");
  std::filesystem::path base = local != nullptr && *local != '\0'
                                   ? std::filesystem::path(local)
                                   : std::filesystem::path(".");
  return base / "KotobaWhisper" / "Models" / model_id;
#elif defined(__APPLE__)
  const char* home = std::getenv("HOME");
  std::filesystem::path base = home != nullptr && *home != '\0'
                                   ? std::filesystem::path(home)
                                   : std::filesystem::path(".");
  return base / "Library" / "Application Support" / "KotobaWhisper" / "Models" / model_id;
#else
  const char* home = std::getenv("HOME");
  std::filesystem::path base = home != nullptr && *home != '\0'
                                   ? std::filesystem::path(home)
                                   : std::filesystem::path(".");
  return base / ".local" / "share" / "KotobaWhisper" / "Models" / model_id;
#endif
}

bool ModelDiscovery::resolve(const std::string& explicit_path, const std::string& cache_dir,
                             const std::string& model_id, ModelLocation& location,
                             Error& error) {
  std::vector<std::pair<std::filesystem::path, std::string>> candidates;
  if (!explicit_path.empty()) {
    candidates.emplace_back(std::filesystem::path(explicit_path), "argument");
  }
  if (!cache_dir.empty()) {
    std::filesystem::path base(cache_dir);
    candidates.emplace_back(base / model_id, "cache-dir");
    candidates.emplace_back(base, "cache-dir");
  }
  std::filesystem::path component = component_model_directory();
  if (!model_id.empty()) {
    candidates.emplace_back(component / model_id, "component");
  }
  candidates.emplace_back(component, "component");
  if (!model_id.empty()) {
    candidates.emplace_back(user_model_directory(model_id), "user");
  }

  std::string searched;
  for (const auto& candidate : candidates) {
    std::error_code status_error;
    if (!std::filesystem::exists(candidate.first, status_error)) {
      continue;
    }
    if (!is_model_directory(candidate.first)) {
      if (candidate.second == "argument") {
        error = {ErrorCategory::Model, "model_invalid",
                 "The directory passed to --model does not contain manifest.json", true,
                 candidate.first.string()};
        return false;
      }
      continue;
    }
    location.directory = candidate.first;
    location.source = candidate.second;
    Log::debug("model resolved from " + candidate.second + ": " + candidate.first.string());
    return true;
  }
  if (!explicit_path.empty() && !std::filesystem::exists(explicit_path)) {
    error = {ErrorCategory::Model, "model_missing", "The model directory passed to --model does not exist",
             true, "path=" + explicit_path};
    return false;
  }
  error = {ErrorCategory::Model, "model_not_found",
           "No installed model was found. Install a model directory and pass --model, or set "
           "--cache-dir",
           true, "searched: " + component.string()};
  return false;
}

}  // namespace kotoba::model
