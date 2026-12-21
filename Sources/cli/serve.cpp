#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "internal.hpp"
#include "kotoba/audio.hpp"
#include "kotoba/cli.hpp"
#include "kotoba/log.hpp"
#include "kotoba/platform.hpp"
#include "kotoba/protocol.hpp"
#include "kotoba/text.hpp"

namespace kotoba::cli::internal {
namespace {

using Clock = std::chrono::steady_clock;

constexpr uint32_t kSampleRate = 16000;
constexpr size_t kMaxQueuedSamples = kSampleRate * 10;  // bounded 10 s backlog

std::string generate_session_id() {
  auto now = std::chrono::system_clock::now().time_since_epoch();
  long long millis =
      std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
  std::string stamp = std::to_string(millis);
  return "session-" + stamp;
}

class AudioQueue {
 public:
  void push(const float* samples, size_t count) {
    std::lock_guard<std::mutex> guard(mutex_);
    if (closed_) {
      return;
    }
    if (queued_ + count > kMaxQueuedSamples) {
      dropped_ += count;
      return;
    }
    buffer_.insert(buffer_.end(), samples, samples + count);
    queued_ += count;
    condition_.notify_one();
  }

  bool pop(std::vector<float>& out, bool& closed, int timeout_ms) {
    std::unique_lock<std::mutex> lock(mutex_);
    if (!condition_.wait_for(lock, std::chrono::milliseconds(timeout_ms),
                             [this] { return closed_ || !buffer_.empty(); })) {
      return false;
    }
    closed = closed_;
    out.assign(buffer_.begin(), buffer_.end());
    buffer_.clear();
    queued_ = 0;
    return true;
  }

  void close() {
    std::lock_guard<std::mutex> guard(mutex_);
    closed_ = true;
    condition_.notify_all();
  }

  uint64_t dropped() const {
    std::lock_guard<std::mutex> guard(mutex_);
    return dropped_;
  }

 private:
  mutable std::mutex mutex_;
  std::condition_variable condition_;
  std::deque<float> buffer_;
  size_t queued_ = 0;
  uint64_t dropped_ = 0;
  bool closed_ = false;
};

struct ControlState {
  std::atomic<bool> stop{false};
  std::atomic<bool> paused{false};
  std::atomic<bool> flush{false};
  std::atomic<bool> stats{false};
};

struct Stats {
  uint64_t audio_samples = 0;
  uint64_t segments = 0;
  double inference_seconds = 0.0;
  Clock::time_point started = Clock::now();
  double model_load_seconds = 0.0;
};

class SessionRunner {
 public:
  SessionRunner(const Arguments& arguments, ModelContext context,
                std::unique_ptr<inference::Engine> engine, inference::DecodeOptions options)
      : arguments_(arguments),
        context_(std::move(context)),
        engine_(std::move(engine)),
        options_(std::move(options)),
        writer_(stdout) {
    writer_.set_session(arguments_.session_id);
  }

  bool ready_for(const std::string& source, double model_load_seconds);
  void finish(const std::string& reason);
  int run_microphone();
  int run_stdin();

  uint64_t dropped_samples() const { return queue_.dropped(); }

 private:
  void emit_status(const std::string& state);
  void emit_error(const Error& error);
  void emit_stats(double model_load_seconds);
  void transcribe_segment(const audio::AudioSegment& segment);
  void process_segments(const std::vector<audio::AudioSegment>& segments);
  void handle_controls();

