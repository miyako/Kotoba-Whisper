#pragma once

#include <filesystem>
#include <memory>
#include <string>

#include "kotoba/cli.hpp"
#include "kotoba/inference.hpp"
#include "kotoba/model.hpp"

namespace kotoba::cli::internal {

struct ModelContext {
  model::ModelManifest manifest;
  std::filesystem::path directory;
  std::string source;
};

// Resolves and validates the model selected by the arguments.
bool resolve_model(const Arguments& arguments, ModelContext& context, Error& error);

// Creates the inference engine for a resolved model.
bool open_engine(const Arguments& arguments, const ModelContext& context,
                 std::unique_ptr<inference::Engine>& engine, Error& error);

// Maps CLI arguments to decoding options, rejecting options whose semantics are
// not implemented rather than silently accepting them (DESIGN.md 6.4).
bool decode_options(const Arguments& arguments, inference::DecodeOptions& options,
                    Error& error);


int run_transcribe(const Arguments& arguments, const std::string& version);
int run_serve(const Arguments& arguments, const std::string& version);
int run_models(const Arguments& arguments, const std::string& version);
int run_check(const Arguments& arguments, const std::string& version);

}  // namespace kotoba::cli::internal

namespace kotoba::cli {

// Implemented in output.cpp; declared here because only the CLI build needs them.
std::string render_transcript(const inference::Transcript& transcript,
                              const Arguments& arguments, const std::string& source_name,
                              const std::string& version);

bool write_output(const std::string& path, const std::string& content, Error& error);

}  // namespace kotoba::cli
