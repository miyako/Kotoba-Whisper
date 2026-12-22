#include <filesystem>
#include <string>
#include <vector>

#include "internal.hpp"
#include "kotoba/cli.hpp"
#include "kotoba/log.hpp"
#include "kotoba/model.hpp"
#include "kotoba/protocol.hpp"
#include "kotoba/text.hpp"

namespace kotoba::cli::internal {
namespace {

void emit_object(const std::string& json) {
  std::string line = json;
  line.push_back('\n');
  std::fwrite(line.data(), 1, line.size(), stdout);
  std::fflush(stdout);
}

std::string manifest_summary(const model::ModelManifest& manifest,
                             const std::filesystem::path& directory) {
  std::string body;
  body += "\"modelId\":" + protocol::json_string(manifest.model_id);
  body += ",\"displayName\":" + protocol::json_string(manifest.display_name);
  body += ",\"modelFamily\":" + protocol::json_string(manifest.model_family);
  body += ",\"modelVersion\":" + protocol::json_string(manifest.model_version);
  body += ",\"architecture\":" + protocol::json_string(manifest.architecture);
  body += ",\"quantization\":" + protocol::json_string(manifest.quantization);
  body += ",\"path\":" + protocol::json_string(directory.string());
  body += ",\"languages\":[";
  for (size_t i = 0; i < manifest.languages.size(); ++i) {
    if (i > 0) {
      body += ",";
    }
    body += protocol::json_string(manifest.languages[i]);
  }
  body += "]";
  return "{" + body + "}";
}

std::vector<std::filesystem::path> discover_installations() {
  std::vector<std::filesystem::path> roots;
  std::filesystem::path component = model::ModelDiscovery::component_model_directory();
  roots.push_back(component);
  roots.push_back(model::ModelDiscovery::user_model_directory("").parent_path());

  std::vector<std::filesystem::path> found;
  for (const auto& root : roots) {
    std::error_code error;
    if (!std::filesystem::is_directory(root, error)) {
      continue;
    }
    if (std::filesystem::is_regular_file(root / "manifest.json", error)) {
      found.push_back(root);
      continue;
    }
    for (const auto& entry : std::filesystem::directory_iterator(root, error)) {
      if (!entry.is_directory()) {
        continue;
      }
      if (std::filesystem::is_regular_file(entry.path() / "manifest.json", error)) {
        found.push_back(entry.path());
      }
    }
  }
  return found;
}

int run_list() {
  std::string items;
  for (const auto& directory : discover_installations()) {
    model::ModelManifest manifest;
    Error error;
    if (!model::ManifestReader::load(directory, manifest, error)) {
      continue;
    }
    if (!items.empty()) {
      items += ",";
    }
    items += manifest_summary(manifest, directory);
  }
  emit_object("{\"protocol\":1,\"models\":[" + items + "]}");
  return kExitOk;
}

int run_info(const Arguments& arguments) {
  Error error;
  if (arguments.model.empty()) {
    error = {ErrorCategory::Arguments, "invalid_arguments", "models info requires --model PATH",
             true, std::string()};
    return report_error(error, arguments.json_errors);
  }
  std::filesystem::path directory(arguments.model);
  model::ModelManifest manifest;
  if (!model::ManifestReader::load(directory, manifest, error)) {
    return report_error(error, arguments.json_errors);
  }
  model::ValidationResult validation =
      model::ModelValidator::validate(directory, manifest, false, error);
  // The summary already is a JSON object: strip its braces before extending it.
  std::string summary = manifest_summary(manifest, directory);
  std::string body = summary.substr(1, summary.size() - 2);
  body += ",\"engine\":{\"name\":" + protocol::json_string(manifest.engine_name) +
          ",\"format\":" + protocol::json_string(manifest.engine_format) +
          ",\"minimumVersion\":" + protocol::json_string(manifest.engine_minimum_version) + "}";
  body += ",\"audio\":{\"sampleRate\":" + std::to_string(manifest.sample_rate) +
          ",\"channels\":" + std::to_string(manifest.channels) +
          ",\"melBins\":" + std::to_string(manifest.mel_bins) + "}";
  body += ",\"source\":{\"repository\":" + protocol::json_string(manifest.source_repository) +
          ",\"revision\":" + protocol::json_string(manifest.source_revision) +
          ",\"license\":" + protocol::json_string(manifest.source_license) + "}";
  body += ",\"fileCount\":" + std::to_string(manifest.files.size());
  body += ",\"totalBytes\":" + std::to_string(validation.total_bytes);
  body += ",\"valid\":" + std::string(validation.valid ? "true" : "false");
  emit_object("{\"protocol\":1," + body + "}");
  return validation.valid ? kExitOk : 3;
}

int run_validate(const Arguments& arguments) {
  Error error;
  if (arguments.model.empty()) {
    error = {ErrorCategory::Arguments, "invalid_arguments",
             "models validate requires --model PATH", true, std::string()};
    return report_error(error, arguments.json_errors);
  }
  std::filesystem::path directory(arguments.model);
  model::ModelManifest manifest;
  if (!model::ManifestReader::load(directory, manifest, error)) {
    return report_error(error, arguments.json_errors);
  }
  model::ValidationResult validation =
      model::ModelValidator::validate(directory, manifest, true, error);
  std::string missing;
  for (const auto& item : validation.missing_files) {
    if (!missing.empty()) {
      missing += ",";
    }
    missing += protocol::json_string(item);
  }
  std::string invalid;
  for (const auto& item : validation.invalid_files) {
    if (!invalid.empty()) {
      invalid += ",";
    }
    invalid += protocol::json_string(item);
  }
  std::string warnings;
  for (const auto& item : validation.warnings) {
    if (!warnings.empty()) {
      warnings += ",";
    }
    warnings += protocol::json_string(item);
  }
  std::string body;
  body += "\"protocol\":1";
  body += ",\"valid\":" + std::string(validation.valid ? "true" : "false");
  body += ",\"modelId\":" + protocol::json_string(manifest.model_id);
  body += ",\"verifiedFiles\":" + std::to_string(validation.verified_files);
  body += ",\"totalBytes\":" + std::to_string(validation.total_bytes);
  body += ",\"missingFiles\":[" + missing + "]";
  body += ",\"invalidFiles\":[" + invalid + "]";
  body += ",\"warnings\":[" + warnings + "]";
  emit_object("{" + body + "}");
  return validation.valid ? kExitOk : 3;
}

}  // namespace

int run_models(const Arguments& arguments, const std::string& version) {
  (void)version;
  std::string subcommand = arguments.positional.empty() ? std::string("list")
                                                        : to_lower(arguments.positional[0]);
  if (subcommand == "list") {
    return run_list();
  }
  if (subcommand == "info") {
    return run_info(arguments);
  }
  if (subcommand == "validate") {
    return run_validate(arguments);
  }
  if (subcommand == "download") {
    Error error = {ErrorCategory::Network, "unsupported_capability",
                   "models download is not implemented by this build; install the model "
                   "directory from Hugging Face and pass --model",
                   true, "see README.md for the model preparation steps"};
    return report_error(error, arguments.json_errors);
  }
  Error error = {ErrorCategory::Arguments, "invalid_arguments",
                 "Unknown models subcommand", true, "subcommand=" + subcommand};
  return report_error(error, arguments.json_errors);
}

int run_check(const Arguments& arguments, const std::string& version) {
  (void)version;
  Error error;
  if (arguments.model.empty()) {
    error = {ErrorCategory::Arguments, "invalid_arguments", "check requires --model PATH", true,
             std::string()};
    return report_error(error, arguments.json_errors);
  }
  ModelContext context;
  if (!resolve_model(arguments, context, error)) {
    return report_error(error, arguments.json_errors);
  }
  model::ValidationResult validation =
      model::ModelValidator::validate(context.directory, context.manifest, true, error);
  if (!validation.valid) {
    return report_error(error, arguments.json_errors);
  }
  std::unique_ptr<inference::Engine> engine;
  const auto started = std::chrono::steady_clock::now();
  if (!open_engine(arguments, context, engine, error)) {
    return report_error(error, arguments.json_errors);
  }
  const double load_seconds =
      std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
  const inference::EngineInfo& info = engine->info();
  std::string body;
  body += "\"protocol\":1";
  body += ",\"ok\":true";
  body += ",\"modelId\":" + protocol::json_string(info.model_id);
  body += ",\"architecture\":" + protocol::json_string(info.architecture);
  body += ",\"engine\":" + protocol::json_string(info.engine);
  body += ",\"engineVersion\":" + protocol::json_string(info.engine_version);
  body += ",\"computeType\":" + protocol::json_string(info.compute_type);
  body += ",\"melBins\":" + std::to_string(info.mel_bins);
  body += ",\"verifiedFiles\":" + std::to_string(validation.verified_files);
  body += ",\"totalBytes\":" + std::to_string(validation.total_bytes);
  body += ",\"loadSeconds\":" + std::to_string(load_seconds);
  emit_object("{" + body + "}");
  return kExitOk;
}

}  // namespace kotoba::cli::internal
