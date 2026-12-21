#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace kotoba {

// Strict UTF-8 validation (rejects overlong forms, surrogates and > U+10FFFF).
bool utf8_valid(const std::string& text);

// Replaces invalid sequences with U+FFFD; output is always valid UTF-8.
std::string utf8_sanitize(const std::string& text);

// Trims ASCII whitespace.
std::string trim(const std::string& text);

bool starts_with(const std::string& text, const std::string& prefix);

std::string to_lower(std::string text);

std::vector<std::string> split(const std::string& text, char separator);

// ISO-8601 local timestamp with numeric offset, e.g. 2026-12-21T17:00:00+09:00.
std::string isoTimestamp();

// Milliseconds to SRT/VTT timestamps.
std::string formatSrtTime(uint64_t milliseconds);
std::string formatVttTime(uint64_t milliseconds);

// Base64 (standard alphabet, padded).
std::string base64_encode(const std::string& bytes);

// Parses a decimal number with strict trailing-character validation.
bool parse_double(const std::string& text, double& value);
bool parse_integer(const std::string& text, long long& value);

}  // namespace kotoba
