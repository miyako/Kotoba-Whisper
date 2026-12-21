#include "kotoba/inference.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <memory>
#include <string>
#include <vector>

#include <ctranslate2/models/model.h>
#include <ctranslate2/models/whisper.h>
#include <ctranslate2/storage_view.h>

#include "kotoba/log.hpp"
#include "kotoba/text.hpp"
#include "kotoba/whisper.hpp"

#if !defined(KOTOBA_CT2_VERSION)
#define KOTOBA_CT2_VERSION "unknown"
#endif

namespace kotoba::inference {
namespace {

using ctranslate2::ComputeType;
using ctranslate2::Device;
using ctranslate2::ReplicaPoolConfig;
using ctranslate2::StorageView;
using ctranslate2::models::Whisper;
using ctranslate2::models::WhisperOptions;

bool parse_compute_type(const std::string& text, ComputeType& type, Error& error) {
  std::string lowered = kotoba::to_lower(text);
  if (lowered == "auto" || lowered == "default") {
    type = ComputeType::DEFAULT;
  } else if (lowered == "int8") {
    type = ComputeType::INT8;
  } else if (lowered == "int8_float32" || lowered == "int8-float32") {
    type = ComputeType::INT8_FLOAT32;
  } else if (lowered == "float32" || lowered == "fp32") {
    type = ComputeType::FLOAT32;
  } else if (lowered == "float16" || lowered == "fp16") {
    type = ComputeType::FLOAT16;
  } else {
    error = {ErrorCategory::Arguments, "invalid_arguments",
             "Unsupported --compute-type value", true, "compute-type=" + text};
    return false;
  }
  return true;
}

std::string compute_type_name(ComputeType type) {
  switch (type) {
    case ComputeType::DEFAULT:
      return "default";
    case ComputeType::AUTO:
      return "auto";
    case ComputeType::FLOAT32:
      return "float32";
    case ComputeType::INT8:
      return "int8";
    case ComputeType::INT8_FLOAT32:
      return "int8_float32";
    case ComputeType::INT16:
      return "int16";
    case ComputeType::FLOAT16:
      return "float16";
    case ComputeType::BFLOAT16:
      return "bfloat16";
    default:
      return "unknown";
  }
}

class WhisperEngine : public Engine {
 public:
  WhisperEngine() = default;
  ~WhisperEngine() override = default;

  bool initialize(const EngineOptions& options, Error& error);

  const EngineInfo& info() const override { return info_; }

  bool transcribe(const audio::AudioBuffer& audio, const DecodeOptions& options,
                  Transcript& transcript, Error& error) override;

  uint64_t model_bytes() const override { return model_bytes_; }

 private:
  bool build_prompt(const DecodeOptions& options, std::vector<size_t>& prompt, Error& error);

