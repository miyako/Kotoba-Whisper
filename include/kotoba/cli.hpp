#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "kotoba/audio.hpp"
#include "kotoba/error.hpp"
#include "kotoba/inference.hpp"

namespace kotoba::cli {

// Documented output formats (DESIGN.md section 6.5).
enum class OutputFormat { Text, Json, Jsonl, Srt, Vtt };

// Documented timestamp modes (DESIGN.md section 6.5).
enum class TimestampMode { None, Segments, Words };

// Audio sources. `File` is an extension used by the one-shot `transcribe`
// command, which accepts `--input` instead of `--source file`.
enum class SourceMode { Mic, Stdin, File };

bool parse_output_format(const std::string& text, OutputFormat& format);
std::string output_format_name(OutputFormat format);

bool parse_timestamp_mode(const std::string& text, TimestampMode& mode);
std::string timestamp_mode_name(TimestampMode mode);

bool parse_source_mode(const std::string& text, SourceMode& mode);

struct Arguments {
  std::string command;              // version | help | devices | permission | backends |
                                    // models | check | transcribe | serve | doctor
  std::vector<std::string> positional;  // extra words, e.g. the `models` subcommand

  // Global options.
  bool help = false;
  bool version = false;
  bool verbose = false;
  bool json_errors = false;
  std::string log_level = "warn";

  // Common inference options.
  std::string model;
  std::string model_id;
  std::string model_type = "whisper";
  std::string language = "ja";
  std::string backend = "cpu";
  std::string device = "default";
  std::string compute_type = "auto";
  int threads = 0;
  size_t beam_size = 5;
  size_t best_of = 5;
  double temperature = 0.0;
  double patience = 1.0;
  double length_penalty = 1.0;
  double repetition_penalty = 1.0;
  size_t no_repeat_ngram = 0;
  std::string initial_prompt;
  std::string hotwords;
  bool condition_on_previous_text = false;
  double compression_ratio_threshold = 2.4;
  double log_prob_threshold = -1.0;
  double no_speech_threshold = 0.6;
  bool suppress_blank = true;
  std::string suppress_tokens;

  // Audio options.
  SourceMode source = SourceMode::Mic;
  bool source_explicit = false;
  std::string input;
  uint32_t sample_rate = 16000;
  uint32_t channels = 1;
  std::string sample_format = "s16le";
  std::string device_id = "default";
  TimestampMode timestamps = TimestampMode::Segments;
  OutputFormat format = OutputFormat::Text;
  std::string output_path;
  bool from_stdin = false;

  // Segmentation options.
  std::string strategy = "vad-utterance";
  std::string vad = "energy";
  audio::VADOptions vad_options;
  uint32_t partial_interval_ms = 0;
  uint32_t max_queue_ms = 5000;
  uint32_t chunk_ms = 0;
  uint32_t stats_interval_ms = 0;

  // Command specific flags.
  bool permission_request = false;
  double from_seconds = 0.0;
  double to_seconds = 0.0;

  std::string executable_name = "kotoba-cli";
  std::string session_id;
  uint32_t startup_timeout_ms = 120000;
};

// Parses argv into the documented option set (DESIGN.md 6.3 - 6.7). Unknown
// options, invalid enums and out-of-range values are rejected with
// `invalid_arguments`, naming the offending option and value.
bool parse(int argc, char** argv, Arguments& arguments, Error& error);

std::string help_text(const std::string& executable_name, const std::string& version);
std::string version_json(const std::string& version);

int run(const Arguments& arguments, const std::string& version);

// Emits one structured error: JSON on stdout when the caller requested machine
// readable output, always a diagnostic line on stderr.
int report_error(const Error& error, bool json_output);

// Machine readable single-object result used by `--format json`.
std::string result_json_error(const Error& error);

}  // namespace kotoba::cli
