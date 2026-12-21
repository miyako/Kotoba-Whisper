#include "kotoba/audio.hpp"

#include <algorithm>
#include <cmath>

namespace kotoba::audio {
namespace {

constexpr double kPi = 3.14159265358979323846;

float frame_level_db(const float* samples, size_t count) {
  if (count == 0) {
    return -100.0f;
  }
  double sum = 0.0;
  for (size_t i = 0; i < count; ++i) {
    sum += static_cast<double>(samples[i]) * samples[i];
  }
  double rms = std::sqrt(sum / static_cast<double>(count));
  if (rms < 1e-7) {
    return -100.0f;
  }
  return static_cast<float>(20.0 * std::log10(rms));
}

}  // namespace

bool VoiceActivityDetector::configure(const VADOptions& options, uint32_t sample_rate,
                                      Error& error) {
  if (sample_rate == 0) {
    error = {ErrorCategory::Configuration, "invalid_argument",
             "Sample rate must be positive", true, std::string()};
    return false;
  }
  if (options.min_utterance_ms > options.max_utterance_ms) {
    error = {ErrorCategory::Configuration, "invalid_argument",
             "min_utterance_ms must not exceed max_utterance_ms", true, std::string()};
    return false;
  }
  options_ = options;
  sample_rate_ = sample_rate;
  frame_size_ = static_cast<size_t>(sample_rate / 50);  // 20 ms frames
  if (frame_size_ == 0) {
    frame_size_ = 1;
  }
  frame_.assign(frame_size_, 0.0f);
  frame_fill_ = 0;
  frame_base_ = 0;
  speaking_ = false;
  speech_start_ = 0;
  last_voice_end_ = 0;
  silence_frames_ = 0;
  noise_floor_db_ = -70.0f;
  pending_.clear();
  configured_ = true;
  return true;
}

std::vector<SpeechRange> VoiceActivityDetector::process(const float* samples, size_t count) {
  std::vector<SpeechRange> ranges;
  if (!configured_ || samples == nullptr) {
    return ranges;
  }
  const size_t hangover_frames =
      std::max<size_t>(1, (static_cast<size_t>(options_.hangover_ms) * sample_rate_) /
                              (1000 * frame_size_));

  for (size_t i = 0; i < count; ++i) {
    frame_[frame_fill_++] = samples[i];
    if (frame_fill_ < frame_size_) {
      continue;
    }
    frame_fill_ = 0;
    uint64_t frame_start = frame_base_;
    frame_base_ += frame_size_;

    float level = frame_level_db(frame_.data(), frame_size_);
    float trigger = std::max(options_.threshold_db, noise_floor_db_ + options_.margin_db);

    if (!speaking_) {
      // Track a slowly decaying noise floor while no speech is active.
      if (level < noise_floor_db_) {
        noise_floor_db_ = level;
      } else {
        noise_floor_db_ = static_cast<float>(0.98 * noise_floor_db_ + 0.02 * level);
      }
      noise_floor_db_ = std::max(noise_floor_db_, -90.0f);
      if (level > trigger) {
        speaking_ = true;
        speech_start_ = frame_start;
        silence_frames_ = 0;
      }
    } else {
      if (level <= trigger - 3.0f) {
        ++silence_frames_;
        if (silence_frames_ >= hangover_frames) {
          speaking_ = false;
          uint64_t end = frame_start + frame_size_;
          last_voice_end_ = end;
          SpeechRange range;
          range.start_sample = speech_start_;
          range.end_sample = end;
          ranges.push_back(range);
          silence_frames_ = 0;
        }
      } else {
        silence_frames_ = 0;
      }
    }
  }
  return ranges;
}

std::vector<SpeechRange> VoiceActivityDetector::flush() {
  std::vector<SpeechRange> ranges;
  if (configured_ && speaking_ && frame_base_ > speech_start_) {
    SpeechRange range;
    range.start_sample = speech_start_;
    range.end_sample = frame_base_;
    ranges.push_back(range);
    speaking_ = false;
  }
  return ranges;
}

void VoiceActivityDetector::reset() {
  frame_fill_ = 0;
  frame_base_ = 0;
  speaking_ = false;
  speech_start_ = 0;
  last_voice_end_ = 0;
  silence_frames_ = 0;
  noise_floor_db_ = -70.0f;
  pending_.clear();
}

}  // namespace kotoba::audio
