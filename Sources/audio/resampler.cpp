#include "kotoba/audio.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace kotoba::audio {
namespace {

constexpr int kHalfTaps = 16;  // 32-tap windowed-sinc kernel

double sinc(double x) {
  if (std::fabs(x) < 1e-12) {
    return 1.0;
  }
  const double pi = 3.14159265358979323846;
  return std::sin(pi * x) / (pi * x);
}

double kaiser(double ratio, double beta) {
  // ratio in [-1, 1]
  double x = ratio;
  double argument = 1.0 - x * x;
  if (argument <= 0.0) {
    return 0.0;
  }
  double bessel = 1.0;
  double term = 1.0;
  for (int k = 1; k <= 12; ++k) {
    term *= (beta / (2.0 * k)) * (beta / (2.0 * k)) * argument;
    bessel += term;
  }
  double denominator = 1.0;
  term = 1.0;
  for (int k = 1; k <= 12; ++k) {
    term *= (beta / (2.0 * k)) * (beta / (2.0 * k));
    denominator += term;
  }
  return bessel / denominator;
}

double kernel(double u, double cutoff) {
  // u is measured in input samples from the output position.
  if (std::fabs(u) >= kHalfTaps) {
    return 0.0;
  }
  double window = kaiser(u / kHalfTaps, 6.0);
  return 2.0 * cutoff * sinc(2.0 * cutoff * u) * window;
}

void mix_to_mono(const AudioBuffer& input, std::vector<float>& mono) {
  const uint32_t channels = input.channels == 0 ? 1 : input.channels;
  size_t frames = input.samples.size() / channels;
  mono.resize(frames);
  for (size_t i = 0; i < frames; ++i) {
    double sum = 0.0;
    for (uint32_t channel = 0; channel < channels; ++channel) {
      sum += input.samples[i * channels + channel];
    }
    mono[i] = static_cast<float>(sum / channels);
  }
}

}  // namespace

bool AudioResampler::normalize(const AudioBuffer& input, AudioBuffer& output,
                               uint32_t target_sample_rate, Error& error) {
  if (!input.valid()) {
    error = {ErrorCategory::Audio, "audio_decode_failed", "Audio buffer is empty", true,
             std::string()};
    return false;
  }
  std::vector<float> mono;
  mix_to_mono(input, mono);

  double ratio = static_cast<double>(target_sample_rate) / input.sample_rate;
  size_t output_frames =
      static_cast<size_t>(std::llround(static_cast<double>(mono.size()) * ratio));
  output.samples.resize(output_frames);
  output.sample_rate = target_sample_rate;
  output.channels = 1;
  output.start_sample =
      static_cast<uint64_t>(std::llround(static_cast<double>(input.start_sample) * ratio));

  double cutoff = 0.5 * std::min(1.0, ratio) * 0.95;
  const double source_frames = static_cast<double>(mono.size());
  for (size_t i = 0; i < output_frames; ++i) {
    double position = (static_cast<double>(i) + 0.5) / ratio - 0.5;
    long long center = static_cast<long long>(std::floor(position));
    double acc = 0.0;
    for (int tap = -kHalfTaps + 1; tap <= kHalfTaps; ++tap) {
      long long index = center + tap;
      if (index < 0 || index >= static_cast<long long>(mono.size())) {
        continue;
      }
      acc += mono[static_cast<size_t>(index)] *
             kernel(position - static_cast<double>(index), cutoff);
    }
    output.samples[i] = static_cast<float>(std::clamp(acc, -1.0, 1.0));
  }
  (void)source_frames;
  if (output.samples.empty()) {
    error = {ErrorCategory::Audio, "audio_decode_failed", "Resampling produced no samples",
             true, std::string()};
    return false;
  }
  return true;
}

}  // namespace kotoba::audio
