#include "kotoba/cli.hpp"

#include <cstdio>
#include <filesystem>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "internal.hpp"
#include "kotoba/inference.hpp"
#include "kotoba/log.hpp"
#include "kotoba/model.hpp"
#include "kotoba/platform.hpp"
#include "kotoba/protocol.hpp"
#include "kotoba/text.hpp"

namespace kotoba::cli::internal {

bool resolve_model(const Arguments& arguments, ModelContext& context, Error& error) {
  model::ModelLocation location;
  if (!model::ModelDiscovery::resolve(arguments.model, std::string(), arguments.model_id,
                                      location, error)) {
    return false;
  }
  if (!model::ManifestReader::load(location.directory, context.manifest, error)) {
    return false;
  }
  if (!model::ModelValidator::validate(location.directory, context.manifest, false, error)
           .valid) {
    return false;
  }
  context.directory = location.directory;
  context.source = location.source;
  return true;
}

bool open_engine(const Arguments& arguments, const ModelContext& context,
                 std::unique_ptr<inference::Engine>& engine, Error& error) {
  inference::EngineOptions options;
  options.model_directory = context.directory;
  options.manifest = context.manifest;
  options.requested_compute_type = arguments.compute_type;
  options.threads = arguments.threads;
  engine = inference::create_engine(options, error);
  return engine != nullptr;
}

bool decode_options(const Arguments& arguments, inference::DecodeOptions& options,
                    Error& error) {
  if (arguments.timestamps == TimestampMode::Words) {
    error = {ErrorCategory::Arguments, "unsupported_capability",
             "Word level timestamps are not implemented by this build", true,
             "timestamps=words"};
    return false;
  }
  if (arguments.temperature > 0.0) {
    error = {ErrorCategory::Arguments, "unsupported_capability",
             "Temperature fallback is not implemented; omit --temperature", true,
             "temperature=" + std::to_string(arguments.temperature)};
    return false;
  }
  if (arguments.best_of != 5) {
    error = {ErrorCategory::Arguments, "unsupported_capability",
             "Sampling based decoding is not implemented; --best-of has no effect", true,
             "best-of=" + std::to_string(arguments.best_of)};
    return false;
  }
  if (arguments.condition_on_previous_text) {
    error = {ErrorCategory::Arguments, "unsupported_capability",
             "Cross-utterance conditioning is not implemented; omit "
             "--condition-on-previous-text",
             true, std::string()};
    return false;
  }
  if (!arguments.suppress_tokens.empty()) {
    error = {ErrorCategory::Arguments, "unsupported_capability",
             "--suppress-tokens is not implemented; the model defaults always apply", true,
             "suppress-tokens=" + arguments.suppress_tokens};
    return false;
  }
  if (arguments.partial_interval_ms > 0) {
    error = {ErrorCategory::Arguments, "unsupported_capability",
             "Provisional partial decoding is not implemented in v1", true,
             "partial-interval-ms=" + std::to_string(arguments.partial_interval_ms)};
    return false;
  }
  if (arguments.chunk_ms > 0 && arguments.strategy != "offline-chunked") {
    error = {ErrorCategory::Arguments, "invalid_arguments",
             "--chunk-ms requires --strategy offline-chunked", true,
             "chunk-ms=" + std::to_string(arguments.chunk_ms)};
    return false;
  }

  options.language = arguments.language;
  options.task = "transcribe";
  options.segment_timestamps = arguments.timestamps != TimestampMode::None;
  options.word_timestamps = false;
  options.no_speech_threshold_enabled = arguments.no_speech_threshold < 1.0;
  options.no_speech_threshold = static_cast<float>(arguments.no_speech_threshold);
  options.log_prob_threshold = static_cast<float>(arguments.log_prob_threshold);
  options.beam_size = arguments.beam_size;
  options.best_of = arguments.best_of;
  options.patience = static_cast<float>(arguments.patience);
  options.length_penalty = static_cast<float>(arguments.length_penalty);
  options.repetition_penalty = static_cast<float>(arguments.repetition_penalty);
  options.no_repeat_ngram = arguments.no_repeat_ngram;
  options.initial_prompt = arguments.initial_prompt;
  if (!arguments.hotwords.empty()) {
    options.hotwords = {arguments.hotwords};
  }
  options.max_segment_ms = arguments.vad_options.max_utterance_ms;
  options.min_segment_ms = arguments.vad_options.min_utterance_ms;
  return true;
}

}  // namespace kotoba::cli::internal

