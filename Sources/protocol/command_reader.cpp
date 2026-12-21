#include "kotoba/protocol.hpp"

#include <cstdio>
#include <istream>
#include <string>

#include <json/json.h>

#include "kotoba/text.hpp"

namespace kotoba::protocol {
namespace {

constexpr size_t kMaxLineBytes = 64 * 1024;

}  // namespace

bool CommandReader::next_line(std::string& line) {
  line.clear();
  int c = 0;
  bool any = false;
  while ((c = std::fgetc(stdin)) != EOF) {
    any = true;
    if (c == '\n') {
      break;
    }
    if (c == '\r') {
      continue;
    }
    if (line.size() >= kMaxLineBytes) {
      // Discard the remainder of an over-long control line instead of growing.
      while ((c = std::fgetc(stdin)) != EOF && c != '\n') {
      }
      return false;
    }
    line.push_back(static_cast<char>(c));
  }
  return any;
}

bool CommandReader::parse(const std::string& line, ControlCommand& command,
                         std::string& error_message) {
  if (line.empty()) {
    error_message = "empty control message";
    return false;
  }
  Json::CharReaderBuilder builder;
  builder["collectComments"] = false;
  builder["failIfExtra"] = true;
  Json::CharReader* reader = builder.newCharReader();
  Json::Value root;
  std::string failures;
  bool ok = reader->parse(line.data(), line.data() + line.size(), &root, &failures);
  delete reader;
  if (!ok) {
    error_message = "control message is not valid JSON: " + trim(failures);
    return false;
  }
  if (!root.isObject()) {
    error_message = "control message must be a JSON object";
    return false;
  }
  const Json::Value& id = root["id"];
  command.id = id.isString() ? id.asString() : std::string();
  const Json::Value& name = root["cmd"].isNull() ? root["command"] : root["cmd"];
  if (!name.isString() || name.asString().empty()) {
    error_message = "control message is missing the 'cmd' field";
    return false;
  }
  command.command = name.asString();
  command.json = line;
  return true;
}

std::vector<std::string> JsonLineParser::feed(const char* bytes, size_t size) {
  std::vector<std::string> lines;
  if (bytes == nullptr || size == 0) {
    return lines;
  }
  residual_.append(bytes, size);
  size_t start = 0;
  for (;;) {
    size_t newline = residual_.find('\n', start);
    if (newline == std::string::npos) {
      break;
    }
    std::string line = residual_.substr(start, newline - start);
    start = newline + 1;
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    if (!line.empty()) {
      lines.push_back(std::move(line));
    }
  }
  residual_.erase(0, start);
  if (residual_.size() > kMaxFrameBytes) {
    overflowed_ = true;
    residual_.clear();
  }
  return lines;
}

std::string JsonLineParser::flush() {
  std::string pending;
  pending.swap(residual_);
  return pending;
}

}  // namespace kotoba::protocol
