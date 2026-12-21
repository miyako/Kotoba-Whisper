#include "kotoba/cli.hpp"

#include <cmath>
#include <cstdlib>
#include <sstream>
#include <string>

#include "kotoba/log.hpp"
#include "kotoba/text.hpp"

namespace kotoba::cli {
namespace {

bool fail(Error& error, const std::string& option, const std::string& value,
          const std::string& message) {
  error = {ErrorCategory::Arguments, "invalid_arguments", message, true,
           option + "=" + (value.empty() ? "<empty>" : value)};
  return false;
}

bool as_bool(const std::string& value, bool& result) {
  std::string lowered = to_lower(value);
  if (lowered == "true" || lowered == "1" || lowered == "yes" || lowered == "on") {
    result = true;
    return true;
  }
  if (lowered == "false" || lowered == "0" || lowered == "no" || lowered == "off") {
    result = false;
    return true;
  }
  return false;
}

bool as_long(const std::string& value, long long& result) {
  return parse_integer(value, result);
}

bool as_double(const std::string& value, double& result) {
  return parse_double(value, result);
}

bool check_range(Error& error, const std::string& option, const std::string& value,
                 double actual, double minimum, double maximum) {
  if (actual < minimum || actual > maximum) {
    std::ostringstream message;
    message << "must be between " << minimum << " and " << maximum;
    return fail(error, option, value, option + " " + message.str());
  }
  return true;
}

}  // namespace

bool parse_output_format(const std::string& text, OutputFormat& format) {
  std::string lowered = to_lower(text);
  if (lowered == "text" || lowered == "txt") {
    format = OutputFormat::Text;
  } else if (lowered == "json") {
    format = OutputFormat::Json;
  } else if (lowered == "jsonl") {
    format = OutputFormat::Jsonl;
  } else if (lowered == "srt") {
    format = OutputFormat::Srt;
  } else if (lowered == "vtt") {
    format = OutputFormat::Vtt;
  } else {
    return false;
  }
  return true;
}

std::string output_format_name(OutputFormat format) {
  switch (format) {
    case OutputFormat::Text:
      return "text";
    case OutputFormat::Json:
      return "json";
    case OutputFormat::Jsonl:
      return "jsonl";
    case OutputFormat::Srt:
      return "srt";
    case OutputFormat::Vtt:
      return "vtt";
  }
  return "text";
}

bool parse_timestamp_mode(const std::string& text, TimestampMode& mode) {
  std::string lowered = to_lower(text);
  if (lowered == "none") {
    mode = TimestampMode::None;
  } else if (lowered == "segments") {
    mode = TimestampMode::Segments;
  } else if (lowered == "words") {
    mode = TimestampMode::Words;
  } else {
    return false;
  }
  return true;
}

std::string timestamp_mode_name(TimestampMode mode) {
  switch (mode) {
    case TimestampMode::None:
      return "none";
    case TimestampMode::Segments:
      return "segments";
    case TimestampMode::Words:
      return "words";
  }
  return "segments";
}

bool parse_source_mode(const std::string& text, SourceMode& mode) {
  std::string lowered = to_lower(text);
  if (lowered == "mic" || lowered == "microphone") {
    mode = SourceMode::Mic;
  } else if (lowered == "stdin" || lowered == "pipe") {
    mode = SourceMode::Stdin;
  } else {
    return false;
  }
  return true;
}

}  // namespace kotoba::cli

