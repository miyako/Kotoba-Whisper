#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "kotoba/error.hpp"

namespace kotoba::model {

struct ModelFile {
  std::string path;
  bool required = true;
  std::string sha256;  // empty when the manifest does not pin a digest
  uint64_t size_bytes = 0;
  bool has_size = false;
};

struct ModelCapabilities {
  bool transcription = false;
  bool translation = false;
  bool segment_timestamps = false;
  bool word_timestamps = false;
  bool streaming = false;
  bool speaker_diarization = false;
  bool punctuation = false;
};

struct ModelManifest {
  uint32_t schema_version = 0;

  std::string model_id;
  std::string display_name;
  std::string model_family;
  std::string model_version;
  std::string architecture;

  std::string engine_name;
  std::string engine_minimum_version;
  std::string engine_format;

  std::string source_repository;
  std::string source_revision;
  std::string source_license;

  std::string quantization;
  std::string default_cpu_compute_type;

  uint32_t sample_rate = 16000;
  uint32_t channels = 1;
  std::string sample_format = "float32";
  uint32_t mel_bins = 80;

  ModelCapabilities capabilities;
  std::vector<std::string> languages;
  std::vector<ModelFile> files;
};

struct ValidationResult {
  bool valid = false;
  uint64_t total_bytes = 0;
  uint32_t verified_files = 0;
  std::vector<std::string> missing_files;
  std::vector<std::string> invalid_files;
  std::vector<std::string> warnings;
};

// Reads and structurally validates `manifest.json` (DESIGN.md section 5.2).
class ManifestReader {
 public:
  static bool load(const std::filesystem::path& directory, ModelManifest& manifest,
                   Error& error);
  static bool parse(const std::string& json, ModelManifest& manifest, Error& error);
};

class ModelValidator {
 public:
  // `verify_hashes` streams every pinned file through SHA-256; it is skipped by
  // commands that only need the model to be present.
  static ValidationResult validate(const std::filesystem::path& directory,
                                   const ModelManifest& manifest,
                                   bool verify_hashes, Error& error);
};

struct ModelLocation {
  std::filesystem::path directory;
  std::string source;  // argument | cache-dir | component | user
};

// Discovery order: --model, --cache-dir, component model directory, platform
// user model directory (DESIGN.md section 5.4).
class ModelDiscovery {
 public:
  static std::filesystem::path component_model_directory();
  static std::filesystem::path user_model_directory(const std::string& model_id);

  static bool resolve(const std::string& explicit_path, const std::string& cache_dir,
                      const std::string& model_id, ModelLocation& location, Error& error);
};

}  // namespace kotoba::model
