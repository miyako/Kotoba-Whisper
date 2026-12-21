#include "kotoba/whisper.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace kotoba::whisper {
namespace {

constexpr double kPi = 3.14159265358979323846;

// --- librosa compatible mel scale (htk = false, norm = "slaney") -------------

double hz_to_mel(double frequency) {
  const double f_sp = 200.0 / 3.0;
  const double min_log_hz = 1000.0;
  const double min_log_mel = min_log_hz / f_sp;  // fmin = 0
  const double logstep = std::log(6.4) / 27.0;
  if (frequency >= min_log_hz) {
    return min_log_mel + std::log(frequency / min_log_hz) / logstep;
  }
  return frequency / f_sp;
}

double mel_to_hz(double mel) {
  const double f_sp = 200.0 / 3.0;
  const double min_log_hz = 1000.0;
  const double min_log_mel = min_log_hz / f_sp;
  const double logstep = std::log(6.4) / 27.0;
  if (mel >= min_log_mel) {
    return min_log_hz * std::exp(logstep * (mel - min_log_mel));
  }
  return f_sp * mel;
}

// librosa.filters.mel(sr, n_fft, n_mels, fmin=0, fmax=sr/2, htk=False,
//                     norm="slaney") laid out as [n_mels][n_fft/2 + 1].
std::vector<std::vector<float>> mel_filterbank(uint32_t n_mels, uint32_t n_fft,
                                               uint32_t sample_rate) {
  const uint32_t bins = n_fft / 2 + 1;
  const double fmax = sample_rate / 2.0;
  std::vector<double> mel_points(n_mels + 2);
  const double mel_min = hz_to_mel(0.0);
  const double mel_max = hz_to_mel(fmax);
  for (uint32_t i = 0; i < n_mels + 2; ++i) {
    double ratio = static_cast<double>(i) / static_cast<double>(n_mels + 1);
    mel_points[i] = mel_to_hz(mel_min + (mel_max - mel_min) * ratio);
  }
  std::vector<double> frequencies(bins);
  for (uint32_t k = 0; k < bins; ++k) {
    frequencies[k] = static_cast<double>(k) * static_cast<double>(sample_rate) /
                     static_cast<double>(n_fft);
  }

  std::vector<std::vector<float>> filters(n_mels, std::vector<float>(bins, 0.0f));
  for (uint32_t m = 0; m < n_mels; ++m) {
    double lower_slope = mel_points[m + 1] - mel_points[m];
    double upper_slope = mel_points[m + 2] - mel_points[m + 1];
    for (uint32_t k = 0; k < bins; ++k) {
      double lower = lower_slope > 0.0 ? (frequencies[k] - mel_points[m]) / lower_slope : 0.0;
      double upper =
          upper_slope > 0.0 ? (mel_points[m + 2] - frequencies[k]) / upper_slope : 0.0;
      double weight = std::max(0.0, std::min(lower, upper));
      if (weight < 0.0) {
        weight = 0.0;
      }
      filters[m][k] = static_cast<float>(weight);
    }
  }
  // Slaney normalization: scale each filter by 2 / (upper - lower) bandwidth.
  for (uint32_t m = 0; m < n_mels; ++m) {
    double bandwidth = mel_points[m + 2] - mel_points[m];
    if (bandwidth <= 0.0) {
      continue;
    }
    float scale = static_cast<float>(2.0 / bandwidth);
    for (uint32_t k = 0; k < bins; ++k) {
      filters[m][k] *= scale;
    }
  }
  return filters;
}

}  // namespace

