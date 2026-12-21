#include "kotoba/audio.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "kotoba/log.hpp"

namespace kotoba::audio {
namespace {

constexpr uint16_t kFormatPcm = 1;
constexpr uint16_t kFormatFloat = 3;
constexpr uint16_t kFormatExtensible = 0xFFFE;

uint32_t read_u32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

uint16_t read_u16(const uint8_t* p) {
  return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

struct WavFormat {
  uint16_t tag = 0;
  uint16_t channels = 0;
  uint32_t sample_rate = 0;
  uint16_t block_align = 0;
  uint16_t bits_per_sample = 0;
  uint32_t data_offset = 0;
  uint32_t data_size = 0;
};

std::string tag_name(uint16_t tag) {
  switch (tag) {
    case kFormatPcm:
      return "PCM";
    case kFormatFloat:
      return "IEEE-float";
    case kFormatExtensible:
      return "extensible";
    default:
      return "0x" + std::to_string(tag);
  }
}

bool open_file(const std::filesystem::path& path, std::FILE*& file, Error& error) {
#if defined(_WIN32)
  if (_wfopen_s(&file, path.wstring().c_str(), L"rb") != 0) {
    file = nullptr;
  }
#else
  file = std::fopen(path.string().c_str(), "rb");
#endif
  if (file == nullptr) {
    error = {ErrorCategory::Audio, "audio_decode_failed",
             "Audio file could not be opened", true, path.string()};
    return false;
  }
  return true;
}

bool parse_header(std::FILE* file, WavFormat& format, uint64_t& file_size, Error& error) {
  uint8_t header[12];
  if (std::fread(header, 1, sizeof(header), file) != sizeof(header)) {
    error = {ErrorCategory::Audio, "audio_decode_failed",
             "File is too small to be a WAV container", true, std::string()};
    return false;
  }
  if (std::memcmp(header, "RIFF", 4) != 0 || std::memcmp(header + 8, "WAVE", 4) != 0) {
    error = {ErrorCategory::Audio, "audio_decode_failed",
             "Only RIFF/WAVE audio is supported by this build", true,
             "container is not WAV"};
    return false;
  }
  bool have_format = false;
  bool have_data = false;
  for (;;) {
    uint8_t chunk[8];
    size_t read = std::fread(chunk, 1, sizeof(chunk), file);
    if (read != sizeof(chunk)) {
      break;
    }
    uint32_t size = read_u32(chunk + 4);
    long position = std::ftell(file);
    if (position < 0) {
      break;
    }
    std::string id(reinterpret_cast<const char*>(chunk), 4);
    if (id == "fmt ") {
      std::vector<uint8_t> body(size < 64 ? size : 64);
      size_t body_read = std::fread(body.data(), 1, body.size(), file);
      if (body_read < 16) {
        error = {ErrorCategory::Audio, "audio_decode_failed", "Invalid WAV fmt chunk",
                 true, std::string()};
        return false;
      }
      format.tag = read_u16(body.data());
      format.channels = read_u16(body.data() + 2);
      format.sample_rate = read_u32(body.data() + 4);
      format.block_align = read_u16(body.data() + 12);
      format.bits_per_sample = read_u16(body.data() + 14);
      if (format.tag == kFormatExtensible && body_read >= 40) {
        format.tag = read_u16(body.data() + 24);
      }
      have_format = true;
    } else if (id == "data") {
      format.data_offset = static_cast<uint32_t>(position);
      format.data_size = size;
      have_data = true;
      if (have_format) {
        break;
      }
    }
    if (std::fseek(file, position + static_cast<long>(size) + (size % 2), SEEK_SET) != 0) {
      break;
    }
  }
  if (!have_format || !have_data) {
    error = {ErrorCategory::Audio, "audio_decode_failed",
             have_format ? "WAV file has no data chunk" : "WAV file has no fmt chunk", true,
             std::string()};
    return false;
  }
  if (std::fseek(file, 0, SEEK_END) == 0) {
    long end = std::ftell(file);
    file_size = end > 0 ? static_cast<uint64_t>(end) : 0;
  }
  return true;
}

bool validate_format(const WavFormat& format, Error& error) {
  bool supported_tag = format.tag == kFormatPcm || format.tag == kFormatFloat;
  if (!supported_tag) {
    error = {ErrorCategory::Audio, "unsupported_format",
             "Unsupported WAV encoding; convert the file to 16-bit PCM, 24-bit PCM, "
             "32-bit PCM or 32-bit float",
             true, "encoding=" + tag_name(format.tag)};
    return false;
  }
  if (format.channels == 0 || format.channels > 8) {
    error = {ErrorCategory::Audio, "unsupported_format",
             "Unsupported WAV channel count", true,
             "channels=" + std::to_string(format.channels)};
    return false;
  }
  if (format.sample_rate == 0 || format.sample_rate > 384000) {
    error = {ErrorCategory::Audio, "unsupported_format", "Unsupported WAV sample rate",
             true, "sample_rate=" + std::to_string(format.sample_rate)};
    return false;
  }
  bool supported_bits =
      (format.tag == kFormatPcm && (format.bits_per_sample == 8 ||
                                    format.bits_per_sample == 16 ||
                                    format.bits_per_sample == 24 ||
                                    format.bits_per_sample == 32)) ||
      (format.tag == kFormatFloat && (format.bits_per_sample == 32 ||
                                      format.bits_per_sample == 64));
  if (!supported_bits) {
    error = {ErrorCategory::Audio, "unsupported_format",
             "Unsupported WAV bit depth for this encoding", true,
             "encoding=" + tag_name(format.tag) +
                 "; bits=" + std::to_string(format.bits_per_sample)};
    return false;
  }
  if (format.block_align == 0) {
    error = {ErrorCategory::Audio, "audio_decode_failed", "Invalid WAV block alignment",
             true, std::string()};
    return false;
  }
  return true;
}

float decode_pcm_sample(const uint8_t* p, uint16_t bits) {
  switch (bits) {
    case 8:
      return (static_cast<int>(p[0]) - 128) / 128.0f;
    case 16: {
      int16_t value = static_cast<int16_t>(p[0] | (p[1] << 8));
      return value / 32768.0f;
    }
    case 24: {
      int32_t value = static_cast<int32_t>(p[0] | (p[1] << 8) | (p[2] << 16));
      if (value & 0x800000) {
        value |= ~0xFFFFFF;
      }
      return static_cast<float>(value / 8388608.0);
    }
    case 32: {
      int32_t value = static_cast<int32_t>(read_u32(p));
      return static_cast<float>(value / 2147483648.0);
    }
    default:
      return 0.0f;
  }
}

float decode_float_sample(const uint8_t* p, uint16_t bits) {
  if (bits == 32) {
    uint32_t raw = read_u32(p);
    float value = 0.0f;
    std::memcpy(&value, &raw, sizeof(value));
    return value;
  }
  uint64_t raw = static_cast<uint64_t>(read_u32(p)) |
                 (static_cast<uint64_t>(read_u32(p + 4)) << 32);
  double value = 0.0;
  std::memcpy(&value, &raw, sizeof(value));
  return static_cast<float>(value);
}

}  // namespace

bool WavDecoder::supports(const std::filesystem::path& path) {
  std::string extension = path.extension().string();
  std::transform(extension.begin(), extension.end(), extension.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return extension == ".wav" || extension == ".wave";
}

bool WavDecoder::inspect(const std::filesystem::path& path, AudioMetadata& metadata,
                         Error& error) {
  std::FILE* file = nullptr;
  if (!open_file(path, file, error)) {
    return false;
  }
  WavFormat format;
  uint64_t file_size = 0;
  bool ok = parse_header(file, format, file_size, error);
  std::fclose(file);
  if (!ok) {
    return false;
  }
  if (!validate_format(format, error)) {
    return false;
  }
  metadata.sample_rate = format.sample_rate;
  metadata.channels = format.channels;
  metadata.format = "wav";
  metadata.encoding = format.tag == kFormatPcm
                          ? "pcm_s" + std::to_string(format.bits_per_sample)
                          : "pcm_f" + std::to_string(format.bits_per_sample);
  uint64_t frames = format.block_align == 0 ? 0 : format.data_size / format.block_align;
  metadata.frame_count = frames;
  metadata.duration_seconds =
      format.sample_rate == 0 ? 0.0 : static_cast<double>(frames) / format.sample_rate;
  return true;
}

bool WavDecoder::decode(const std::filesystem::path& path, AudioBuffer& output, Error& error) {
  std::FILE* file = nullptr;
  if (!open_file(path, file, error)) {
    return false;
  }
  WavFormat format;
  uint64_t file_size = 0;
  bool ok = parse_header(file, format, file_size, error);
  if (!ok || !validate_format(format, error)) {
    std::fclose(file);
    return false;
  }
  size_t frame_bytes = format.block_align;
  size_t bytes_per_sample = frame_bytes / format.channels;
  if (bytes_per_sample == 0 || bytes_per_sample > 8) {
    std::fclose(file);
    error = {ErrorCategory::Audio, "audio_decode_failed", "Invalid WAV sample layout", true,
             std::string()};
    return false;
  }
  uint64_t frames = frame_bytes == 0 ? 0 : format.data_size / frame_bytes;
  if (frames == 0) {
    std::fclose(file);
    error = {ErrorCategory::Audio, "audio_decode_failed", "WAV file contains no audio",
             true, std::string()};
    return false;
  }
  if (std::fseek(file, static_cast<long>(format.data_offset), SEEK_SET) != 0) {
    std::fclose(file);
    error = {ErrorCategory::Audio, "audio_decode_failed", "WAV data chunk is unreadable",
             true, std::string()};
    return false;
  }

  output.samples.clear();
  output.samples.reserve(static_cast<size_t>(frames * format.channels));
  output.sample_rate = format.sample_rate;
  output.channels = format.channels;
  output.start_sample = 0;

  std::vector<uint8_t> block(static_cast<size_t>(frame_bytes) * 4096);
  uint64_t remaining = frames;
  while (remaining > 0) {
    uint64_t batch = std::min<uint64_t>(remaining, 4096);
    size_t wanted = static_cast<size_t>(batch) * frame_bytes;
    size_t read = std::fread(block.data(), 1, wanted, file);
    if (read < frame_bytes) {
      break;
    }
    size_t complete = read / frame_bytes;
    for (size_t i = 0; i < complete; ++i) {
      const uint8_t* frame = block.data() + i * frame_bytes;
      for (uint16_t channel = 0; channel < format.channels; ++channel) {
        const uint8_t* sample = frame + channel * bytes_per_sample;
        float value = format.tag == kFormatPcm
                          ? decode_pcm_sample(sample, static_cast<uint16_t>(bytes_per_sample * 8))
                          : decode_float_sample(sample, static_cast<uint16_t>(bytes_per_sample * 8));
        output.samples.push_back(value);
      }
    }
    remaining -= complete;
    if (complete < batch) {
      break;
    }
  }
  std::fclose(file);
  if (output.samples.empty()) {
    error = {ErrorCategory::Audio, "audio_decode_failed", "WAV decoding produced no samples",
             true, std::string()};
    return false;
  }
  return true;
}

}  // namespace kotoba::audio
