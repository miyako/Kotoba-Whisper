#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

#include "internal.hpp"
#include "kotoba/audio.hpp"
#include "kotoba/cli.hpp"
#include "kotoba/log.hpp"
#include "kotoba/text.hpp"

namespace kotoba::cli::internal {

int run_transcribe(const Arguments& arguments, const std::string& version) {
  Error error;
  if (arguments.input.empty()) {
    error = {ErrorCategory::Arguments, "invalid_arguments",
             "transcribe requires --input AUDIO_FILE", true, std::string()};
    return report_error(error, arguments.json_errors);
  }
  std::filesystem::path input_path(arguments.input);
  std::error_code status_error;
  if (!std::filesystem::is_regular_file(input_path, status_error)) {
    error = {ErrorCategory::Audio, "audio_decode_failed", "The input file does not exist", true,
             "input=" + arguments.input};
    return report_error(error, arguments.json_errors);
  }
  if (!audio::WavDecoder::supports(input_path)) {
    error = {ErrorCategory::Audio, "unsupported_format",
             "Only WAV input is supported by this build", true,
             "input=" + arguments.input};
    return report_error(error, arguments.json_errors);
  }

  ModelContext context;
  if (!resolve_model(arguments, context, error)) {
    return report_error(error, arguments.json_errors);
  }

  audio::AudioBuffer decoded;
  if (!audio::WavDecoder::decode(input_path, decoded, error)) {
    return report_error(error, arguments.json_errors);
  }

  // Optional --from/--to window on the original clock.
  if (arguments.from_seconds > 0.0 || arguments.to_seconds > 0.0) {
    double sample_rate = static_cast<double>(decoded.sample_rate);
    size_t begin = arguments.from_seconds > 0.0
                       ? static_cast<size_t>(arguments.from_seconds * sample_rate) *
                             decoded.channels
                       : 0;
    size_t end = arguments.to_seconds > 0.0
                     ? static_cast<size_t>(arguments.to_seconds * sample_rate) *
                           decoded.channels
                     : decoded.samples.size();
    begin = std::min(begin, decoded.samples.size());
    end = std::min(end, decoded.samples.size());
    if (end <= begin) {
      error = {ErrorCategory::Arguments, "invalid_arguments",
               "The requested --from/--to window contains no audio", true, std::string()};
      return report_error(error, arguments.json_errors);
    }
    audio::AudioBuffer window;
    window.samples.assign(decoded.samples.begin() + static_cast<long>(begin),
                          decoded.samples.begin() + static_cast<long>(end));
    window.sample_rate = decoded.sample_rate;
    window.channels = decoded.channels;
    window.start_sample = static_cast<uint64_t>(begin / decoded.channels);
    decoded = window;
  }

  audio::AudioBuffer normalized;
  if (decoded.channels == 1 && decoded.sample_rate == 16000) {
    normalized = decoded;
  } else if (!audio::AudioResampler::normalize(decoded, normalized, 16000, error)) {
    return report_error(error, arguments.json_errors);
  }

  std::unique_ptr<inference::Engine> engine;
  if (!open_engine(arguments, context, engine, error)) {
    return report_error(error, arguments.json_errors);
  }

  inference::DecodeOptions options;
  if (!decode_options(arguments, options, error)) {
    return report_error(error, arguments.json_errors);
  }

  // A Whisper window is 30 seconds. Longer audio is decoded window by window on
  // the same session clock, so segment timestamps stay absolute.
  const uint32_t chunk_ms = arguments.chunk_ms > 0 ? arguments.chunk_ms : 30000;
  const size_t chunk_samples =
      std::max<size_t>(1, static_cast<size_t>(chunk_ms) * 16000 / 1000);
  const size_t total = normalized.samples.size();

  inference::Transcript transcript;
  transcript.language = options.language;
  transcript.duration_seconds = static_cast<double>(total) / 16000.0;
  double inference_seconds = 0.0;
  size_t offset = 0;
  while (offset < total) {
    const size_t length = std::min(chunk_samples, total - offset);
    audio::AudioBuffer window;
    window.sample_rate = normalized.sample_rate;
    window.channels = 1;
    window.start_sample = normalized.start_sample + offset;
    window.samples.assign(normalized.samples.begin() + static_cast<long>(offset),
                          normalized.samples.begin() + static_cast<long>(offset + length));
    inference::Transcript part;
    if (!engine->transcribe(window, options, part, error)) {
      return report_error(error, arguments.json_errors);
    }
    inference_seconds += part.inference_seconds;
    for (auto& segment : part.segments) {
      transcript.segments.push_back(std::move(segment));
    }
    transcript.text += part.text;
    offset += length;
  }
  transcript.inference_seconds = inference_seconds;
  size_t counter = 1;
  for (auto& segment : transcript.segments) {
    char identifier[32];
    std::snprintf(identifier, sizeof(identifier), "utt-%06zu", counter++);
    segment.id = identifier;
  }

  Arguments render_arguments = arguments;
  render_arguments.model_id = context.manifest.model_id;
  std::string content =
      render_transcript(transcript, render_arguments, input_path.string(), version);
  if (!write_output(arguments.output_path, content, error)) {
    return report_error(error, arguments.json_errors);
  }
  return kExitOk;
}

}  // namespace kotoba::cli::internal
