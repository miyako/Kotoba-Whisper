#include "kotoba/audio.hpp"

#include <algorithm>
#include <cstdio>

namespace kotoba::audio {
namespace {

std::string make_id(uint64_t index) {
  char buffer[32];
  std::snprintf(buffer, sizeof(buffer), "utt-%06llu",
                static_cast<unsigned long long>(index));
  return buffer;
}

}  // namespace

bool Segmenter::configure(const VADOptions& options, uint32_t sample_rate, Error& error) {
  options_ = options;
  sample_rate_ = sample_rate;
  if (!vad_.configure(options, sample_rate, error)) {
    return false;
  }
  stored_.clear();
  stored_start_ = 0;
  stored_end_ = 0;
  completed_.clear();
  vad_origin_ = 0;
  clock_ = 0;
  next_id_ = 1;
  configured_ = true;
  return true;
}

AudioSegment Segmenter::make_segment(uint64_t start, uint64_t end, bool final) {
  AudioSegment segment;
  segment.id = make_id(next_id_++);
  segment.start_sample = start;
  segment.end_sample = end;
  segment.final = final;
  if (end > start && end <= stored_end_) {
    size_t begin_index = static_cast<size_t>(start - stored_start_);
    size_t end_index = static_cast<size_t>(end - stored_start_);
    if (begin_index < stored_.size() && end_index <= stored_.size()) {
      segment.audio.samples.assign(stored_.begin() + static_cast<long>(begin_index),
                                   stored_.begin() + static_cast<long>(end_index));
      segment.audio.sample_rate = sample_rate_;
      segment.audio.channels = 1;
      segment.audio.start_sample = start;
    }
  }
  return segment;
}

std::vector<AudioSegment> Segmenter::push(const AudioBuffer& input) {
  std::vector<AudioSegment> result;
  if (!configured_ || input.samples.empty()) {
    return result;
  }
  if (stored_.empty()) {
    stored_start_ = input.start_sample;
  } else if (input.start_sample != stored_end_) {
    // The caller is expected to provide a continuous session clock. When it does
    // not, rebase both the retained window and the detector so later ranges stay
    // on the new clock instead of pointing outside the retained audio.
    stored_.clear();
    stored_start_ = input.start_sample;
    vad_.reset();
    vad_origin_ = input.start_sample;
  }
  stored_.insert(stored_.end(), input.samples.begin(), input.samples.end());
  stored_end_ = stored_start_ + stored_.size();
  clock_ = stored_end_;

  auto ranges = vad_.process(input.samples.data(), input.samples.size());
  const uint64_t pre_roll =
      static_cast<uint64_t>(options_.pre_roll_ms) * sample_rate_ / 1000;
  const uint64_t max_length =
      std::max<uint64_t>(1, static_cast<uint64_t>(options_.max_utterance_ms) *
                                sample_rate_ / 1000);
  const uint64_t min_length =
      static_cast<uint64_t>(options_.min_utterance_ms) * sample_rate_ / 1000;

  for (const auto& range : ranges) {
    const uint64_t range_start = vad_origin_ + range.start_sample;
    uint64_t begin = range_start > pre_roll ? range_start - pre_roll : 0;
    begin = std::max(begin, stored_start_);
    uint64_t end = vad_origin_ + range.end_sample;
    end = std::min(end, stored_end_);
    if (end <= begin) {
      continue;
    }
    if (end - begin < min_length) {
      continue;
    }
    while (end - begin > max_length) {
      uint64_t split = begin + max_length;
      AudioSegment segment = make_segment(begin, split, false);
      if (!segment.audio.samples.empty()) {
        completed_.push_back(std::move(segment));
      }
      begin = split;
    }
    if (end - begin >= min_length) {
      AudioSegment segment = make_segment(begin, end, true);
      if (!segment.audio.samples.empty()) {
        completed_.push_back(std::move(segment));
      }
    }
    // Retain only the pre-roll window before the last consumed sample.
    uint64_t keep_from = end > pre_roll ? end - pre_roll : 0;
    if (keep_from > stored_end_) {
      keep_from = stored_end_;
    }
    if (keep_from > stored_start_) {
      size_t drop = static_cast<size_t>(keep_from - stored_start_);
      if (drop <= stored_.size()) {
        stored_.erase(stored_.begin(), stored_.begin() + static_cast<long>(drop));
        stored_start_ = keep_from;
      }
    }
  }

  result.swap(completed_);
  completed_.clear();
  return result;
}

std::vector<AudioSegment> Segmenter::flush() {
  std::vector<AudioSegment> result;
  if (!configured_) {
    return result;
  }
  auto ranges = vad_.flush();
  const uint64_t pre_roll =
      static_cast<uint64_t>(options_.pre_roll_ms) * sample_rate_ / 1000;
  const uint64_t min_length =
      static_cast<uint64_t>(options_.min_utterance_ms) * sample_rate_ / 1000;
  const uint64_t max_length =
      std::max<uint64_t>(1, static_cast<uint64_t>(options_.max_utterance_ms) *
                                sample_rate_ / 1000);
  for (const auto& range : ranges) {
    const uint64_t range_start = vad_origin_ + range.start_sample;
    uint64_t begin = range_start > pre_roll ? range_start - pre_roll : 0;
    begin = std::max(begin, stored_start_);
    uint64_t end = std::min(vad_origin_ + range.end_sample, stored_end_);
    if (end <= begin || end - begin < min_length) {
      continue;
    }
    while (end - begin > max_length) {
      const uint64_t split = begin + max_length;
      AudioSegment segment = make_segment(begin, split, false);
      if (!segment.audio.samples.empty()) {
        completed_.push_back(std::move(segment));
      }
      begin = split;
    }
    if (end - begin >= min_length) {
      AudioSegment segment = make_segment(begin, end, true);
      if (!segment.audio.samples.empty()) {
        completed_.push_back(std::move(segment));
      }
    }
  }
  result.swap(completed_);
  completed_.clear();
  return result;
}

void Segmenter::reset() {
  vad_.reset();
  stored_.clear();
  stored_start_ = 0;
  stored_end_ = 0;
  completed_.clear();
  vad_origin_ = 0;
  clock_ = 0;
  next_id_ = 1;
}

}  // namespace kotoba::audio
