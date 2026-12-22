#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "kotoba/error.hpp"

namespace kotoba::whisper {

// Whisper feature extractor constants (preprocessor_config.json).
constexpr uint32_t kSampleRate = 16000;
constexpr uint32_t kNFft = 400;
constexpr uint32_t kHopLength = 160;
constexpr uint32_t kNbMaxFrames = 3000;
constexpr uint32_t kChunkSamples = kNbMaxFrames * kHopLength;  // 480000 = 30 s

// Computes the log-mel spectrogram in exactly the layout CTranslate2 expects:
// `n_mels` rows of `kNbMaxFrames` frames, mel-major. Audio longer than 30 s is
// truncated, shorter audio is zero padded.
bool log_mel_spectrogram(const float* samples, size_t count, uint32_t n_mels,
                         std::vector<float>& features, Error& error);

// Byte-level BPE vocabulary used for prompt construction and text decoding.
class Vocabulary {
 public:
  // `vocabulary.json` is the CTranslate2 vocabulary: a JSON array where the
  // index of each element is its token id.
  bool load(const std::string& json, Error& error);

  bool load_file(const std::string& path, Error& error);

  size_t size() const { return tokens_.size(); }

  bool contains(const std::string& token) const;

  // Returns SIZE_MAX when the token is unknown.
  size_t token_to_id(const std::string& token) const;

  const std::string& id_to_token(size_t id) const;

  // Decodes ids into UTF-8 text, skipping control/special tokens. When
  // `until_timestamp` is set, decoding stops at the first timestamp token.
  std::string decode(const std::vector<size_t>& ids, bool stop_at_timestamp = false) const;

  // Encodes text with a greedy longest-match over the byte-level alphabet.
  // This is an approximation of BPE merging used only for prompts/hotwords.
  std::vector<size_t> encode(const std::string& text) const;

  static bool is_timestamp_token(const std::string& token);

  // Parses `<|1234|>` style timestamp tokens into seconds; -1 when not one.
  static double timestamp_seconds(const std::string& token);

  static bool is_special_token(const std::string& token);

 private:
  std::vector<std::string> tokens_;
  std::vector<size_t> slots_;  // open addressing table over token hashes
  uint64_t salt_ = 0xcbf29ce484222325ull;
};

// The "previous text" section that precedes <|startoftranscript|>: hotwords,
// then the initial prompt, keeping the last 223 tokens. Empty when there is no
// context or the vocabulary has no <|startofprev|> token.
std::vector<size_t> context_tokens(const Vocabulary& vocabulary,
                                   const std::vector<std::string>& hotwords,
                                   const std::string& initial_prompt);

}  // namespace kotoba::whisper