bool log_mel_spectrogram(const float* samples, size_t count, uint32_t n_mels,
                         std::vector<float>& features, Error& error) {
  if (samples == nullptr && count > 0) {
    error = {ErrorCategory::Inference, "inference_failed", "Audio buffer is null", true,
             std::string()};
    return false;
  }
  if (n_mels != 80 && n_mels != 128) {
    error = {ErrorCategory::Inference, "incompatible_model",
             "Whisper models require 80 or 128 mel bins", true,
             "melBins=" + std::to_string(n_mels)};
    return false;
  }

  // Whisper consumes a 30 second window. Audio longer than that is truncated by
  // the caller; a shorter utterance only produces as many frames as it needs,
  // and the remaining feature columns stay zero (the reference behaviour).
  const size_t usable = std::min(count, static_cast<size_t>(kChunkSamples));
  const size_t content_frames =
      std::max<size_t>(1, std::min<size_t>(kNbMaxFrames, (usable + kHopLength - 1) / kHopLength));
  const size_t window = content_frames * kHopLength;
  std::vector<float> audio(window, 0.0f);
  std::copy(samples, samples + usable, audio.begin());

  const size_t padding = kNFft / 2;  // 200, torch.stft center padding (reflect)
  std::vector<float> padded(window + 2 * padding, 0.0f);
  for (size_t i = 0; i < window; ++i) {
    padded[padding + i] = audio[i];
  }
  for (size_t i = 0; i < padding; ++i) {
    padded[padding - 1 - i] = audio[std::min(i + 1, window - 1)];
    padded[padding + window + i] = audio[window - 1 - std::min(i + 1, window - 1)];
  }

  // Periodic Hann window (torch.hann_window(n_fft, periodic=True)).
  std::vector<float> window_coefficients(kNFft);
  for (uint32_t n = 0; n < kNFft; ++n) {
    window_coefficients[n] =
        static_cast<float>(0.5 - 0.5 * std::cos(2.0 * kPi * static_cast<double>(n) / kNFft));
  }

  const uint32_t bins = kNFft / 2 + 1;
  std::vector<float> cosine(static_cast<size_t>(bins) * kNFft);
  std::vector<float> sine(static_cast<size_t>(bins) * kNFft);
  for (uint32_t k = 0; k < bins; ++k) {
    for (uint32_t n = 0; n < kNFft; ++n) {
      double angle = 2.0 * kPi * static_cast<double>(k) * static_cast<double>(n) /
                     static_cast<double>(kNFft);
      cosine[static_cast<size_t>(k) * kNFft + n] = static_cast<float>(std::cos(angle));
      sine[static_cast<size_t>(k) * kNFft + n] = static_cast<float>(std::sin(angle));
    }
  }

  const auto filters = mel_filterbank(n_mels, kNFft, kSampleRate);
  features.assign(static_cast<size_t>(n_mels) * kNbMaxFrames, 0.0f);

  std::vector<float> power(bins);
  std::vector<float> mel_values(n_mels);
  float maximum = -1e30f;
  for (size_t frame = 0; frame < content_frames; ++frame) {
    const float* windowed = padded.data() + frame * kHopLength;
    for (uint32_t k = 0; k < bins; ++k) {
      double real = 0.0;
      double imaginary = 0.0;
      const float* cos_row = cosine.data() + static_cast<size_t>(k) * kNFft;
      const float* sin_row = sine.data() + static_cast<size_t>(k) * kNFft;
      for (uint32_t n = 0; n < kNFft; ++n) {
        double value = static_cast<double>(windowed[n]) * window_coefficients[n];
        real += value * cos_row[n];
        imaginary -= value * sin_row[n];
      }
      power[k] = static_cast<float>(real * real + imaginary * imaginary);
    }
    for (uint32_t m = 0; m < n_mels; ++m) {
      double accumulator = 0.0;
      const float* row = filters[m].data();
      for (uint32_t k = 0; k < bins; ++k) {
        accumulator += static_cast<double>(row[k]) * power[k];
      }
      float value = static_cast<float>(std::log10(std::max(accumulator, 1e-10)));
      mel_values[m] = value;
      maximum = std::max(maximum, value);
    }
    for (uint32_t m = 0; m < n_mels; ++m) {
      features[static_cast<size_t>(m) * kNbMaxFrames + frame] = mel_values[m];
    }
  }
  // Features are mel-major, so the clamp and normalisation walk each row.
  const float floor_value = maximum - 8.0f;
  for (uint32_t m = 0; m < n_mels; ++m) {
    float* row = features.data() + static_cast<size_t>(m) * kNbMaxFrames;
    for (size_t frame = 0; frame < content_frames; ++frame) {
      row[frame] = (std::max(row[frame], floor_value) + 4.0f) / 4.0f;
    }
  }
  return true;
}

}  // namespace kotoba::whisper
