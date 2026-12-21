#include "kotoba/protocol.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "kotoba/text.hpp"

namespace kotoba::protocol {
namespace {

void append_escaped(std::string& out, const std::string& value) {
  out.push_back('"');
  for (unsigned char c : value) {
    switch (c) {
      case '"':
        out += "\\\"";
        break;
      case '\\':
        out += "\\\\";
        break;
      case '\b':
        out += "\\b";
        break;
      case '\f':
        out += "\\f";
        break;
      case '\n':
        out += "\\n";
        break;
      case '\r':
        out += "\\r";
        break;
      case '\t':
        out += "\\t";
        break;
      default:
        if (c < 0x20) {
          char buffer[8];
          std::snprintf(buffer, sizeof(buffer), "\\u%04x", c);
          out += buffer;
        } else {
          out.push_back(static_cast<char>(c));
        }
    }
  }
  out.push_back('"');
}

std::string format_real(double value, int precision) {
  if (!std::isfinite(value)) {
    return "null";
  }
  char buffer[64];
  std::snprintf(buffer, sizeof(buffer), "%.*f", precision, value);
  std::string text(buffer);
  // Trim trailing zeros but keep at least one decimal digit for readability.
  if (text.find('.') != std::string::npos) {
    while (text.size() > 1 && text.back() == '0') {
      text.pop_back();
    }
    if (!text.empty() && text.back() == '.') {
      text.pop_back();
    }
  }
  return text;
}

}  // namespace

std::string json_string(const std::string& value) {
  std::string out;
  append_escaped(out, utf8_sanitize(value));
  return out;
}

void EventDraft::separator() {
  if (!body_.empty()) {
    body_.push_back(',');
  }
}

EventDraft& EventDraft::str(const std::string& key, const std::string& value) {
  separator();
  append_escaped(body_, key);
  body_.push_back(':');
  append_escaped(body_, utf8_sanitize(value));
  return *this;
}

EventDraft& EventDraft::integer(const std::string& key, long long value) {
  separator();
  append_escaped(body_, key);
  body_.push_back(':');
  body_ += std::to_string(value);
  return *this;
}

EventDraft& EventDraft::real(const std::string& key, double value, int precision) {
  separator();
  append_escaped(body_, key);
  body_.push_back(':');
  body_ += format_real(value, precision);
  return *this;
}

EventDraft& EventDraft::boolean(const std::string& key, bool value) {
  separator();
  append_escaped(body_, key);
  body_.push_back(':');
  body_ += value ? "true" : "false";
  return *this;
}

EventDraft& EventDraft::null(const std::string& key) {
  separator();
  append_escaped(body_, key);
  body_ += ":null";
  return *this;
}

EventDraft& EventDraft::raw(const std::string& key, const std::string& json) {
  separator();
  append_escaped(body_, key);
  body_.push_back(':');
  body_ += json;
  return *this;
}

EventDraft& EventDraft::array(const std::string& key, const std::vector<std::string>& items) {
  separator();
  append_escaped(body_, key);
  body_ += ":[";
  for (size_t i = 0; i < items.size(); ++i) {
    if (i > 0) {
      body_.push_back(',');
    }
    body_ += items[i];
  }
  body_.push_back(']');
  return *this;
}

std::string kind_name(EventKind kind) {
  switch (kind) {
    case EventKind::Ready:
      return "ready";
    case EventKind::Status:
      return "status";
    case EventKind::Speech:
      return "speech";
    case EventKind::Partial:
      return "partial";
    case EventKind::Final:
      return "final";
    case EventKind::Stats:
      return "stats";
    case EventKind::Warning:
      return "warning";
    case EventKind::Error:
      return "error";
    case EventKind::Stopped:
      return "stopped";
  }
  return "status";
}

std::optional<EventKind> kind_from_name(const std::string& text) {
  static const std::pair<const char*, EventKind> table[] = {
      {"ready", EventKind::Ready},     {"status", EventKind::Status},
      {"speech", EventKind::Speech},   {"partial", EventKind::Partial},
      {"final", EventKind::Final},     {"stats", EventKind::Stats},
      {"warning", EventKind::Warning}, {"error", EventKind::Error},
      {"stopped", EventKind::Stopped}};
  for (const auto& entry : table) {
    if (text == entry.first) {
      return entry.second;
    }
  }
  return std::nullopt;
}

EventWriter::EventWriter(std::FILE* out) : out_(out == nullptr ? stdout : out) {}

void EventWriter::set_session(const std::string& session) { session_ = session; }

EventDraft EventWriter::draft(EventKind kind) {
  EventDraft draft;
  draft.integer("protocol", kProtocolVersion);
  draft.str("kind", kind_name(kind));
  {
    std::lock_guard<std::mutex> guard(mutex_);
    draft.integer("seq", static_cast<long long>(++seq_));
  }
  draft.str("session", session_);
  draft.str("timestamp", isoTimestamp());
  return draft;
}

bool EventWriter::write(const EventDraft& draft) {
  std::string line;
  line.reserve(draft.body().size() + 4);
  line.push_back('{');
  line += draft.body();
  line.push_back('}');
  if (line.size() > kMaxFrameBytes) {
    return false;
  }
  line.push_back('\n');
  std::lock_guard<std::mutex> guard(mutex_);
  size_t written = std::fwrite(line.data(), 1, line.size(), out_);
  std::fflush(out_);
  return written == line.size();
}

}  // namespace kotoba::protocol