namespace kotoba::cli {
namespace {

void emit_object(const std::string& json) {
  std::string line = json;
  line.push_back('\n');
  std::fwrite(line.data(), 1, line.size(), stdout);
  std::fflush(stdout);
}

int run_devices() {
  auto devices = audio::AudioCapture::devices();
  std::string items;
  for (const auto& device : devices) {
    if (!items.empty()) {
      items += ",";
    }
    items += "{\"id\":" + protocol::json_string(device.id) +
             ",\"name\":" + protocol::json_string(device.name) +
             ",\"default\":" + (device.is_default ? "true" : "false") + "}";
  }
  emit_object("{\"protocol\":1,\"devices\":[" + items + "],\"platform\":" +
              protocol::json_string(platform_name()) + "}");
  return kExitOk;
}

int run_permission(const Arguments& arguments) {
  std::string device_id;
  Error error;
  bool granted = false;
  if (arguments.permission_request) {
    // Opening the device is the only reliable cross platform probe: macOS shows
    // its own consent dialog on first use.
    audio::AudioCapture capture;
    granted = capture.default_device_id(device_id, error);
    if (granted) {
      granted = capture.open(device_id, 16000, 1, [](const float*, size_t) {}, error);
      capture.close();
    }
  } else {
    granted = audio::AudioCapture::default_device_id(device_id, error);
  }
  std::string state = granted ? "granted" : "unknown";
  std::string message =
      granted ? "A capture device is available"
              : "Microphone permission could not be confirmed; rerun with --request";
  emit_object("{\"protocol\":1,\"state\":" + protocol::json_string(state) +
              ",\"platform\":" + protocol::json_string(platform_name()) +
              ",\"requested\":" + (arguments.permission_request ? "true" : "false") +
              ",\"message\":" + protocol::json_string(message) + "}");
  return kExitOk;
}

int run_backends() {
  unsigned int threads = std::thread::hardware_concurrency();
  std::string body;
  body += "\"protocol\":1";
  body += ",\"engine\":\"ctranslate2\"";
  body += ",\"engineVersion\":" + protocol::json_string(inference::library_version());
  body += ",\"backends\":[{\"name\":\"cpu\",\"available\":true,\"device\":\"default\"";
  body += ",\"architecture\":" + protocol::json_string(host_architecture());
  body += ",\"threads\":" + std::to_string(threads) + "}]";
  emit_object("{" + body + "}");
  return kExitOk;
}

int run_doctor(const Arguments& arguments, const std::string& version) {
  std::filesystem::path component = model::ModelDiscovery::component_model_directory();
  std::ostringstream out;
  out << "{\"protocol\":1"
      << ",\"version\":" << protocol::json_string(version)
      << ",\"platform\":" << protocol::json_string(platform_name())
      << ",\"platformVersion\":" << protocol::json_string(platform_version())
      << ",\"architecture\":" << protocol::json_string(host_architecture())
      << ",\"executable\":" << protocol::json_string(executable_path())
      << ",\"engine\":\"ctranslate2\""
      << ",\"engineVersion\":" << protocol::json_string(inference::library_version())
      << ",\"componentModelDirectory\":" << protocol::json_string(component.string())
      << ",\"microphone\":" << (audio::AudioCapture::devices().empty() ? "false" : "true")
      << ",\"threads\":" << std::thread::hardware_concurrency()
      << "}";
  (void)arguments;
  emit_object(out.str());
  return kExitOk;
}

}  // namespace

int run(const Arguments& arguments_in, const std::string& version) {
  Arguments arguments = arguments_in;
  if (arguments.verbose && arguments.log_level == "warn") {
    arguments.log_level = "debug";
  }
  if (arguments.log_level == "trace" || arguments.log_level == "debug") {
    Log::set_level(LogLevel::Debug);
  } else if (arguments.log_level == "info") {
    Log::set_level(LogLevel::Info);
  } else if (arguments.log_level == "error") {
    Log::set_level(LogLevel::Error);
  } else if (arguments.log_level == "off") {
    Log::set_level(LogLevel::Error);
  } else {
    Log::set_level(LogLevel::Warn);
  }

  if (arguments.version || arguments.command == "version") {
    emit_object(version_json(version));
    return kExitOk;
  }
  if (arguments.help || arguments.command == "help") {
    std::fputs(help_text(arguments.executable_name, version).c_str(), stdout);
    std::fflush(stdout);
    return kExitOk;
  }

  Error error;
  if (arguments.command == "devices") {
    return run_devices();
  }
  if (arguments.command == "permission") {
    return run_permission(arguments);
  }
  if (arguments.command == "backends") {
    return run_backends();
  }
  if (arguments.command == "doctor") {
    return run_doctor(arguments, version);
  }
  if (arguments.command == "models") {
    return internal::run_models(arguments, version);
  }
  if (arguments.command == "check") {
    return internal::run_check(arguments, version);
  }
  if (arguments.command == "transcribe") {
    return internal::run_transcribe(arguments, version);
  }
  if (arguments.command == "serve") {
    return internal::run_serve(arguments, version);
  }
  error = {ErrorCategory::Arguments, "invalid_arguments", "Unknown command", true,
           "command=" + arguments.command};
  return report_error(error, arguments.json_errors);
}

}  // namespace kotoba::cli
