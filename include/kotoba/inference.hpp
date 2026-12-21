#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "kotoba/audio_buffer.hpp"
#include "kotoba/error.hpp"
#include "kotoba/model.hpp"

namespace kotoba::inference {

struct EngineInfo {
  std::string engine = "ctranslate2";
  std::string engine_version;
  std::string model_id;
  std::string model_type = "whisper";
  std::string model_version;
  std::string backend = "cpu";
  std::string device = "default";
  std::string requested_compute_type = "auto";
  std::string compute_type;
  std::string architecture;
  uint32_t sample_rate = 16000;
  uint32_t channels = 1;
  uint32_t mel_bins = 80;
  std::vector<std::string> languages;
};

struct DecodeOptions {
  std::string language = "ja";
  std::string task = "transcribe";
  bool segment_timestamps = true;
  bool word_timestamps = false;
  bool no_speech_threshold_enabled = false;
  float no_speech_threshold = 0.6f;
  float log_prob_threshold = -1.0f;
  size_t beam_size = 5;
  size_t best_of = 5;
  float patience = 1.0f;
  float length_penalty = 1.0f;
  float repetition_penalty = 1.0f;
  size_t no_repeat_ngram = 0;
  std::string initial_prompt;
  std::vector<std::string> hotwords;
  uint32_t max_segment_ms = 30000;
  uint32_t min_segment_ms = 200;
};

struct Segment {
  std::string id;
  uint64_t t0 = 0;
  uint64_t t1 = 0;
  std::string text;
  float avg_logprob = 0.0f;
  float no_speech_prob = 0.0f;
  float compression_ratio = 0.0f;
};

struct Transcript {
  std::string text;
  std::vector<Segment> segments;
  std::string language;
  double duration_seconds = 0.0;
  double inference_seconds = 0.0;
};

struct AudioInfo {
  uint32_t sample_rate = 0;
  uint32_t channels = 0;
  double duration_seconds = 0.0;
};

class Engine {
 public:
  virtual ~Engine() = default;

  virtual const EngineInfo& info() const = 0;

  // Transcribes one utterance (already 16 kHz mono float32) and returns
  // segments on the utterance clock.
  virtual bool transcribe(const audio::AudioBuffer& audio, const DecodeOptions& options,
                          Transcript& transcript, Error& error) = 0;

  // Reports the memory footprint reserved by the model, in bytes.
  virtual uint64_t model_bytes() const = 0;
};

struct EngineOptions {
  std::filesystem::path model_directory;
  model::ModelManifest manifest;
  std::string requested_compute_type = "auto";
  int threads = 0;
};

std::unique_ptr<Engine> create_engine(const EngineOptions& options, Error& error);

// CTranslate2 version reported by the linked library.
std::string library_version();

}  // namespace kotoba::inference
