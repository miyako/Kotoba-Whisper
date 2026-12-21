#include "kotoba/model.hpp"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

#include <json/json.h>

#include "kotoba/log.hpp"

namespace kotoba::model {
namespace {

constexpr uint32_t kSchemaVersion = 1;

bool read_text_file(const std::filesystem::path& path, std::string& text, Error& error) {
  std::ifstream stream(path, std::ios::binary);
  if (!stream) {
    error = {ErrorCategory::Model, "model_missing", "manifest.json could not be read", true,
             path.string()};
    return false;
  }
  text.assign(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
  return true;
}

bool require_string(const Json::Value& object, const char* field, std::string& target,
                    Error& error, const char* context) {
  const Json::Value& value = object[field];
  if (!value.isString()) {
    error = {ErrorCategory::Model, "malformed_manifest",
             std::string(context) + ": field '" + field + "' must be a string", true,
             std::string()};
    annotate(error, field, value.isNull() ? "null" : value.toStyledString());
    return false;
  }
  target = value.asString();
  return true;
}

std::string optional_string(const Json::Value& object, const char* field) {
  const Json::Value& value = object[field];
  return value.isString() ? value.asString() : std::string();
}

bool optional_uint(const Json::Value& object, const char* field, uint32_t& target, Error& error,
                   const char* context) {
  const Json::Value& value = object[field];
  if (value.isNull()) {
    return true;
  }
  if (!value.isUInt() && !(value.isInt() && value.asInt() >= 0)) {
    error = {ErrorCategory::Model, "malformed_manifest",
             std::string(context) + ": field '" + field + "' must be a positive integer", true,
             std::string()};
    return false;
  }
  target = value.asUInt();
  return true;
}

}  // namespace

bool ManifestReader::parse(const std::string& json, ModelManifest& manifest, Error& error) {
  Json::CharReaderBuilder builder;
  builder["collectComments"] = false;
  builder["failIfExtra"] = true;
  Json::CharReader* reader = builder.newCharReader();
  Json::Value root;
  std::string failures;
  bool ok = reader->parse(json.data(), json.data() + json.size(), &root, &failures);
  delete reader;
  if (!ok) {
    error = {ErrorCategory::Model, "malformed_manifest", "manifest is not valid JSON", true,
             failures};
    return false;
  }
  if (!root.isObject()) {
    error = {ErrorCategory::Model, "malformed_manifest",
             "manifest must be a JSON object", true, std::string()};
    return false;
  }
  const Json::Value& schema = root["schemaVersion"];
  if (!schema.isUInt()) {
    error = {ErrorCategory::Model, "malformed_manifest",
             "manifest: field 'schemaVersion' must be an integer", true, std::string()};
    return false;
  }
  manifest.schema_version = schema.asUInt();
  if (manifest.schema_version != kSchemaVersion) {
    error = {ErrorCategory::Model, "unsupported_schema_version",
             "Unsupported model manifest schema version", true,
             "schemaVersion=" + std::to_string(manifest.schema_version)};
    return false;
  }
  if (!require_string(root, "modelId", manifest.model_id, error, "manifest") ||
      !require_string(root, "architecture", manifest.architecture, error, "manifest")) {
    return false;
  }
  if (manifest.model_id.empty() || manifest.model_id.size() > 128) {
    error = {ErrorCategory::Model, "malformed_manifest", "modelId must be 1-128 characters",
             true, std::string()};
    return false;
  }
  manifest.display_name = optional_string(root, "displayName");
  manifest.model_family = optional_string(root, "modelFamily");
  manifest.model_version = optional_string(root, "modelVersion");

  const Json::Value& engine = root["engine"];
  if (engine.isObject()) {
    manifest.engine_name = optional_string(engine, "name");
    manifest.engine_minimum_version = optional_string(engine, "minimumVersion");
    manifest.engine_format = optional_string(engine, "format");
  } else if (root["engine"].isNull()) {
    error = {ErrorCategory::Model, "malformed_manifest", "manifest: field 'engine' is required",
             true, std::string()};
    return false;
  }

  const Json::Value& source = root["source"];
  if (source.isObject()) {
    manifest.source_repository = optional_string(source, "repository");
    manifest.source_revision = optional_string(source, "revision");
    manifest.source_license = optional_string(source, "license");
  }

  const Json::Value& quantization = root["quantization"];
  if (quantization.isObject()) {
    manifest.quantization = optional_string(quantization, "format");
    manifest.default_cpu_compute_type = optional_string(quantization, "defaultCpuComputeType");
  } else if (quantization.isString()) {
    manifest.quantization = quantization.asString();
  }
  if (manifest.quantization.empty()) {
    error = {ErrorCategory::Model, "malformed_manifest",
             "manifest: 'quantization.format' is required", true, std::string()};
    return false;
  }

  const Json::Value& audio = root["audio"];
  if (audio.isObject()) {
    if (!optional_uint(audio, "sampleRate", manifest.sample_rate, error, "manifest.audio") ||
        !optional_uint(audio, "channels", manifest.channels, error, "manifest.audio") ||
        !optional_uint(audio, "melBins", manifest.mel_bins, error, "manifest.audio")) {
      return false;
    }
    std::string format = optional_string(audio, "sampleFormat");
    if (!format.empty()) {
      manifest.sample_format = format;
    }
  } else {
    error = {ErrorCategory::Model, "malformed_manifest",
             "manifest: 'audio' must be an object", true, std::string()};
    return false;
  }
  if (manifest.sample_rate != 16000) {
    error = {ErrorCategory::Model, "incompatible_manifest",
             "Only 16 kHz models are supported by this engine", true,
             "audio.sampleRate=" + std::to_string(manifest.sample_rate)};
    return false;
  }
  if (manifest.channels != 1) {
    error = {ErrorCategory::Model, "incompatible_manifest",
             "Only mono models are supported by this engine", true,
             "audio.channels=" + std::to_string(manifest.channels)};
    return false;
  }

  const Json::Value& capabilities = root["capabilities"];
  if (capabilities.isObject()) {
    manifest.capabilities.transcription = capabilities["transcription"].asBool();
    manifest.capabilities.translation = capabilities["translation"].asBool();
    manifest.capabilities.segment_timestamps = capabilities["segmentTimestamps"].asBool();
    manifest.capabilities.word_timestamps = capabilities["wordTimestamps"].asBool();
    manifest.capabilities.streaming = capabilities["streaming"].asBool();
    manifest.capabilities.speaker_diarization = capabilities["speakerDiarization"].asBool();
    manifest.capabilities.punctuation = capabilities["punctuation"].asBool();
  }

  const Json::Value& languages = root["languages"];
  if (languages.isArray()) {
    for (const auto& language : languages) {
      if (!language.isString()) {
        error = {ErrorCategory::Model, "malformed_manifest",
                 "manifest: 'languages' must contain strings", true, std::string()};
        return false;
      }
      manifest.languages.push_back(language.asString());
    }
  }
  if (manifest.languages.empty()) {
    manifest.languages.push_back("ja");
  }

  const Json::Value& files = root["files"];
  if (!files.isArray() || files.empty()) {
    error = {ErrorCategory::Model, "malformed_manifest",
             "manifest: 'files' must be a nonempty array", true, std::string()};
    return false;
  }
  for (const auto& entry : files) {
    if (!entry.isObject()) {
      error = {ErrorCategory::Model, "malformed_manifest",
               "manifest: 'files' entries must be objects", true, std::string()};
      return false;
    }
    ModelFile file;
    if (!require_string(entry, "path", file.path, error, "manifest.files")) {
      return false;
    }
    if (file.path.empty() || file.path.find("..") != std::string::npos ||
        file.path.front() == '/' || file.path.front() == '\\') {
      error = {ErrorCategory::Model, "malformed_manifest",
               "manifest: file paths must be relative and must not escape the model directory",
               true, "path=" + file.path};
      return false;
    }
    const Json::Value& required = entry["required"];
    file.required = required.isNull() ? true : required.asBool();
    file.sha256 = optional_string(entry, "sha256");
    const Json::Value& size = entry["size"];
    if (size.isUInt()) {
      file.size_bytes = size.asUInt64();
      file.has_size = true;
    }
    manifest.files.push_back(file);
  }
  return true;
}

bool ManifestReader::load(const std::filesystem::path& directory, ModelManifest& manifest,
                          Error& error) {
  std::string text;
  if (!read_text_file(directory / "manifest.json", text, error)) {
    return false;
  }
  if (!parse(text, manifest, error)) {
    return false;
  }
  Log::debug("manifest loaded: " + manifest.model_id + " (" + manifest.architecture + ")");
  return true;
}

}  // namespace kotoba::model
