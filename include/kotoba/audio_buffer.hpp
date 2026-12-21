#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace kotoba::audio {

// Internal inference audio is always 16 kHz mono float32 in [-1, 1].
struct AudioBuffer {
  std::vector<float> samples;

  uint32_t sample_rate = 16000;
  uint32_t channels = 1;

  // Index of the first sample relative to the session/file clock.
  uint64_t start_sample = 0;

  double duration_seconds() const {
    return sample_rate == 0 ? 0.0 : static_cast<double>(samples.size()) / sample_rate;
  }

  bool valid() const { return sample_rate > 0 && channels > 0 && !samples.empty(); }
};

}  // namespace kotoba::audio
