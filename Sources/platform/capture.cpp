#include "kotoba/audio.hpp"

#include <cstring>
#include <string>
#include <vector>

#if defined(KOTOBA_ENABLE_MICROPHONE)
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
#endif

namespace kotoba::audio {

#if defined(KOTOBA_ENABLE_MICROPHONE)

struct AudioCapture::Impl {
  ma_context context{};
  ma_device device{};
  bool context_ready = false;
  bool device_ready = false;
  AudioCapture::Sink sink;
};

namespace {

void data_callback(ma_device* device, void* /*output*/, const void* input, ma_uint32 frames) {
  auto* impl = static_cast<AudioCapture::Impl*>(device->pUserData);
  if (impl == nullptr || impl->sink == nullptr || input == nullptr || frames == 0) {
    return;
  }
  impl->sink(static_cast<const float*>(input), static_cast<size_t>(frames) * device->capture.channels);
}

std::string device_name(const ma_device_info& info) {
  std::string name(info.name);
  return name.empty() ? std::string("unknown") : name;
}

}  // namespace

std::vector<CaptureDevice> AudioCapture::devices() {
  std::vector<CaptureDevice> result;
  ma_context context;
  if (ma_context_init(nullptr, 0, nullptr, &context) != MA_SUCCESS) {
    return result;
  }
  ma_device_info* playback = nullptr;
  ma_uint32 playback_count = 0;
  ma_device_info* capture = nullptr;
  ma_uint32 capture_count = 0;
  if (ma_context_get_devices(&context, &playback, &playback_count, &capture, &capture_count) ==
      MA_SUCCESS) {
    for (ma_uint32 i = 0; i < capture_count; ++i) {
      CaptureDevice device;
      device.id = std::to_string(i);
      device.name = device_name(capture[i]);
      device.is_default = capture[i].isDefault == MA_TRUE;
      result.push_back(device);
    }
  }
  ma_context_uninit(&context);
  return result;
}

bool AudioCapture::default_device_id(std::string& id, Error& error) {
  ma_context context;
  if (ma_context_init(nullptr, 0, nullptr, &context) != MA_SUCCESS) {
    error = {ErrorCategory::Audio, "capture_unavailable",
             "No audio backend is available on this platform", true, std::string()};
    return false;
  }
  ma_device_info* playback = nullptr;
  ma_uint32 playback_count = 0;
  ma_device_info* capture = nullptr;
  ma_uint32 capture_count = 0;
  bool found = false;
  if (ma_context_get_devices(&context, &playback, &playback_count, &capture, &capture_count) ==
      MA_SUCCESS) {
    for (ma_uint32 i = 0; i < capture_count; ++i) {
      if (capture[i].isDefault == MA_TRUE) {
        id = std::to_string(i);
        found = true;
        break;
      }
    }
    if (!found && capture_count > 0) {
      id = "0";
      found = true;
    }
  }
  ma_context_uninit(&context);
  if (!found) {
    error = {ErrorCategory::Audio, "capture_unavailable",
             "No microphone is available on this platform", true, std::string()};
  }
  return found;
}

bool AudioCapture::open(const std::string& device_id, uint32_t sample_rate, uint32_t channels,
                        Sink sink, Error& error) {
  close();
  impl_ = new Impl();
  impl_->sink = std::move(sink);
  if (ma_context_init(nullptr, 0, nullptr, &impl_->context) != MA_SUCCESS) {
    error = {ErrorCategory::Audio, "capture_unavailable",
             "No audio backend is available on this platform", true, std::string()};
    close();
    return false;
  }
  impl_->context_ready = true;

  ma_device_info* playback = nullptr;
  ma_uint32 playback_count = 0;
  ma_device_info* capture = nullptr;
  ma_uint32 capture_count = 0;
  ma_device_id* selected = nullptr;
  ma_device_id selected_id{};
  bool have_id = false;
  if (ma_context_get_devices(&impl_->context, &playback, &playback_count, &capture,
                             &capture_count) == MA_SUCCESS) {
    if (!device_id.empty()) {
      long long index = -1;
      try {
        index = std::stoll(device_id);
      } catch (...) {
        index = -1;
      }
      if (index >= 0 && index < static_cast<long long>(capture_count)) {
        selected_id = capture[index].id;
        have_id = true;
      }
    }
    if (!have_id) {
      for (ma_uint32 i = 0; i < capture_count; ++i) {
        if (capture[i].isDefault == MA_TRUE) {
          selected_id = capture[i].id;
          have_id = true;
          break;
        }
      }
    }
  }
  if (!have_id) {
    error = {ErrorCategory::Audio, "capture_unavailable",
             "No microphone is available on this platform", true,
             "device=" + device_id};
    close();
    return false;
  }
  selected = &selected_id;

  ma_device_config config = ma_device_config_init(ma_device_type_capture);
  config.capture.format = ma_format_f32;
  config.capture.channels = channels == 0 ? 1 : channels;
  config.sampleRate = sample_rate == 0 ? 16000 : sample_rate;
  config.dataCallback = data_callback;
  config.pUserData = impl_;
  config.capture.pDeviceID = selected;

  ma_result result = ma_device_init(&impl_->context, &config, &impl_->device);
  if (result != MA_SUCCESS) {
    error = {ErrorCategory::Permission, "permission_denied",
             "Microphone access could not be acquired", true,
             "device=" + device_id + "; reason=" + ma_result_description(result)};
    close();
    return false;
  }
  impl_->device_ready = true;
  sample_rate_ = impl_->device.sampleRate;
  channels_ = impl_->device.capture.channels;

  result = ma_device_start(&impl_->device);
  if (result != MA_SUCCESS) {
    error = {ErrorCategory::Audio, "capture_unavailable", "Microphone capture did not start",
             true, "reason=" + std::string(ma_result_description(result))};
    close();
    return false;
  }
  running_ = true;
  return true;
}

void AudioCapture::close() {
  running_ = false;
  if (impl_ == nullptr) {
    return;
  }
  if (impl_->device_ready) {
    ma_device_stop(&impl_->device);
    ma_device_uninit(&impl_->device);
    impl_->device_ready = false;
  }
  if (impl_->context_ready) {
    ma_context_uninit(&impl_->context);
    impl_->context_ready = false;
  }
  delete impl_;
  impl_ = nullptr;
}

#else  // microphone capture disabled at configure time

struct AudioCapture::Impl {};

std::vector<CaptureDevice> AudioCapture::devices() { return {}; }

bool AudioCapture::default_device_id(std::string&, Error& error) {
  error = {ErrorCategory::Audio, "capture_unavailable",
           "This build was configured without microphone capture", true, std::string()};
  return false;
}

bool AudioCapture::open(const std::string&, uint32_t, uint32_t, Sink, Error& error) {
  error = {ErrorCategory::Audio, "capture_unavailable",
           "This build was configured without microphone capture", true, std::string()};
  return false;
}

void AudioCapture::close() {}

#endif

}  // namespace kotoba::audio