namespace kotoba::cli {
namespace {

struct OptionSpec {
  const char* name;
  bool requires_value;
};

const OptionSpec kOptions[] = {
    {"--help", false},
    {"--version", false},
    {"--verbose", false},
    {"--json-errors", false},
    {"--log-level", true},
    {"--model", true},
    {"--model-id", true},
    {"--model-type", true},
    {"--language", true},
    {"--backend", true},
    {"--device", true},
    {"--compute-type", true},
    {"--threads", true},
    {"--beam-size", true},
    {"--best-of", true},
    {"--temperature", true},
    {"--patience", true},
    {"--length-penalty", true},
    {"--repetition-penalty", true},
    {"--no-repeat-ngram-size", true},
    {"--initial-prompt", true},
    {"--hotwords", true},
    {"--condition-on-previous-text", false},
    {"--compression-ratio-threshold", true},
    {"--log-prob-threshold", true},
    {"--no-speech-threshold", true},
    {"--suppress-blank", false},
    {"--suppress-tokens", true},
    {"--source", true},
    {"--input", true},
    {"--sample-rate", true},
    {"--channels", true},
    {"--sample-format", true},
    {"--device-id", true},
    {"--timestamps", true},
    {"--format", true},
    {"--output", true},
    {"--strategy", true},
    {"--vad", true},
    {"--vad-threshold-db", true},
    {"--vad-margin-db", true},
    {"--vad-hangover-ms", true},
    {"--pre-roll-ms", true},
    {"--min-utterance-ms", true},
    {"--max-utterance-ms", true},
    {"--partial-interval-ms", true},
    {"--max-queue-ms", true},
    {"--chunk-ms", true},
    {"--stats-interval-ms", true},
    {"--request", false},
    {"--from", true},
    {"--to", true},
    {"--session", true},
    {"--startup-timeout-ms", true},
};

const OptionSpec* find_option(const std::string& name) {
  for (const auto& spec : kOptions) {
    if (name == spec.name) {
      return &spec;
    }
  }
  return nullptr;
}

bool apply_option(Arguments& arguments, const std::string& name, const std::string& value,
                  bool has_value, Error& error) {
  if (name == "--help") {
    arguments.help = true;
  } else if (name == "--version") {
    arguments.version = true;
  } else if (name == "--verbose") {
    arguments.verbose = true;
  } else if (name == "--json-errors") {
    arguments.json_errors = true;
  } else if (name == "--request") {
    arguments.permission_request = true;
  } else if (name == "--condition-on-previous-text") {
    arguments.condition_on_previous_text = true;
  } else if (name == "--suppress-blank") {
    arguments.suppress_blank = true;
  } else if (name == "--log-level") {
    std::string lowered = to_lower(value);
    if (lowered != "trace" && lowered != "debug" && lowered != "info" && lowered != "warn" &&
        lowered != "error" && lowered != "off") {
      return fail(error, name, value,
                  "--log-level must be one of trace, debug, info, warn, error, off");
    }
    arguments.log_level = lowered;
  } else if (name == "--model") {
    arguments.model = value;
  } else if (name == "--model-id") {
    arguments.model_id = value;
  } else if (name == "--model-type") {
    if (to_lower(value) != "whisper") {
      return fail(error, name, value, "Only the whisper model type is supported");
    }
    arguments.model_type = to_lower(value);
  } else if (name == "--language") {
    arguments.language = to_lower(value);
  } else if (name == "--backend") {
    if (to_lower(value) != "cpu") {
      return fail(error, name, value, "Only the cpu backend is supported by this build");
    }
    arguments.backend = "cpu";
  } else if (name == "--device") {
    arguments.device = value;
  } else if (name == "--compute-type") {
    std::string lowered = to_lower(value);
    if (lowered != "auto" && lowered != "default" && lowered != "int8" &&
        lowered != "int8_float32" && lowered != "float32" && lowered != "fp32" &&
        lowered != "float16" && lowered != "fp16") {
      return fail(error, name, value,
                  "--compute-type must be auto, int8, int8_float32, float32 or float16");
    }
    arguments.compute_type = lowered;
  } else if (name == "--threads") {
    long long parsed = 0;
    if (!as_long(value, parsed)) {
      return fail(error, name, value, "--threads must be an integer");
    }
    if (!check_range(error, name, value, static_cast<double>(parsed), 0, 256)) {
      return false;
    }
    arguments.threads = static_cast<int>(parsed);
  } else if (name == "--beam-size") {
    long long parsed = 0;
    if (!as_long(value, parsed)) {
      return fail(error, name, value, "--beam-size must be an integer");
    }
    if (!check_range(error, name, value, static_cast<double>(parsed), 1, 20)) {
      return false;
    }
    arguments.beam_size = static_cast<size_t>(parsed);
  } else if (name == "--best-of") {
    long long parsed = 0;
    if (!as_long(value, parsed)) {
      return fail(error, name, value, "--best-of must be an integer");
    }
    if (!check_range(error, name, value, static_cast<double>(parsed), 1, 20)) {
      return false;
    }
    arguments.best_of = static_cast<size_t>(parsed);
  } else if (name == "--temperature") {
    double parsed = 0.0;
    if (!as_double(value, parsed)) {
      return fail(error, name, value, "--temperature must be a number");
    }
    if (!check_range(error, name, value, parsed, 0.0, 1.0)) {
      return false;
    }
    arguments.temperature = parsed;
  } else if (name == "--patience") {
    if (!as_double(value, arguments.patience)) {
      return fail(error, name, value, "--patience must be a number");
    }
  } else if (name == "--length-penalty") {
    if (!as_double(value, arguments.length_penalty)) {
      return fail(error, name, value, "--length-penalty must be a number");
    }
  } else if (name == "--repetition-penalty") {
    if (!as_double(value, arguments.repetition_penalty)) {
      return fail(error, name, value, "--repetition-penalty must be a number");
    }
  } else if (name == "--no-repeat-ngram-size") {
    long long parsed = 0;
    if (!as_long(value, parsed)) {
      return fail(error, name, value, "--no-repeat-ngram-size must be an integer");
    }
    if (!check_range(error, name, value, static_cast<double>(parsed), 0, 32)) {
      return false;
    }
    arguments.no_repeat_ngram = static_cast<size_t>(parsed);
  } else if (name == "--initial-prompt") {
    arguments.initial_prompt = value;
  } else if (name == "--hotwords") {
    arguments.hotwords = value;
  } else if (name == "--compression-ratio-threshold") {
    if (!as_double(value, arguments.compression_ratio_threshold)) {
      return fail(error, name, value, "--compression-ratio-threshold must be a number");
    }
  } else if (name == "--log-prob-threshold") {
    if (!as_double(value, arguments.log_prob_threshold)) {
      return fail(error, name, value, "--log-prob-threshold must be a number");
    }
  } else if (name == "--no-speech-threshold") {
    if (!as_double(value, arguments.no_speech_threshold)) {
      return fail(error, name, value, "--no-speech-threshold must be a number");
    }
    if (!check_range(error, name, value, arguments.no_speech_threshold, 0.0, 1.0)) {
      return false;
    }
  } else if (name == "--suppress-tokens") {
    arguments.suppress_tokens = value;
  } else if (name == "--source") {
    if (!parse_source_mode(value, arguments.source)) {
      return fail(error, name, value, "--source must be mic or stdin");
    }
    arguments.source_explicit = true;
  } else if (name == "--input") {
    arguments.input = value;
    arguments.source = SourceMode::File;
    arguments.source_explicit = true;
  } else if (name == "--sample-rate") {
    long long parsed = 0;
    if (!as_long(value, parsed) || parsed <= 0) {
      return fail(error, name, value, "--sample-rate must be a positive integer");
    }
    arguments.sample_rate = static_cast<uint32_t>(parsed);
  } else if (name == "--channels") {
    long long parsed = 0;
    if (!as_long(value, parsed) || parsed <= 0) {
      return fail(error, name, value, "--channels must be a positive integer");
    }
    arguments.channels = static_cast<uint32_t>(parsed);
  } else if (name == "--sample-format") {
    std::string lowered = to_lower(value);
    if (lowered != "s16le" && lowered != "f32le") {
      return fail(error, name, value, "--sample-format must be s16le or f32le");
    }
    arguments.sample_format = lowered;
  } else if (name == "--device-id") {
    arguments.device_id = value;
  } else if (name == "--timestamps") {
    if (!parse_timestamp_mode(value, arguments.timestamps)) {
      return fail(error, name, value, "--timestamps must be none, segments or words");
    }
  } else if (name == "--format") {
    if (!parse_output_format(value, arguments.format)) {
      return fail(error, name, value, "--format must be text, json, jsonl, srt or vtt");
    }
  } else if (name == "--output") {
    arguments.output_path = value;
  } else if (name == "--strategy") {
    std::string lowered = to_lower(value);
    if (lowered != "vad-utterance" && lowered != "offline-chunked") {
      return fail(error, name, value, "--strategy must be vad-utterance or offline-chunked");
    }
    arguments.strategy = lowered;
  } else if (name == "--vad") {
    std::string lowered = to_lower(value);
    if (lowered != "energy") {
      return fail(error, name, value, "--vad must be energy in this build");
    }
    arguments.vad = lowered;
  } else if (name == "--vad-threshold-db") {
    double parsed = 0.0;
    if (!as_double(value, parsed)) {
      return fail(error, name, value, "--vad-threshold-db must be a number");
    }
    if (!check_range(error, name, value, parsed, -90.0, 0.0)) {
      return false;
    }
    arguments.vad_options.threshold_db = static_cast<float>(parsed);
  } else if (name == "--vad-margin-db") {
    double parsed = 0.0;
    if (!as_double(value, parsed)) {
      return fail(error, name, value, "--vad-margin-db must be a number");
    }
    if (!check_range(error, name, value, parsed, 0.0, 40.0)) {
      return false;
    }
    arguments.vad_options.margin_db = static_cast<float>(parsed);
  } else if (name == "--vad-hangover-ms") {
    long long parsed = 0;
    if (!as_long(value, parsed)) {
      return fail(error, name, value, "--vad-hangover-ms must be an integer");
    }
    if (!check_range(error, name, value, static_cast<double>(parsed), 0, 10000)) {
      return false;
    }
    arguments.vad_options.hangover_ms = static_cast<uint32_t>(parsed);
  } else if (name == "--pre-roll-ms") {
    long long parsed = 0;
    if (!as_long(value, parsed)) {
      return fail(error, name, value, "--pre-roll-ms must be an integer");
    }
    if (!check_range(error, name, value, static_cast<double>(parsed), 0, 5000)) {
      return false;
    }
    arguments.vad_options.pre_roll_ms = static_cast<uint32_t>(parsed);
  } else if (name == "--min-utterance-ms") {
    long long parsed = 0;
    if (!as_long(value, parsed)) {
      return fail(error, name, value, "--min-utterance-ms must be an integer");
    }
    if (!check_range(error, name, value, static_cast<double>(parsed), 100, 10000)) {
      return false;
    }
    arguments.vad_options.min_utterance_ms = static_cast<uint32_t>(parsed);
  } else if (name == "--max-utterance-ms") {
    long long parsed = 0;
    if (!as_long(value, parsed)) {
      return fail(error, name, value, "--max-utterance-ms must be an integer");
    }
    if (!check_range(error, name, value, static_cast<double>(parsed), 1000, 120000)) {
      return false;
    }
    arguments.vad_options.max_utterance_ms = static_cast<uint32_t>(parsed);
  } else if (name == "--partial-interval-ms") {
    long long parsed = 0;
    if (!as_long(value, parsed)) {
      return fail(error, name, value, "--partial-interval-ms must be an integer");
    }
    if (!check_range(error, name, value, static_cast<double>(parsed), 0, 10000)) {
      return false;
    }
    arguments.partial_interval_ms = static_cast<uint32_t>(parsed);
  } else if (name == "--max-queue-ms") {
    long long parsed = 0;
    if (!as_long(value, parsed)) {
      return fail(error, name, value, "--max-queue-ms must be an integer");
    }
    if (!check_range(error, name, value, static_cast<double>(parsed), 1000, 60000)) {
      return false;
    }
    arguments.max_queue_ms = static_cast<uint32_t>(parsed);
  } else if (name == "--chunk-ms") {
    long long parsed = 0;
    if (!as_long(value, parsed)) {
      return fail(error, name, value, "--chunk-ms must be an integer");
    }
    if (!check_range(error, name, value, static_cast<double>(parsed), 0, 30000)) {
      return false;
    }
    arguments.chunk_ms = static_cast<uint32_t>(parsed);
  } else if (name == "--stats-interval-ms") {
    long long parsed = 0;
    if (!as_long(value, parsed)) {
      return fail(error, name, value, "--stats-interval-ms must be an integer");
    }
    if (!check_range(error, name, value, static_cast<double>(parsed), 0, 600000)) {
      return false;
    }
    arguments.stats_interval_ms = static_cast<uint32_t>(parsed);
  } else if (name == "--from") {
    if (!as_double(value, arguments.from_seconds)) {
      return fail(error, name, value, "--from must be a number of seconds");
    }
  } else if (name == "--to") {
    if (!as_double(value, arguments.to_seconds)) {
      return fail(error, name, value, "--to must be a number of seconds");
    }
  } else if (name == "--session") {
    arguments.session_id = value;
  } else if (name == "--startup-timeout-ms") {
    long long parsed = 0;
    if (!as_long(value, parsed) || parsed < 0) {
      return fail(error, name, value, "--startup-timeout-ms must be a non-negative integer");
    }
    arguments.startup_timeout_ms = static_cast<uint32_t>(parsed);
  } else {
    (void)has_value;
    return fail(error, name, "", "Unknown option");
  }
  return true;
}

}  // namespace

bool parse(int argc, char** argv, Arguments& arguments, Error& error) {
  bool command_seen = false;
  for (int index = 1; index < argc; ++index) {
    std::string argument = argv[index] == nullptr ? std::string() : argv[index];
    if (argument.empty()) {
      continue;
    }
    if (argument == "-h") {
      arguments.help = true;
      continue;
    }
    if (argument.size() > 2 && argument[0] == '-' && argument[1] == '-') {
      std::string name = argument;
      std::string value;
      bool has_value = false;
      size_t equals = argument.find('=');
      if (equals != std::string::npos) {
        name = argument.substr(0, equals);
        value = argument.substr(equals + 1);
        has_value = true;
      }
      const OptionSpec* spec = find_option(name);
      if (spec == nullptr) {
        return fail(error, name, value, "Unknown option");
      }
      if (spec->requires_value && !has_value) {
        if (index + 1 >= argc) {
          return fail(error, name, "", "Option requires a value");
        }
        value = argv[index + 1] == nullptr ? std::string() : argv[index + 1];
        ++index;
        has_value = true;
      }
      if (!apply_option(arguments, name, value, has_value, error)) {
        return false;
      }
      continue;
    }
    if (!command_seen) {
      arguments.command = to_lower(argument);
      command_seen = true;
    } else {
      arguments.positional.push_back(argument);
    }
  }

  if (arguments.help || arguments.version) {
    return true;
  }
  if (arguments.command.empty()) {
    error = {ErrorCategory::Arguments, "invalid_arguments",
             "No command was provided; run with --help for usage", true, std::string()};
    return false;
  }
  static const char* kCommands[] = {"devices",  "permission", "backends", "models",
                                    "check",    "transcribe", "serve",    "doctor",
                                    "version",  "help"};
  bool known = false;
  for (const char* command : kCommands) {
    if (arguments.command == command) {
      known = true;
      break;
    }
  }
  if (!known) {
    return fail(error, "command", arguments.command, "Unknown command");
  }
  if (arguments.vad_options.max_utterance_ms < arguments.vad_options.min_utterance_ms) {
    error = {ErrorCategory::Arguments, "invalid_arguments",
             "--max-utterance-ms must be greater than or equal to --min-utterance-ms", true,
             std::string()};
    return false;
  }
  return true;
}

std::string version_json(const std::string& version) {
  // Key order is part of the contract: the frames are compared byte for byte.
  return "{\"protocol\":1,\"version\":\"" + version + "\",\"engine\":\"ctranslate2\"}";
}

std::string help_text(const std::string& executable_name, const std::string& version) {
  std::ostringstream out;
  out << executable_name << " " << version << "\n"
      << "Japanese speech recognition (Kotoba-Whisper) over a local, offline CLI.\n\n"
      << "Usage:\n"
      << "  " << executable_name << " <command> [options]\n\n"
      << "Commands:\n"
      << "  --version                      Print the version as JSON\n"
      << "  --help                         Print this help\n"
      << "  devices                        List microphone devices\n"
      << "  permission [--request]         Report or request microphone permission\n"
      << "  backends                       List inference backends and hardware\n"
      << "  models list|info|validate      Inspect installed models\n"
      << "  check --model PATH             Verify a model can be loaded\n"
      << "  transcribe --model PATH --input FILE\n"
      << "                                 Transcribe one audio file\n"
      << "  serve --model PATH             Transcribe a microphone or PCM stream\n"
      << "  doctor                         Report environment diagnostics\n\n"
      << "Global options:\n"
      << "  --log-level trace|debug|info|warn|error|off   (default warn)\n"
      << "  --verbose                      Alias for --log-level debug\n"
      << "  --json-errors                  Emit structured errors\n\n"
      << "Inference options:\n"
      << "  --model PATH                   Model directory (required)\n"
      << "  --language CODE                Language code (default ja)\n"
      << "  --compute-type auto|int8|int8_float32|float32|float16\n"
      << "  --threads N                    Worker threads, 0-256\n"
      << "  --beam-size N                  Beam width, 1-20 (default 5)\n"
      << "  --initial-prompt TEXT          Prompt appended to the decoder prefix\n"
      << "  --no-speech-threshold F        Drop utterances above this no-speech score\n\n"
      << "Audio options:\n"
      << "  --source mic|stdin             Audio source for serve (default mic)\n"
      << "  --input FILE                   Audio file for transcribe (WAV only)\n"
      << "  --sample-rate N                PCM sample rate for stdin (default 16000)\n"
      << "  --channels N                   PCM channel count for stdin (default 1)\n"
      << "  --sample-format s16le|f32le    PCM sample format for stdin\n"
      << "  --timestamps none|segments     Timestamp detail (default segments)\n"
      << "  --format text|json|jsonl|srt|vtt\n"
      << "  --output PATH                  Write results to a file\n\n"
      << "Segmentation options:\n"
      << "  --strategy vad-utterance|offline-chunked\n"
      << "  --vad-threshold-db F           (default -45)\n"
      << "  --vad-margin-db F              (default 10)\n"
      << "  --vad-hangover-ms N            (default 600)\n"
      << "  --pre-roll-ms N                (default 300)\n"
      << "  --min-utterance-ms N           (default 200)\n"
      << "  --max-utterance-ms N           (default 20000)\n\n"
      << "Protocol:\n"
      << "  serve emits NDJSON events (ready, status, speech, partial, final, stats,\n"
      << "  warning, error, stopped) on stdout; diagnostics always go to stderr.\n";
  return out.str();
}

}  // namespace kotoba::cli
