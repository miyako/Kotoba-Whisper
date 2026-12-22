// Self contained native tests: no test framework, so the same binary runs on
// macOS and Windows CI without extra dependencies. Each check reports a line so
// a failure names the exact contract that broke.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "kotoba/audio.hpp"
#include "kotoba/cli.hpp"
#include "kotoba/error.hpp"
#include "kotoba/protocol.hpp"
#include "kotoba/sha256.hpp"
#include "kotoba/text.hpp"
#include "kotoba/whisper.hpp"

// The suite exercises the public headers directly, so it opts into the project
// namespace instead of qualifying every symbol.
using namespace kotoba;

namespace {

int g_failures = 0;
int g_checks = 0;

void check(bool condition, const std::string& description) {
  ++g_checks;
  if (!condition) {
    ++g_failures;
    std::fprintf(stderr, "FAIL %s\n", description.c_str());
  }
}

template <typename T>
void check_equal(const T& actual, const T& expected, const std::string& description) {
  ++g_checks;
  if (!(actual == expected)) {
    ++g_failures;
    std::fprintf(stderr, "FAIL %s\n", description.c_str());
  }
}

std::filesystem::path temporary_path(const std::string& name) {
  std::filesystem::path base = std::filesystem::temp_directory_path() / "kotoba-native-tests";
  std::error_code error;
  std::filesystem::create_directories(base, error);
  return base / name;
}

void write_text_file(const std::filesystem::path& path, const std::string& content) {
  std::FILE* file = std::fopen(path.string().c_str(), "wb");
  if (file == nullptr) {
    return;
  }
  std::fwrite(content.data(), 1, content.size(), file);
  std::fclose(file);
}

// Writes a mono 16-bit WAV holding `seconds` of a quiet 440 Hz tone.
std::filesystem::path write_test_wav(const std::string& name, double seconds,
                                     uint32_t sample_rate = 16000) {
  std::filesystem::path path = temporary_path(name);
  size_t frames = static_cast<size_t>(seconds * sample_rate);
  std::vector<int16_t> samples(frames);
  for (size_t i = 0; i < frames; ++i) {
    double value = std::sin(2.0 * 3.14159265358979323846 * 440.0 *
                            static_cast<double>(i) / sample_rate) *
                   8000.0;
    samples[i] = static_cast<int16_t>(value);
  }
  size_t data_bytes = samples.size() * sizeof(int16_t);
  std::FILE* file = std::fopen(path.string().c_str(), "wb");
  if (file == nullptr) {
    return path;
  }
  auto write_u32 = [file](uint32_t value) { std::fwrite(&value, 4, 1, file); };
  auto write_u16 = [file](uint16_t value) { std::fwrite(&value, 2, 1, file); };
  std::fwrite("RIFF", 1, 4, file);
  write_u32(static_cast<uint32_t>(36 + data_bytes));
  std::fwrite("WAVEfmt ", 1, 8, file);
  write_u32(16);
  write_u16(1);                                  // PCM
  write_u16(1);                                  // mono
  write_u32(sample_rate);                        // sample rate
  write_u32(sample_rate * 2);                    // byte rate
  write_u16(2);                                  // block align
  write_u16(16);                                 // bits per sample
  std::fwrite("data", 1, 4, file);
  write_u32(static_cast<uint32_t>(data_bytes));
  std::fwrite(samples.data(), sizeof(int16_t), samples.size(), file);
  std::fclose(file);
  return path;
}

void test_error_codes() {
  Error arguments{ErrorCategory::Arguments, "invalid_arguments", "bad", true, std::nullopt};
  check_equal(exit_code_for(arguments), 2, "argument errors exit with 2");
  Error model_error{ErrorCategory::Model, "model_missing", "missing", true, std::nullopt};
  check_equal(exit_code_for(model_error), 3, "model errors exit with 3");
  Error audio_error{ErrorCategory::Audio, "audio_decode_failed", "bad", true, std::nullopt};
  check_equal(exit_code_for(audio_error), 4, "audio errors exit with 4");
  Error inference_error{ErrorCategory::Inference, "inference_failed", "bad", true,
                        std::nullopt};
  check_equal(exit_code_for(inference_error), 5, "inference errors exit with 5");
  Error network_error{ErrorCategory::Network, "network_failed", "bad", true, std::nullopt};
  check_equal(exit_code_for(network_error), 6, "network errors exit with 6");
  Error output_error{ErrorCategory::Output, "output_error", "bad", true, std::nullopt};
  check_equal(exit_code_for(output_error), 7, "output errors exit with 7");
}

void test_sha256() {
  check_equal(sha256_hex(""),
              std::string("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"),
              "sha256 of the empty string");
  check_equal(sha256_hex("abc"),
              std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"),
              "sha256 of abc");
  check_equal(sha256_hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"),
              std::string("248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"),
              "sha256 of the two-block vector");

  std::filesystem::path path = temporary_path("sha256.txt");
  write_text_file(path, "abc");
  std::string hex;
  std::string failure;
  check(sha256_file(path, hex, failure), "sha256_file succeeds");
  check_equal(hex, sha256_hex("abc"), "sha256_file matches the in-memory digest");
}

void test_text_helpers() {
  check(utf8_valid("Japanese 音声"), "valid UTF-8 is accepted");
  check(!utf8_valid("\xff\xfe"), "invalid UTF-8 is rejected");
  check_equal(utf8_sanitize("a\xff" "b"), std::string("a\xef\xbf\xbd" "b"),
              "invalid bytes become U+FFFD");
  check_equal(trim("  padded \t"), std::string("padded"), "trim removes ASCII whitespace");
  check_equal(to_lower("MiXeD"), std::string("mixed"), "to_lower lowercases ASCII");
  check_equal(formatSrtTime(3723456), std::string("01:02:03,456"), "SRT timestamp");
  check_equal(formatVttTime(3723456), std::string("01:02:03.456"), "VTT timestamp");
  check_equal(base64_encode("kotoba"), std::string("a290b2Jh"), "base64 encoding");
  check_equal(base64_encode("ab"), std::string("YWI="), "base64 pads partial groups");
  double number = 0.0;
  check(parse_double("1.25", number) && number == 1.25, "parse_double accepts decimals");
  check(!parse_double("1.25x", number), "parse_double rejects trailing characters");
  long long integer = 0;
  check(parse_integer("-45", integer) && integer == -45, "parse_integer accepts negatives");
  check(!parse_integer("4.5", integer), "parse_integer rejects decimals");
}

void test_json_encoding() {
  check_equal(protocol::json_string("a\"b\\c\n"), std::string("\"a\\\"b\\\\c\\n\""),
              "JSON escaping covers quote, backslash and newline");
  check_equal(protocol::json_string("音声"), std::string("\"音声\""),
              "UTF-8 passes through unescaped");
  check_equal(protocol::json_string("\x01"), std::string("\"\\u0001\""),
              "control characters are escaped");

  protocol::EventDraft draft;
  draft.str("kind", "ready").integer("protocol", 1).boolean("ok", true).null("optional");
  check_equal(draft.body(), std::string("\"kind\":\"ready\",\"protocol\":1,\"ok\":true,"
                                        "\"optional\":null"),
              "EventDraft keeps insertion order");
  check_equal(protocol::kind_name(protocol::EventKind::Final), std::string("final"),
              "final event kind name");
  check(!protocol::kind_from_name("nonsense").has_value(), "unknown kind is rejected");
}

void test_wav_decoding() {
  std::filesystem::path path = write_test_wav("tone.wav", 0.5);
  check(audio::WavDecoder::supports(path), "WAV files are supported");

  audio::AudioMetadata metadata;
  Error error;
  check(audio::WavDecoder::inspect(path, metadata, error), "WAV header inspection succeeds");
  check_equal(metadata.sample_rate, 16000u, "WAV sample rate is read");
  check_equal(metadata.channels, 1u, "WAV channel count is read");
  check_equal(metadata.frame_count, static_cast<uint64_t>(8000), "WAV frame count is read");

  audio::AudioBuffer buffer;
  check(audio::WavDecoder::decode(path, buffer, error), "WAV decoding succeeds");
  check_equal(buffer.samples.size(), static_cast<size_t>(8000), "decoded sample count");
  check(std::fabs(buffer.samples[0]) < 0.001f, "the tone starts near silence");
  bool bounded = true;
  for (float sample : buffer.samples) {
    if (sample < -1.0f || sample > 1.0f) {
      bounded = false;
      break;
    }
  }
  check(bounded, "decoded samples stay in [-1, 1]");

  // A truncated header must fail cleanly instead of reading garbage.
  std::filesystem::path broken = temporary_path("broken.wav");
  write_text_file(broken, "RIFF\x10\x00\x00\x00WAVE");
  audio::AudioBuffer ignored;
  check(!audio::WavDecoder::decode(broken, ignored, error),
        "a truncated WAV is rejected with an error");

  std::filesystem::path not_audio = temporary_path("notes.txt");
  write_text_file(not_audio, "hello");
  check(!audio::WavDecoder::supports(not_audio), "non-WAV input is not advertised");
}

void test_resampler() {
  audio::AudioBuffer input;
  input.sample_rate = 44100;
  input.channels = 2;
  input.samples.resize(44100 * 2);
  for (size_t i = 0; i < input.samples.size(); i += 2) {
    float value = static_cast<float>(std::sin(2.0 * 3.14159265358979323846 * 440.0 *
                                              static_cast<double>(i / 2) / 44100.0) *
                                     0.5);
    input.samples[i] = value;
    input.samples[i + 1] = value;
  }
  audio::AudioBuffer output;
  Error error;
  check(audio::AudioResampler::normalize(input, output, 16000, error),
        "stereo 44.1 kHz audio normalizes to mono 16 kHz");
  check_equal(output.sample_rate, 16000u, "normalized sample rate");
  check_equal(output.channels, 1u, "normalized channel count");
  check(output.samples.size() > 15000 && output.samples.size() < 17000,
        "normalized sample count matches one second at 16 kHz");
}

void test_vad_and_segmenter() {
  Error error;
  audio::VADOptions options;
  options.threshold_db = -45.0f;
  options.min_utterance_ms = 200;
  options.hangover_ms = 300;

  audio::VoiceActivityDetector detector;
  check(detector.configure(options, 16000, error), "VAD configures");
  check(!detector.speaking(), "VAD starts silent");

  std::vector<float> silence(16000, 0.0f);
  detector.process(silence.data(), silence.size());
  check(!detector.speaking(), "digital silence never triggers the detector");

  audio::Segmenter segmenter;
  check(segmenter.configure(options, 16000, error), "segmenter configures");
  audio::AudioBuffer quiet;
  quiet.samples.assign(16000, 0.0f);
  quiet.sample_rate = 16000;
  check(segmenter.push(quiet).empty(), "silence alone produces no segment");
  check_equal(segmenter.clock(), static_cast<uint64_t>(16000),
              "segmenter clock advances with consumed audio");

  // Speech burst followed by a pause: one bounded utterance on the audio clock.
  audio::AudioBuffer speech;
  speech.sample_rate = 16000;
  speech.start_sample = segmenter.clock();
  speech.samples.resize(16000);
  for (size_t i = 0; i < speech.samples.size(); ++i) {
    speech.samples[i] = static_cast<float>(std::sin(2.0 * 3.14159265358979323846 * 220.0 *
                                                    static_cast<double>(i) / 16000.0) *
                                           0.4);
  }
  auto first = segmenter.push(speech);
  audio::AudioBuffer pause;
  pause.sample_rate = 16000;
  pause.start_sample = segmenter.clock();
  pause.samples.assign(16000, 0.0f);
  for (const auto& item : segmenter.push(pause)) {
    first.push_back(item);
  }
  for (const auto& item : segmenter.flush()) {
    first.push_back(item);
  }
  check(!first.empty(), "a speech burst produces at least one segment");
  if (!first.empty()) {
    const auto& segment = first.front();
    check(segment.end_sample > segment.start_sample, "segment boundaries are ordered");
    check_equal(static_cast<uint64_t>(segment.audio.samples.size()),
                segment.end_sample - segment.start_sample,
                "segment audio length matches its sample range");
    check(segment.start_sample < 16000, "segment start stays on the session clock");
  }
}

// Small buffers (100 ms) must still accumulate the configured hangover, otherwise
// streamed sessions never split utterances.
void test_vad_small_buffers() {
  Error error;
  audio::VADOptions options;
  options.hangover_ms = 600;
  audio::Segmenter segmenter;
  check(segmenter.configure(options, 16000, error), "small-buffer segmenter configures");

  std::vector<audio::AudioSegment> segments;
  auto feed = [&](size_t samples, bool voiced) {
    const size_t chunk = 1600;
    for (size_t offset = 0; offset < samples; offset += chunk) {
      const size_t length = std::min(chunk, samples - offset);
      audio::AudioBuffer buffer;
      buffer.sample_rate = 16000;
      buffer.channels = 1;
      buffer.start_sample = segmenter.clock();
      buffer.samples.resize(length);
      for (size_t i = 0; i < length; ++i) {
        buffer.samples[i] =
            voiced ? static_cast<float>(std::sin(2.0 * 3.14159265358979323846 * 220.0 *
                                                 static_cast<double>(offset + i) / 16000.0) *
                                         0.4f)
                   : 0.0f;
      }
      for (auto& segment : segmenter.push(buffer)) {
        segments.push_back(std::move(segment));
      }
    }
  };

  feed(8000, false);
  feed(16000, true);
  feed(32000, false);  // two seconds of silence: longer than the hangover
  for (auto& segment : segmenter.flush()) {
    segments.push_back(std::move(segment));
  }
  check_equal(segments.size(), static_cast<size_t>(1),
              "100 ms buffers still close an utterance after the hangover");
  if (!segments.empty()) {
    check(segments.front().start_sample < 8000, "the pre-roll keeps the utterance head");
    check(segments.front().end_sample < 8000 + 16000 + 16000,
          "the utterance ends before the trailing silence is consumed");
  }
}

void test_mel_spectrogram() {
  std::vector<float> audio(16000, 0.0f);
  for (size_t i = 0; i < audio.size(); ++i) {
    audio[i] = static_cast<float>(std::sin(2.0 * 3.14159265358979323846 * 1000.0 *
                                           static_cast<double>(i) / 16000.0) *
                                  0.5);
  }
  Error error;
  std::vector<float> features;
  check(whisper::log_mel_spectrogram(audio.data(), audio.size(), 128, features, error),
        "mel spectrogram computes");
  check_equal(features.size(), static_cast<size_t>(128 * 3000),
              "mel features are 128 x 3000");
  bool finite = true;
  float maximum = features.empty() ? 0.0f : features[0];
  float minimum = maximum;
  for (float value : features) {
    if (!std::isfinite(value)) {
      finite = false;
      break;
    }
    maximum = std::max(maximum, value);
    minimum = std::min(minimum, value);
  }
  check(finite, "mel features are finite");
  check(maximum <= 4.0f && minimum >= -1.0f - 1e-4f,
        "mel features stay within the (x+4)/4 range");
}

void test_vocabulary() {
  whisper::Vocabulary vocabulary;
  check(whisper::Vocabulary::is_special_token("<|startoftranscript|>"),
        "special tokens are recognised");
  check(whisper::Vocabulary::is_timestamp_token("<|0.00|>"), "timestamp tokens are recognised");
  check(std::fabs(whisper::Vocabulary::timestamp_seconds("<|1.50|>") - 1.5) < 1e-9,
        "timestamp tokens decode to seconds");
  check(whisper::Vocabulary::timestamp_seconds("hello") < 0.0,
        "ordinary tokens are not timestamps");
  check_equal(vocabulary.size(), static_cast<size_t>(0), "an empty vocabulary has no tokens");
}

void test_context_tokens() {
  whisper::Vocabulary vocabulary;
  Error error;
  check(vocabulary.load(R"(["a","b","<|startofprev|>"])", error), "test vocabulary loads");
  check(whisper::context_tokens(vocabulary, {}, "").empty(), "no context adds no tokens");
  check_equal(whisper::context_tokens(vocabulary, {"b"}, "a"), std::vector<size_t>{2, 1, 0},
              "context is startofprev, hotwords, then the prompt");
  const auto clipped = whisper::context_tokens(vocabulary, {}, std::string(300, 'a') + "b");
  check_equal(clipped.size(), size_t{224}, "context keeps 223 tokens after startofprev");
  check(clipped.front() == 2 && clipped.back() == 1, "the newest context tokens are kept");
}

void test_cli_parsing() {
  kotoba::cli::Arguments arguments;
  kotoba::Error error;

  std::vector<std::string> storage = {
      "kotoba-cli", "serve", "--model", "/models/kotoba", "--compute-type=int8",
      "--beam-size", "3", "--language", "ja", "--format", "jsonl", "--source", "stdin",
      "--sample-format", "f32le", "--stats-interval-ms", "500"};
  std::vector<char*> argv;
  for (auto& item : storage) {
    argv.push_back(const_cast<char*>(item.c_str()));
  }
  bool parsed =
      kotoba::cli::parse(static_cast<int>(argv.size()), argv.data(), arguments, error);
  check(parsed, "documented options parse");
  check_equal(arguments.command, std::string("serve"), "command is captured");
  check_equal(arguments.model, std::string("/models/kotoba"), "--model value");
  check_equal(arguments.compute_type, std::string("int8"), "--compute-type=value form");
  check_equal(arguments.beam_size, static_cast<size_t>(3), "--beam-size value");
  check(arguments.format == kotoba::cli::OutputFormat::Jsonl, "--format jsonl");
  check(arguments.source == kotoba::cli::SourceMode::Stdin, "--source stdin");
  check_equal(arguments.stats_interval_ms, 500u, "--stats-interval-ms value");

  kotoba::cli::Arguments rejected;
  std::vector<std::string> unknown_storage = {"kotoba-cli", "serve", "--nonsense", "1"};
  std::vector<char*> unknown_argv;
  for (auto& item : unknown_storage) {
    unknown_argv.push_back(const_cast<char*>(item.c_str()));
  }
  check(!kotoba::cli::parse(static_cast<int>(unknown_argv.size()), unknown_argv.data(),
                            rejected, error),
        "unknown options are rejected");
  check_equal(error.code, std::string("invalid_arguments"), "unknown option error code");

  kotoba::cli::Arguments out_of_range;
  std::vector<std::string> range_storage = {"kotoba-cli", "serve", "--beam-size", "99"};
  std::vector<char*> range_argv;
  for (auto& item : range_storage) {
    range_argv.push_back(const_cast<char*>(item.c_str()));
  }
  check(!kotoba::cli::parse(static_cast<int>(range_argv.size()), range_argv.data(),
                            out_of_range, error),
        "out-of-range values are rejected");

  kotoba::cli::Arguments no_command;
  std::vector<std::string> empty_storage = {"kotoba-cli"};
  std::vector<char*> empty_argv;
  for (auto& item : empty_storage) {
    empty_argv.push_back(const_cast<char*>(item.c_str()));
  }
  check(!kotoba::cli::parse(static_cast<int>(empty_argv.size()), empty_argv.data(),
                            no_command, error),
        "a missing command is rejected");

  // Byte-exact: the host and CLI contract fixtures compare this frame verbatim,
  // so key order is part of the contract rather than an implementation detail.
  check(kotoba::cli::version_json("0.1.0")
            == "{\"protocol\":1,\"version\":\"0.1.0\",\"engine\":\"ctranslate2\"}",
        "version JSON matches the contracted frame exactly");
}

void test_protocol_lifecycle() {
  // EventWriter frames every event on its own line and increments seq.
  std::FILE* file = std::tmpfile();
  check(file != nullptr, "temporary stream opens");
  if (file == nullptr) {
    return;
  }
  protocol::EventWriter writer(file);
  writer.set_session("session-test");
  auto ready = writer.draft(protocol::EventKind::Ready);
  ready.str("model", "kotoba-whisper-v2.1");
  check(writer.write(ready), "ready event is written");
  auto stopped = writer.draft(protocol::EventKind::Stopped);
  stopped.str("reason", "eof");
  check(writer.write(stopped), "stopped event is written");
  std::fflush(file);
  std::rewind(file);
  std::string payload;
  char buffer[512];
  size_t read = 0;
  while ((read = std::fread(buffer, 1, sizeof(buffer), file)) > 0) {
    payload.append(buffer, read);
  }
  std::fclose(file);

  protocol::JsonLineParser parser;
  auto lines = parser.feed(payload.data(), payload.size());
  check_equal(lines.size(), static_cast<size_t>(2), "two complete NDJSON frames");
  if (lines.size() == 2) {
    check(lines[0].find("\"kind\":\"ready\"") != std::string::npos, "first frame is ready");
    check(lines[0].find("\"seq\":1") != std::string::npos,
          "the first event is sequence 1");
    check(lines[1].find("\"seq\":2") != std::string::npos, "sequence increments");
    check(lines[0].find("\"session\":\"session-test\"") != std::string::npos,
          "session id is echoed");
  }

  // Fragmented input is reassembled and oversized frames are reported.
  protocol::JsonLineParser fragmented;
  std::string first = "{\"protocol\":1}\n{\"proto";
  auto partial = fragmented.feed(first.data(), first.size());
  check_equal(partial.size(), static_cast<size_t>(1), "a partial line stays buffered");
  std::string rest = "col\":1}\n";
  auto remainder = fragmented.feed(rest.data(), rest.size());
  check_equal(remainder.size(), static_cast<size_t>(1), "the buffered line completes");

  protocol::JsonLineParser overflow;
  std::string huge(protocol::kMaxFrameBytes + 1024, 'x');
  overflow.feed(huge.data(), huge.size());
  check(overflow.overflowed(), "oversized frames are rejected");
}

void test_command_parsing() {
  protocol::CommandReader reader;
  protocol::ControlCommand command;
  std::string message;
  check(reader.parse("{\"cmd\":\"pause\",\"id\":\"7\"}", command, message),
        "a valid control command parses");
  check_equal(command.command, std::string("pause"), "control command name");
  check_equal(command.id, std::string("7"), "control command id");
  check(!reader.parse("not json", command, message),
        "malformed control input is rejected");
  check(!message.empty(), "malformed control input reports a message");
}

}  // namespace

int main() {
  test_error_codes();
  test_sha256();
  test_text_helpers();
  test_json_encoding();
  test_wav_decoding();
  test_resampler();
  test_vad_and_segmenter();
  test_vad_small_buffers();
  test_mel_spectrogram();
  test_vocabulary();
  test_context_tokens();
  test_cli_parsing();
  test_protocol_lifecycle();
  test_command_parsing();

  std::fprintf(stdout, "%d checks, %d failures\n", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
