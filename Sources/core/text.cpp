#include "kotoba/text.hpp"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>

namespace kotoba {
namespace {

const char* kBase64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

size_t sequence_length(unsigned char lead) {
  if (lead < 0x80) return 1;
  if ((lead & 0xE0) == 0xC0) return 2;
  if ((lead & 0xF0) == 0xE0) return 3;
  if ((lead & 0xF8) == 0xF0) return 4;
  return 0;
}

}  // namespace

bool utf8_valid(const std::string& text) {
  size_t i = 0;
  while (i < text.size()) {
    unsigned char lead = static_cast<unsigned char>(text[i]);
    size_t length = sequence_length(lead);
    if (length == 0 || i + length > text.size()) {
      return false;
    }
    uint32_t codepoint = 0;
    if (length == 1) {
      codepoint = lead;
    } else {
      codepoint = lead & (0xFF >> (length + 1));
      for (size_t k = 1; k < length; ++k) {
        unsigned char continuation = static_cast<unsigned char>(text[i + k]);
        if ((continuation & 0xC0) != 0x80) {
          return false;
        }
        codepoint = (codepoint << 6) | (continuation & 0x3F);
      }
      static const uint32_t minimum[5] = {0, 0, 0x80, 0x800, 0x10000};
      if (codepoint < minimum[length]) {
        return false;  // overlong
      }
      if (codepoint > 0x10FFFF) {
        return false;
      }
      if (codepoint >= 0xD800 && codepoint <= 0xDFFF) {
        return false;  // surrogate half
      }
    }
    i += length;
  }
  return true;
}

std::string utf8_sanitize(const std::string& text) {
  std::string out;
  out.reserve(text.size());
  size_t i = 0;
  while (i < text.size()) {
    unsigned char lead = static_cast<unsigned char>(text[i]);
    size_t length = sequence_length(lead);
    bool ok = length != 0 && i + length <= text.size();
    if (ok && length > 1) {
      for (size_t k = 1; k < length; ++k) {
        if ((static_cast<unsigned char>(text[i + k]) & 0xC0) != 0x80) {
          ok = false;
          break;
        }
      }
    }
    if (ok) {
      std::string piece = text.substr(i, length);
      if (utf8_valid(piece)) {
        out += piece;
        i += length;
        continue;
      }
    }
    out += "\xEF\xBF\xBD";  // U+FFFD
    i += 1;
  }
  return out;
}

std::string trim(const std::string& text) {
  size_t begin = 0;
  size_t end = text.size();
  while (begin < end && std::isspace(static_cast<unsigned char>(text[begin]))) ++begin;
  while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) --end;
  return text.substr(begin, end - begin);
}

bool starts_with(const std::string& text, const std::string& prefix) {
  return text.size() >= prefix.size() && text.compare(0, prefix.size(), prefix) == 0;
}

std::string to_lower(std::string text) {
  for (char& c : text) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return text;
}

std::vector<std::string> split(const std::string& text, char separator) {
  std::vector<std::string> parts;
  std::string current;
  for (char c : text) {
    if (c == separator) {
      parts.push_back(current);
      current.clear();
    } else {
      current.push_back(c);
    }
  }
  parts.push_back(current);
  return parts;
}

std::string isoTimestamp() {
  std::time_t now = std::time(nullptr);
  std::tm local{};
#if defined(_WIN32)
  localtime_s(&local, &now);
#else
  localtime_r(&now, &local);
#endif
  char buffer[64];
  std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%S%z", &local);
  std::string stamp(buffer);
  // Normalize +0900 to +09:00 as required by the v1 envelope.
  if (stamp.size() >= 5) {
    std::string offset = stamp.substr(stamp.size() - 5);
    if ((offset[0] == '+' || offset[0] == '-') &&
        std::isdigit(static_cast<unsigned char>(offset[1]))) {
      stamp = stamp.substr(0, stamp.size() - 5) + offset.substr(0, 3) + ":" +
              offset.substr(3);
    }
  }
  return stamp;
}

std::string formatSrtTime(uint64_t milliseconds) {
  uint64_t hours = milliseconds / 3600000;
  uint64_t minutes = (milliseconds / 60000) % 60;
  uint64_t seconds = (milliseconds / 1000) % 60;
  uint64_t millis = milliseconds % 1000;
  char buffer[32];
  std::snprintf(buffer, sizeof(buffer), "%02llu:%02llu:%02llu,%03llu",
                static_cast<unsigned long long>(hours),
                static_cast<unsigned long long>(minutes),
                static_cast<unsigned long long>(seconds),
                static_cast<unsigned long long>(millis));
  return buffer;
}

std::string formatVttTime(uint64_t milliseconds) {
  uint64_t hours = milliseconds / 3600000;
  uint64_t minutes = (milliseconds / 60000) % 60;
  uint64_t seconds = (milliseconds / 1000) % 60;
  uint64_t millis = milliseconds % 1000;
  char buffer[32];
  std::snprintf(buffer, sizeof(buffer), "%02llu:%02llu:%02llu.%03llu",
                static_cast<unsigned long long>(hours),
                static_cast<unsigned long long>(minutes),
                static_cast<unsigned long long>(seconds),
                static_cast<unsigned long long>(millis));
  return buffer;
}

std::string base64_encode(const std::string& bytes) {
  std::string out;
  size_t i = 0;
  while (i + 2 < bytes.size()) {
    uint32_t chunk = (static_cast<unsigned char>(bytes[i]) << 16) |
                     (static_cast<unsigned char>(bytes[i + 1]) << 8) |
                     static_cast<unsigned char>(bytes[i + 2]);
    out.push_back(kBase64[(chunk >> 18) & 0x3F]);
    out.push_back(kBase64[(chunk >> 12) & 0x3F]);
    out.push_back(kBase64[(chunk >> 6) & 0x3F]);
    out.push_back(kBase64[chunk & 0x3F]);
    i += 3;
  }
  size_t remaining = bytes.size() - i;
  if (remaining == 1) {
    uint32_t chunk = static_cast<unsigned char>(bytes[i]) << 16;
    out.push_back(kBase64[(chunk >> 18) & 0x3F]);
    out.push_back(kBase64[(chunk >> 12) & 0x3F]);
    out += "==";
  } else if (remaining == 2) {
    uint32_t chunk = (static_cast<unsigned char>(bytes[i]) << 16) |
                     (static_cast<unsigned char>(bytes[i + 1]) << 8);
    out.push_back(kBase64[(chunk >> 18) & 0x3F]);
    out.push_back(kBase64[(chunk >> 12) & 0x3F]);
    out.push_back(kBase64[(chunk >> 6) & 0x3F]);
    out.push_back('=');
  }
  return out;
}

bool parse_double(const std::string& text, double& value) {
  if (text.empty()) {
    return false;
  }
  char* end = nullptr;
  double parsed = std::strtod(text.c_str(), &end);
  if (end == nullptr || *end != '\0' || !std::isfinite(parsed)) {
    return false;
  }
  value = parsed;
  return true;
}

bool parse_integer(const std::string& text, long long& value) {
  if (text.empty()) {
    return false;
  }
  char* end = nullptr;
  long long parsed = std::strtoll(text.c_str(), &end, 10);
  if (end == nullptr || *end != '\0') {
    return false;
  }
  value = parsed;
  return true;
}

}  // namespace kotoba