  std::unique_ptr<Whisper> model_;
  whisper::Vocabulary vocabulary_;
  EngineInfo info_;
  uint64_t model_bytes_ = 0;
  size_t n_mels_ = 128;
  bool multilingual_ = true;
  size_t beam_size_ = 5;
};

bool WhisperEngine::initialize(const EngineOptions& options, Error& error) {
  ComputeType requested = ComputeType::DEFAULT;
  if (!parse_compute_type(options.requested_compute_type, requested, error)) {
    return false;
  }
  info_.requested_compute_type = kotoba::to_lower(options.requested_compute_type);
  info_.model_id = options.manifest.model_id;
  info_.model_version = options.manifest.model_version.empty() ? options.manifest.model_id
                                                              : options.manifest.model_version;
  info_.architecture = options.manifest.architecture;
  info_.languages = options.manifest.languages;
  info_.engine_version = KOTOBA_CT2_VERSION;

  std::string vocabulary_path =
      (options.model_directory / "vocabulary.json").string();
  if (!vocabulary_.load_file(vocabulary_path, error)) {
    return false;
  }

  try {
    ReplicaPoolConfig config;
    if (options.threads > 0) {
      config.num_threads_per_replica = static_cast<size_t>(options.threads);
    }
    auto loaded = ctranslate2::models::Model::load(options.model_directory.string(), Device::CPU,
                                                  0, requested, false, false);
    if (loaded == nullptr) {
      error = {ErrorCategory::Model, "model_corrupt", "CTranslate2 could not load the model",
               true, options.model_directory.string()};
      return false;
    }
    info_.compute_type = compute_type_name(loaded->effective_compute_type());
    model_ = std::make_unique<Whisper>(loaded, config);
  } catch (const std::exception& exception) {
    error = {ErrorCategory::Model, "model_corrupt", "CTranslate2 could not load the model", true,
             std::string(exception.what())};
    return false;
  }

  n_mels_ = model_->n_mels();
  multilingual_ = model_->is_multilingual();
  info_.mel_bins = static_cast<uint32_t>(n_mels_);
  info_.backend = "cpu";
  info_.device = "default";
  Log::info("model loaded: " + info_.model_id + " compute_type=" + info_.compute_type +
            " n_mels=" + std::to_string(n_mels_) +
            " multilingual=" + (multilingual_ ? "true" : "false"));
  return true;
}

bool WhisperEngine::build_prompt(const DecodeOptions& options, std::vector<size_t>& prompt,
                                 Error& error) {
  auto id_of = [&](const std::string& token, size_t& id) -> bool {
    id = vocabulary_.token_to_id(token);
    if (id == static_cast<size_t>(-1)) {
      error = {ErrorCategory::Model, "model_corrupt",
               "The model vocabulary is missing a required control token", true,
               "token=" + token};
      return false;
    }
    return true;
  };

  size_t sot = 0;
  if (!id_of("<|startoftranscript|>", sot)) {
    return false;
  }
  prompt.push_back(sot);
  if (multilingual_) {
    std::string language = options.language.empty() ? "ja" : options.language;
    size_t language_id = vocabulary_.token_to_id("<|" + language + "|>");
    if (language_id == static_cast<size_t>(-1)) {
      error = {ErrorCategory::Arguments, "unsupported_language",
               "The selected model does not expose that language token", true,
               "language=" + language};
      return false;
    }
    prompt.push_back(language_id);
    size_t task = 0;
    if (!id_of(options.task == "translate" ? "<|translate|>" : "<|transcribe|>", task)) {
      return false;
    }
    prompt.push_back(task);
  }

  if (!options.initial_prompt.empty()) {
    auto ids = vocabulary_.encode(options.initial_prompt);
    size_t sot_prev = vocabulary_.token_to_id("<|startofprev|>");
    if (sot_prev != static_cast<size_t>(-1)) {
      prompt.push_back(sot_prev);
    }
    prompt.insert(prompt.end(), ids.begin(), ids.end());
  }
  return true;
}

bool WhisperEngine::transcribe(const audio::AudioBuffer& audio, const DecodeOptions& options,
                               Transcript& transcript, Error& error) {
  if (model_ == nullptr) {
    error = {ErrorCategory::Inference, "inference_failed", "The engine is not initialized",
             true, std::string()};
    return false;
  }
  if (!audio.valid()) {
    error = {ErrorCategory::Audio, "audio_decode_failed", "Audio buffer is empty", true,
             std::string()};
    return false;
  }

  std::vector<size_t> prompt;
  if (!build_prompt(options, prompt, error)) {
    return false;
  }

  std::vector<float> features;
  if (!whisper::log_mel_spectrogram(audio.samples.data(), audio.samples.size(), n_mels_,
                                    features, error)) {
    return false;
  }

  WhisperOptions decoding;
  decoding.beam_size = std::max<size_t>(1, options.beam_size);
  decoding.patience = options.patience > 0.0f ? options.patience : 1.0f;
  decoding.length_penalty = options.length_penalty;
  decoding.repetition_penalty = options.repetition_penalty;
  decoding.no_repeat_ngram_size = options.no_repeat_ngram;
  decoding.max_length = 448;
  decoding.sampling_topk = 1;
  decoding.return_scores = true;
  decoding.return_no_speech_prob = true;
  decoding.max_initial_timestamp_index = 50;
  decoding.suppress_blank = true;

  const auto started = std::chrono::steady_clock::now();
  std::vector<size_t> token_ids;
  float no_speech_probability = 0.0f;
  float average_logprob = 0.0f;
  try {
    ctranslate2::Shape shape{1, static_cast<ctranslate2::dim_t>(n_mels_),
                             static_cast<ctranslate2::dim_t>(whisper::kNbMaxFrames)};
    StorageView features_view(shape, features);
    auto futures = model_->generate(features_view, std::vector<std::vector<size_t>>{prompt},
                                    decoding);
    if (futures.empty()) {
      error = {ErrorCategory::Inference, "inference_failed", "The engine produced no result",
               true, std::string()};
      return false;
    }
    auto result = futures.front().get();
    if (result.sequences_ids.empty()) {
      error = {ErrorCategory::Inference, "inference_failed", "The engine produced no tokens",
               true, std::string()};
      return false;
    }
    token_ids = result.sequences_ids.front();
    no_speech_probability = result.no_speech_prob;
    if (!result.scores.empty()) {
      average_logprob = result.scores.front();
    }
  } catch (const std::exception& exception) {
    error = {ErrorCategory::Inference, "inference_failed", "Inference failed", true,
             std::string(exception.what())};
    return false;
  }
  const auto finished = std::chrono::steady_clock::now();
  const double inference_seconds =
      std::chrono::duration<double>(finished - started).count();

  transcript = Transcript();
  transcript.language = options.language;
  transcript.duration_seconds =
      static_cast<double>(audio.samples.size()) / static_cast<double>(audio.sample_rate);
  transcript.inference_seconds = inference_seconds;

  if (options.no_speech_threshold_enabled &&
      no_speech_probability > options.no_speech_threshold) {
    Log::debug("segment skipped: no_speech_prob=" + std::to_string(no_speech_probability));
    return true;
  }

  const double clock_offset_ms =
      static_cast<double>(audio.start_sample) * 1000.0 /
      static_cast<double>(audio.sample_rate == 0 ? 16000 : audio.sample_rate);

  double segment_start = -1.0;
  std::vector<size_t> segment_tokens;
  auto flush_segment = [&](double segment_end) {
    if (segment_start < 0.0) {
      segment_start = segment_end;
    }
    std::string text = kotoba::trim(vocabulary_.decode(segment_tokens));
    uint64_t t0 = static_cast<uint64_t>(std::llround(clock_offset_ms + segment_start * 1000.0));
    uint64_t t1 = static_cast<uint64_t>(std::llround(clock_offset_ms + segment_end * 1000.0));
    if (t1 < t0) {
      t1 = t0;
    }
    if (!text.empty()) {
      Segment segment;
      segment.id = std::string();
      segment.t0 = t0;
      segment.t1 = t1;
      segment.text = text;
      segment.avg_logprob = average_logprob;
      segment.no_speech_prob = no_speech_probability;
      transcript.segments.push_back(segment);
      transcript.text += text;
    }
    segment_tokens.clear();
    segment_start = -1.0;
  };

  for (size_t id : token_ids) {
    const std::string& token = vocabulary_.id_to_token(id);
    if (token.empty()) {
      continue;
    }
    if (token == "<|endoftext|>" || token == "<|endofprev|>") {
      break;
    }
    if (whisper::Vocabulary::is_timestamp_token(token)) {
      double seconds = whisper::Vocabulary::timestamp_seconds(token);
      if (seconds < 0.0) {
        continue;
      }
      if (segment_start < 0.0) {
        segment_start = seconds;
      } else {
        flush_segment(seconds);
      }
      continue;
    }
    if (whisper::Vocabulary::is_special_token(token)) {
      continue;
    }
    segment_tokens.push_back(id);
  }
  if (!segment_tokens.empty()) {
    double end = segment_start >= 0.0 ? std::max(segment_start, transcript.duration_seconds)
                                      : transcript.duration_seconds;
    flush_segment(end);
  }
  if (transcript.segments.empty() && !token_ids.empty()) {
    std::string text = kotoba::trim(vocabulary_.decode(token_ids));
    if (!text.empty()) {
      Segment segment;
      segment.t0 = static_cast<uint64_t>(std::llround(clock_offset_ms));
      segment.t1 = static_cast<uint64_t>(
          std::llround(clock_offset_ms + transcript.duration_seconds * 1000.0));
      segment.text = text;
      segment.avg_logprob = average_logprob;
      segment.no_speech_prob = no_speech_probability;
      transcript.segments.push_back(segment);
      transcript.text = text;
    }
  }
  return true;
}

}  // namespace

std::unique_ptr<Engine> create_engine(const EngineOptions& options, Error& error) {
  auto engine = std::make_unique<WhisperEngine>();
  if (!engine->initialize(options, error)) {
    return nullptr;
  }
  return engine;
}

std::string library_version() { return KOTOBA_CT2_VERSION; }

}  // namespace kotoba::inference