  Arguments arguments_;
  ModelContext context_;
  std::unique_ptr<inference::Engine> engine_;
  inference::DecodeOptions options_;
  protocol::EventWriter writer_;
  audio::Segmenter segmenter_;
  AudioQueue queue_;
  ControlState control_;
  Stats stats_;
};

void SessionRunner::emit_status(const std::string& state) {
  auto draft = writer_.draft(protocol::EventKind::Status);
  draft.str("state", state);
  writer_.write(draft);
}

void SessionRunner::emit_error(const Error& error) {
  auto draft = writer_.draft(protocol::EventKind::Error);
  draft.str("code", error.code);
  draft.str("message", error.message);
  draft.boolean("fatal", error.fatal);
  if (error.detail.has_value()) {
    draft.raw("details", "{\"detail\":" + protocol::json_string(*error.detail) + "}");
  } else {
    draft.raw("details", "{}");
  }
  writer_.write(draft);
}

void SessionRunner::emit_stats(double model_load_seconds) {
  double audio_seconds =
      static_cast<double>(stats_.audio_samples) / static_cast<double>(kSampleRate);
  double wall_seconds = std::chrono::duration<double>(Clock::now() - stats_.started).count();
  auto draft = writer_.draft(protocol::EventKind::Stats);
  draft.real("audioSeconds", audio_seconds, 3);
  draft.real("processedSeconds", wall_seconds, 3);
  draft.integer("queueDepth", 0);
  draft.integer("droppedSamples", static_cast<long long>(queue_.dropped()));
  draft.real("modelLoadSeconds", model_load_seconds, 3);
  draft.real("inferenceSeconds", stats_.inference_seconds, 3);
  draft.real("rtf", audio_seconds > 0.0 ? stats_.inference_seconds / audio_seconds : 0.0, 3);
  writer_.write(draft);
}

void SessionRunner::transcribe_segment(const audio::AudioSegment& segment) {
  Error error;
  inference::Transcript transcript;
  if (!engine_->transcribe(segment.audio, options_, transcript, error)) {
    emit_error(error);
    return;
  }
  stats_.inference_seconds += transcript.inference_seconds;

  auto started = writer_.draft(protocol::EventKind::Speech);
  started.str("state", "started");
  started.str("id", segment.id);
  started.integer("t0", static_cast<long long>(segment.start_sample * 1000 / kSampleRate));
  writer_.write(started);

  if (!transcript.text.empty()) {
    uint64_t t0 = segment.start_sample * 1000 / kSampleRate;
    uint64_t t1 = segment.end_sample * 1000 / kSampleRate;
    auto final_draft = writer_.draft(protocol::EventKind::Final);
    final_draft.str("id", segment.id);
    final_draft.integer("t0", static_cast<long long>(t0));
    final_draft.integer("t1", static_cast<long long>(t1));
    final_draft.str("text", transcript.text);
    final_draft.str("language", options_.language);
    final_draft.boolean("isFinal", true);
    final_draft.integer("durationMs", static_cast<long long>(t1 - t0));
    final_draft.null("speakerId");
    final_draft.array("tokens", {});
    writer_.write(final_draft);
    ++stats_.segments;
  }

  auto ended = writer_.draft(protocol::EventKind::Speech);
  ended.str("state", "ended");
  ended.str("id", segment.id);
  ended.integer("t0", static_cast<long long>(segment.end_sample * 1000 / kSampleRate));
  writer_.write(ended);
}

bool SessionRunner::ready_for(const std::string& source, double model_load_seconds) {
  Error error;
  if (!segmenter_.configure(arguments_.vad_options, kSampleRate, error)) {
    emit_error(error);
    return false;
  }
  stats_.model_load_seconds = model_load_seconds;
  stats_.started = Clock::now();
  const inference::EngineInfo& info = engine_->info();
  auto draft = writer_.draft(protocol::EventKind::Ready);
  draft.str("version", KOTOBA_CLI_VERSION);
  draft.str("model", info.model_id);
  draft.str("modelType", info.model_type);
  draft.str("modelVersion", info.model_version);
  draft.str("engine", info.engine);
  draft.str("engineVersion", info.engine_version);
  draft.str("language", options_.language);
  draft.str("backend", info.backend);
  draft.str("device", info.device);
  draft.str("requestedComputeType", info.requested_compute_type);
  draft.str("computeType", info.compute_type);
  draft.str("source", source);
  draft.integer("sampleRate", static_cast<long long>(info.sample_rate));
  draft.integer("channels", static_cast<long long>(info.channels));
  draft.str("strategy", arguments_.strategy);
  if (arguments_.chunk_ms == 0) {
    draft.null("effectiveChunkMs");
  } else {
    draft.integer("effectiveChunkMs", static_cast<long long>(arguments_.chunk_ms));
  }
  draft.raw("capabilities",
            "{\"transcription\":true,\"segmentTimestamps\":true,\"wordTimestamps\":false,"
            "\"partial\":false,\"streaming\":false,\"diarization\":false}");
  return writer_.write(draft);
}

void SessionRunner::finish(const std::string& reason) {
  emit_stats(stats_.model_load_seconds);
  emit_status("stopped");
  double audio_seconds =
      static_cast<double>(stats_.audio_samples) / static_cast<double>(kSampleRate);
  double wall_seconds = std::chrono::duration<double>(Clock::now() - stats_.started).count();
  auto draft = writer_.draft(protocol::EventKind::Stopped);
  draft.str("reason", reason);
  draft.real("audioSeconds", audio_seconds, 3);
  draft.real("wallSeconds", wall_seconds, 3);
  draft.integer("segments", static_cast<long long>(stats_.segments));
  writer_.write(draft);
}

void SessionRunner::process_segments(const std::vector<audio::AudioSegment>& segments) {
  for (const auto& segment : segments) {
    stats_.audio_samples += segment.audio.samples.size();
    transcribe_segment(segment);
  }
}

void SessionRunner::handle_controls() {
  if (control_.flush.exchange(false)) {
    process_segments(segmenter_.flush());
  }
  if (control_.stats.exchange(false)) {
    emit_stats(0.0);
  }
}

int SessionRunner::run_microphone() {
  Error error;
  audio::AudioCapture capture;
  std::string device_id = arguments_.device_id;
  if (device_id == "default") {
    if (!audio::AudioCapture::default_device_id(device_id, error)) {
      emit_error(error);
      return exit_code_for(error);
    }
  }
  bool opened = capture.open(
      device_id, kSampleRate, 1,
      [this](const float* samples, size_t count) { queue_.push(samples, count); }, error);
  if (!opened) {
    emit_error(error);
    return exit_code_for(error);
  }

  std::thread control_thread([this]() {
    protocol::CommandReader reader;
    std::string line;
    while (!control_.stop.load()) {
      if (!reader.next_line(line)) {
        // EOF on the control channel means the host closed stdin; keep the
        // session alive until it sends stop or terminates the process.
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        continue;
      }
      protocol::ControlCommand command;
      std::string message;
      if (!reader.parse(line, command, message)) {
        auto draft = writer_.draft(protocol::EventKind::Warning);
        draft.str("code", "protocol_error");
        draft.str("message", message);
        draft.raw("details", "{}");
        writer_.write(draft);
        continue;
      }
      if (command.command == "stop") {
        control_.stop.store(true);
      } else if (command.command == "pause") {
        control_.paused.store(true);
      } else if (command.command == "resume") {
        control_.paused.store(false);
      } else if (command.command == "flush") {
        control_.flush.store(true);
      } else if (command.command == "get_stats") {
        control_.stats.store(true);
      } else {
        auto draft = writer_.draft(protocol::EventKind::Warning);
        draft.str("code", "protocol_error");
        draft.str("message", "Unknown control command");
        draft.raw("details", "{\"cmd\":" + protocol::json_string(command.command) + "}");
        writer_.write(draft);
      }
      line.clear();
    }
  });

  emit_status("listening");
  std::vector<float> chunk;
  while (!control_.stop.load()) {
    bool closed = false;
    if (queue_.pop(chunk, closed, 200)) {
      if (!control_.paused.load() && !chunk.empty()) {
        audio::AudioBuffer buffer;
        buffer.samples = chunk;
        buffer.sample_rate = kSampleRate;
        buffer.channels = 1;
        buffer.start_sample = segmenter_.clock();
        process_segments(segmenter_.push(buffer));
      }
    }
    handle_controls();
  }

  capture.close();
  queue_.close();
  control_thread.join();
  emit_status("stopping");
  process_segments(segmenter_.flush());
  return kExitOk;
}

int SessionRunner::run_stdin() {
  emit_status("listening");
  const size_t bytes_per_sample = arguments_.sample_format == "f32le" ? 4 : 2;
  const size_t chunk_frames = 1600;  // 100 ms at 16 kHz
  std::vector<uint8_t> raw(chunk_frames * bytes_per_sample * arguments_.channels);
  uint64_t consumed_frames = 0;
  bool eof = false;

  while (!eof) {
    size_t read = std::fread(raw.data(), 1, raw.size(), stdin);
    if (read < raw.size()) {
      eof = true;
    }
    size_t frames = read / (bytes_per_sample * arguments_.channels);
    if (frames == 0) {
      continue;
    }
    audio::AudioBuffer buffer;
    buffer.samples.resize(frames);
    for (size_t i = 0; i < frames; ++i) {
      double sum = 0.0;
      for (uint32_t channel = 0; channel < arguments_.channels; ++channel) {
        size_t offset = (i * arguments_.channels + channel) * bytes_per_sample;
        if (bytes_per_sample == 2) {
          int16_t value = 0;
          std::memcpy(&value, raw.data() + offset, sizeof(value));
          sum += static_cast<double>(value) / 32768.0;
        } else {
          float value = 0.0f;
          std::memcpy(&value, raw.data() + offset, sizeof(value));
          sum += value;
        }
      }
      buffer.samples[i] = static_cast<float>(sum / arguments_.channels);
    }
    buffer.sample_rate = arguments_.sample_rate;
    buffer.channels = 1;
    buffer.start_sample = static_cast<uint64_t>(static_cast<double>(consumed_frames) *
                                                static_cast<double>(kSampleRate) /
                                                arguments_.sample_rate);
    consumed_frames += frames;

    audio::AudioBuffer normalized;
    if (arguments_.sample_rate == kSampleRate) {
      normalized = buffer;
    } else {
      Error error;
      if (!audio::AudioResampler::normalize(buffer, normalized, kSampleRate, error)) {
        emit_error(error);
        return exit_code_for(error);
      }
    }
    process_segments(segmenter_.push(normalized));
  }
  emit_status("stopping");
  process_segments(segmenter_.flush());
  return kExitOk;
}

}  // namespace

int run_serve(const Arguments& arguments, const std::string& version) {
  (void)version;
  Error error;
  if (arguments.source == SourceMode::File) {
    error = {ErrorCategory::Arguments, "invalid_arguments",
             "serve does not accept --input; use the transcribe command", true,
             std::string()};
    return report_error(error, arguments.json_errors);
  }

  ModelContext context;
  const auto load_started = Clock::now();
  if (!resolve_model(arguments, context, error)) {
    return report_error(error, arguments.json_errors);
  }
  std::unique_ptr<inference::Engine> engine;
  if (!open_engine(arguments, context, engine, error)) {
    return report_error(error, arguments.json_errors);
  }
  const double model_load_seconds =
      std::chrono::duration<double>(Clock::now() - load_started).count();

  inference::DecodeOptions options;
  if (!decode_options(arguments, options, error)) {
    return report_error(error, arguments.json_errors);
  }

  Arguments session_arguments = arguments;
  session_arguments.session_id =
      arguments.session_id.empty() ? generate_session_id() : arguments.session_id;
  session_arguments.model_id = context.manifest.model_id;

  SessionRunner runner(session_arguments, context, std::move(engine), options);
  const std::string source_name = arguments.source == SourceMode::Stdin ? "stdin" : "mic";
  if (!runner.ready_for(source_name, model_load_seconds)) {
    return kExitModel;
  }
  int status =
      arguments.source == SourceMode::Stdin ? runner.run_stdin() : runner.run_microphone();
  runner.finish(arguments.source == SourceMode::Stdin ? "eof" : "requested");
  return status;
}

}  // namespace kotoba::cli::internal
