#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "kotoba/audio_buffer.hpp"
#include "kotoba/error.hpp"

namespace kotoba::audio {

struct AudioMetadata {
  uint32_t sample_rate = 0;
  uint32_t channels = 0;
  uint64_t frame_count = 0;
  double duration_seconds = 0.0;
  std::string format;
  std::string encoding;
};

// Native WAV decoding (DESIGN.md section 8.5). WAV is mandatory for v1; other
// containers are not advertised because no decoder is bundled for them.
class WavDecoder {
 public:
  static bool supports(const std::filesystem::path& path);

  // Reads only the header and the format description.
  static bool inspect(const std::filesystem::path& path, AudioMetadata& metadata, Error& error);

  // Decodes to interleaved float32 at the file's own sample rate.
  static bool decode(const std::filesystem::path& path, AudioBuffer& output, Error& error);
};

class AudioResampler {
 public:
  // Mixes to mono and resamples to `target_sample_rate`. Output timestamps stay
  // on the input clock: `output.start_sample` is expressed in output samples of
  // the same wall-clock origin.
  static bool normalize(const AudioBuffer& input, AudioBuffer& output,
                        uint32_t target_sample_rate, Error& error);
};

struct VADOptions {
  float threshold_db = -45.0f;
  float margin_db = 10.0f;
  uint32_t hangover_ms = 600;
  uint32_t pre_roll_ms = 300;
  uint32_t min_utterance_ms = 200;
  uint32_t max_utterance_ms = 20000;
};

struct SpeechRange {
  uint64_t start_sample = 0;
  uint64_t end_sample = 0;
};

// Energy based voice activity detector. The noise floor is tracked so that the
// effective trigger is `max(threshold_db, noise_floor_db + margin_db)`.
class VoiceActivityDetector {
 public:
  bool configure(const VADOptions& options, uint32_t sample_rate, Error& error);

  // Consumes interleaved-free mono float32 samples and returns completed
  // `started`/`ended` transitions relative to the detector's own clock.
  std::vector<SpeechRange> process(const float* samples, size_t count);

  std::vector<SpeechRange> flush();

  void reset();

  bool speaking() const { return speaking_; }
  float noise_floor_db() const { return noise_floor_db_; }

 private:
  VADOptions options_;
  uint32_t sample_rate_ = 16000;
  size_t frame_size_ = 320;
  size_t frame_fill_ = 0;
  std::vector<float> frame_;
  uint64_t frame_base_ = 0;

  bool configured_ = false;
  bool speaking_ = false;
  uint64_t speech_start_ = 0;
  uint64_t last_voice_end_ = 0;
  // Consecutive silent frames, counted across `process` calls so that small
  // buffers still accumulate the configured hangover.
  size_t silence_frames_ = 0;
  float noise_floor_db_ = -70.0f;
  std::vector<SpeechRange> pending_;
};

struct AudioSegment {
  std::string id;
  AudioBuffer audio;
  uint64_t start_sample = 0;
  uint64_t end_sample = 0;
  bool final = false;
};

// Turns a continuous stream into bounded utterances while preserving the
// original session sample clock.
class Segmenter {
 public:
  bool configure(const VADOptions& options, uint32_t sample_rate, Error& error);

  std::vector<AudioSegment> push(const AudioBuffer& input);

  std::vector<AudioSegment> flush();

  void reset();

  // True while the detector considers the stream to carry speech.
  bool speaking() const { return vad_.speaking(); }

  // Position (in samples, session clock) just after the last consumed sample.
  uint64_t clock() const { return clock_; }

 private:
  AudioSegment make_segment(uint64_t start, uint64_t end, bool final);

  VADOptions options_;
  uint32_t sample_rate_ = 16000;
  VoiceActivityDetector vad_;
  std::vector<float> stored_;
  uint64_t stored_start_ = 0;
  uint64_t stored_end_ = 0;
  std::vector<AudioSegment> completed_;
  uint64_t clock_ = 0;
  uint64_t next_id_ = 1;
  // Offset added to detector ranges so they stay on the caller's session clock.
  uint64_t vad_origin_ = 0;
  bool configured_ = false;
};

enum class CaptureState { Started, Denied, Unavailable, Failed };

struct CaptureDevice {
  std::string id;
  std::string name;
  bool is_default = false;
};

// Microphone capture through miniaudio. The callback only copies audio into a
// bounded ring buffer; inference never runs on the capture thread.
class AudioCapture {
 public:
  using Sink = std::function<void(const float* samples, size_t count)>;

  static std::vector<CaptureDevice> devices();

  static bool default_device_id(std::string& id, Error& error);

  bool open(const std::string& device_id, uint32_t sample_rate, uint32_t channels,
            Sink sink, Error& error);

  void close();

  bool running() const { return running_; }

  uint32_t sample_rate() const { return sample_rate_; }

  uint32_t channels() const { return channels_; }

  struct Impl;

 private:
  Impl* impl_ = nullptr;
  bool running_ = false;
  uint32_t sample_rate_ = 16000;
  uint32_t channels_ = 1;
};

}  // namespace kotoba::audio
