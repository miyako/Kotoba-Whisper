#include "kotoba/whisper.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sstream>

#include <json/json.h>

namespace kotoba::whisper {
namespace {

constexpr size_t kNoId = static_cast<size_t>(-1);

// GPT-2 byte-level alphabet: byte value -> unicode code point. The printable
// ranges map to themselves; the remaining 68 byte values map to U+0100.. in
// ascending byte order.
const std::array<uint32_t, 256>& byte_to_codepoint() {
  static const std::array<uint32_t, 256> table = [] {
    std::array<uint32_t, 256> result{};
    std::array<bool, 256> used{};
    std::vector<uint32_t> bytes;
    std::vector<uint32_t> codepoints;
    auto push = [&](uint32_t byte) {
      used[byte] = true;
      bytes.push_back(byte);
      codepoints.push_back(byte);
    };
    for (uint32_t b = '!'; b <= '~'; ++b) {
      push(b);
    }
    for (uint32_t b = 0xA1; b <= 0xAC; ++b) {
      push(b);
    }
    for (uint32_t b = 0xAE; b <= 0xFF; ++b) {
      push(b);
    }
    uint32_t extra = 0;
    for (uint32_t b = 0; b < 256; ++b) {
      if (used[b]) {
        continue;
      }
      used[b] = true;
      bytes.push_back(b);
      codepoints.push_back(256 + extra);
      ++extra;
    }
    for (size_t index = 0; index < bytes.size(); ++index) {
      result[bytes[index]] = codepoints[index];
    }
    return result;
  }();
  return table;
}

void append_utf8(std::string& out, uint32_t codepoint) {
  if (codepoint < 0x80) {
    out.push_back(static_cast<char>(codepoint));
  } else if (codepoint < 0x800) {
    out.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
    out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
  } else if (codepoint < 0x10000) {
    out.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
    out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
  } else {
    out.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
    out.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
  }
}

// Splits a UTF-8 string into code points; invalid bytes are returned as 0xFFFD.
std::vector<uint32_t> codepoints(const std::string& text) {
  std::vector<uint32_t> result;
  result.reserve(text.size());
  size_t i = 0;
  while (i < text.size()) {
    unsigned char lead = static_cast<unsigned char>(text[i]);
    size_t length = 1;
    uint32_t value = lead;
    if ((lead & 0xE0) == 0xC0) {
      length = 2;
      value = lead & 0x1F;
    } else if ((lead & 0xF0) == 0xE0) {
      length = 3;
      value = lead & 0x0F;
    } else if ((lead & 0xF8) == 0xF0) {
      length = 4;
      value = lead & 0x07;
    } else if (lead >= 0x80) {
      result.push_back(0xFFFD);
      ++i;
      continue;
    }
    if (i + length > text.size()) {
      result.push_back(0xFFFD);
      break;
    }
    bool ok = true;
    for (size_t k = 1; k < length; ++k) {
      unsigned char continuation = static_cast<unsigned char>(text[i + k]);
      if ((continuation & 0xC0) != 0x80) {
        ok = false;
        break;
      }
      value = (value << 6) | (continuation & 0x3F);
    }
    result.push_back(ok ? value : 0xFFFD);
    i += ok ? length : 1;
  }
  return result;
}

std::string mapped_suffix(const std::string& text) {
  // Trim ASCII spaces the way Whisper's tokenizer expects them (they are part
  // of the byte-level alphabet as U+0120, so no special handling is required).
  return text;
}

}  // namespace

bool Vocabulary::load(const std::string& json, Error& error) {
  Json::CharReaderBuilder builder;
  builder["collectComments"] = false;
  builder["failIfExtra"] = true;
  Json::CharReader* reader = builder.newCharReader();
  Json::Value root;
  std::string failures;
  bool ok = reader->parse(json.data(), json.data() + json.size(), &root, &failures);
  delete reader;
  if (!ok) {
    error = {ErrorCategory::Model, "malformed_manifest", "vocabulary.json is not valid JSON",
             true, failures};
    return false;
  }
  if (!root.isArray() || root.empty()) {
    error = {ErrorCategory::Model, "malformed_manifest",
             "vocabulary.json must be a nonempty JSON array", true, std::string()};
    return false;
  }
  tokens_.clear();
  tokens_.reserve(root.size());
  for (const auto& entry : root) {
    if (!entry.isString()) {
      error = {ErrorCategory::Model, "malformed_manifest",
               "vocabulary.json entries must be strings", true, std::string()};
      return false;
    }
    tokens_.push_back(entry.asString());
  }

  size_t capacity = 1;
  while (capacity < tokens_.size() * 2) {
    capacity <<= 1;
  }
  slots_.assign(capacity, kNoId);
  const size_t mask = capacity - 1;
  for (size_t id = 0; id < tokens_.size(); ++id) {
    uint64_t hash = salt_;
    for (unsigned char c : tokens_[id]) {
      hash ^= c;
      hash *= 0x100000001b3ull;
    }
    size_t slot = static_cast<size_t>(hash & mask);
    while (slots_[slot] != kNoId) {
      slot = (slot + 1) & mask;
    }
    slots_[slot] = id;
  }
  return true;
}

bool Vocabulary::load_file(const std::string& path, Error& error) {
  std::ifstream stream(path, std::ios::binary);
  if (!stream) {
    error = {ErrorCategory::Model, "model_missing", "vocabulary.json could not be read", true,
             path};
    return false;
  }
  std::string text((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
  return load(text, error);
}

bool Vocabulary::contains(const std::string& token) const { return token_to_id(token) != kNoId; }

size_t Vocabulary::token_to_id(const std::string& token) const {
  if (slots_.empty()) {
    return kNoId;
  }
  const size_t mask = slots_.size() - 1;
  uint64_t hash = salt_;
  for (unsigned char c : token) {
    hash ^= c;
    hash *= 0x100000001b3ull;
  }
  size_t slot = static_cast<size_t>(hash & mask);
  size_t probe = 0;
  while (slots_[slot] != kNoId) {
    if (tokens_[slots_[slot]] == token) {
      return slots_[slot];
    }
    slot = (slot + 1) & mask;
    if (++probe > slots_.size()) {
      break;
    }
  }
  return kNoId;
}

const std::string& Vocabulary::id_to_token(size_t id) const {
  static const std::string empty;
  if (id >= tokens_.size()) {
    return empty;
  }
  return tokens_[id];
}

bool Vocabulary::is_timestamp_token(const std::string& token) {
  if (token.size() < 6 || token[0] != '<' || token[1] != '|') {
    return false;
  }
  if (token[token.size() - 1] != '>' || token[token.size() - 2] != '|') {
    return false;
  }
  return token.find('.') != std::string::npos;
}

double Vocabulary::timestamp_seconds(const std::string& token) {
  if (!is_timestamp_token(token)) {
    return -1.0;
  }
  std::string inner = token.substr(2, token.size() - 4);
  try {
    return std::stod(inner);
  } catch (...) {
    return -1.0;
  }
}

bool Vocabulary::is_special_token(const std::string& token) {
  return token.size() >= 4 && token[0] == '<' && token[1] == '|' &&
         token[token.size() - 1] == '>' && token[token.size() - 2] == '|';
}

std::string Vocabulary::decode(const std::vector<size_t>& ids, bool stop_at_timestamp) const {
  const auto& table = byte_to_codepoint();
  std::array<int32_t, 0x200> inverse;
  inverse.fill(-1);
  for (size_t byte = 0; byte < table.size(); ++byte) {
    uint32_t codepoint = table[byte];
    if (codepoint < inverse.size()) {
      inverse[codepoint] = static_cast<int32_t>(byte);
    }
  }

  std::string text;
  for (size_t id : ids) {
    if (id >= tokens_.size()) {
      continue;
    }
    const std::string& token = tokens_[id];
    if (is_timestamp_token(token)) {
      if (stop_at_timestamp) {
        break;
      }
      continue;
    }
    if (is_special_token(token)) {
      continue;
    }
    for (uint32_t codepoint : codepoints(mapped_suffix(token))) {
      if (codepoint < inverse.size() && inverse[codepoint] >= 0) {
        text.push_back(static_cast<char>(inverse[codepoint]));
      } else {
        append_utf8(text, codepoint);
      }
    }
  }
  return text;
}

std::vector<size_t> Vocabulary::encode(const std::string& text) const {
  std::vector<size_t> ids;
  if (text.empty() || tokens_.empty()) {
    return ids;
  }
  const auto& table = byte_to_codepoint();
  std::string mapped;
  mapped.reserve(text.size());
  for (unsigned char byte : text) {
    append_utf8(mapped, table[byte]);
  }
  size_t index = 0;
  while (index < mapped.size()) {
    size_t best_length = 0;
    size_t best_id = kNoId;
    size_t limit = std::min<size_t>(mapped.size() - index, 32);
    for (size_t length = limit; length >= 1; --length) {
      size_t id = token_to_id(mapped.substr(index, length));
      if (id != kNoId) {
        best_length = length;
        best_id = id;
        break;
      }
    }
    if (best_id == kNoId) {
      // Fall back to a single code point so encoding always makes progress.
      size_t length = 1;
      unsigned char lead = static_cast<unsigned char>(mapped[index]);
      if ((lead & 0xE0) == 0xC0) length = 2;
      else if ((lead & 0xF0) == 0xE0) length = 3;
      else if ((lead & 0xF8) == 0xF0) length = 4;
      length = std::min(length, mapped.size() - index);
      index += length;
      continue;
    }
    ids.push_back(best_id);
    index += best_length;
  }
  return ids;
}

std::vector<size_t> context_tokens(const Vocabulary& vocabulary,
                                   const std::vector<std::string>& hotwords,
                                   const std::string& initial_prompt) {
  std::vector<size_t> ids;
  for (const auto& hotword : hotwords) {
    auto encoded = vocabulary.encode(hotword);
    ids.insert(ids.end(), encoded.begin(), encoded.end());
  }
  auto encoded = vocabulary.encode(initial_prompt);
  ids.insert(ids.end(), encoded.begin(), encoded.end());

  const size_t start_of_previous = vocabulary.token_to_id("<|startofprev|>");
  if (ids.empty() || start_of_previous == kNoId) {
    return {};
  }
  // Half of the 448 token decoder window stays available for the transcript.
  constexpr size_t kMaxContext = 223;
  if (ids.size() > kMaxContext) {
    ids.erase(ids.begin(), ids.end() - static_cast<std::ptrdiff_t>(kMaxContext));
  }
  ids.insert(ids.begin(), start_of_previous);
  return ids;
}

}  // namespace kotoba::whisper
