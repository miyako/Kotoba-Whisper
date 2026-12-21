#pragma once

#include <cstdint>
#include <cstdio>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "kotoba/error.hpp"

namespace kotoba::protocol {

constexpr int kProtocolVersion = 1;
constexpr size_t kMaxFrameBytes = 256 * 1024;

// Canonical v1 event vocabulary (DESIGN.md section 7.3). Field names are fixed.
enum class EventKind { Ready, Status, Speech, Partial, Final, Stats, Warning, Error, Stopped };

std::string kind_name(EventKind kind);

// Returns an empty string when `text` is not a v1 event kind.
std::optional<EventKind> kind_from_name(const std::string& text);

// Incrementally builds one protocol event. Fields keep insertion order so the
// emitted bytes are deterministic.
class EventDraft {
 public:
  EventDraft() = default;

  EventDraft& str(const std::string& key, const std::string& value);
  EventDraft& integer(const std::string& key, long long value);
  EventDraft& real(const std::string& key, double value, int precision = 3);
  EventDraft& boolean(const std::string& key, bool value);
  EventDraft& null(const std::string& key);
  // Inserts already serialized JSON (objects and arrays).
  EventDraft& raw(const std::string& key, const std::string& json);
  // Inserts an array whose items are already serialized JSON values.
  EventDraft& array(const std::string& key, const std::vector<std::string>& items);

  const std::string& body() const { return body_; }

 private:
  void separator();

  std::string body_;
};

// Escapes a UTF-8 string for a JSON value position.
std::string json_string(const std::string& value);

// Writes NDJSON events to stdout. Every event carries protocol, kind, seq,
// session and timestamp, and is flushed immediately (DESIGN.md 7.2).
class EventWriter {
 public:
  explicit EventWriter(std::FILE* out = stdout);

  void set_session(const std::string& session);
  const std::string& session() const { return session_; }

  // Builds an envelope with the next sequence number and the shared fields.
  EventDraft draft(EventKind kind);

  // Writes one event. Returns false when the event exceeded the maximum frame
  // size or could not be written to the stream.
  bool write(const EventDraft& draft);

  uint64_t seq() const { return seq_; }

 private:
  std::FILE* out_;
  std::mutex mutex_;
  std::string session_;
  uint64_t seq_ = 0;
};

// Control messages accepted on stdin (DESIGN.md section 6.5).
struct ControlCommand {
  std::string id;
  std::string command;  // start | stop | cancel | configure | ping
  std::string json;     // full request for command-specific fields
};

class CommandReader {
 public:
  // Reads one LF-terminated line. Returns false on EOF.
  bool next_line(std::string& line);

  // Parses one line into a control command. Malformed input never throws.
  bool parse(const std::string& line, ControlCommand& command, std::string& error_message);

 private:
  std::string residual_;
};

// Reassembles fragmented, possibly multiple-per-chunk stdout payloads into
// complete JSON lines. Rejects oversized frames instead of buffering forever.
class JsonLineParser {
 public:
  std::vector<std::string> feed(const char* bytes, size_t size);

  bool overflowed() const { return overflowed_; }

  std::string flush();

 private:
  std::string residual_;
  bool overflowed_ = false;
};

}  // namespace kotoba::protocol
