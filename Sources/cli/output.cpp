#include "kotoba/cli.hpp"

#include <cstdio>
#include <string>
#include <vector>

#include "kotoba/log.hpp"
#include "kotoba/protocol.hpp"
#include "kotoba/text.hpp"

namespace kotoba::cli {

std::string result_json_error(const Error& error) {
  return "{\"protocol\":1,\"ok\":false,\"error\":{\"code\":" +
         protocol::json_string(error.code) + ",\"message\":" +
         protocol::json_string(error.message) + ",\"fatal\":" +
         (error.fatal ? "true" : "false") + ",\"details\":" +
         (error.detail.has_value() ? protocol::json_string(*error.detail) : "null") + "}}";
}

int report_error(const Error& error, bool json_output) {
  Log::error(error.code + ": " + error.message +
             (error.detail.has_value() ? " (" + *error.detail + ")" : std::string()));
  if (json_output) {
    std::string line = result_json_error(error);
    std::fwrite(line.data(), 1, line.size(), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
  }
  return exit_code_for(error);
}

namespace {

std::string segment_json(const inference::Segment& segment, const std::string& language,
                         bool include_language) {
  std::string body;
  body += "\"id\":" + protocol::json_string(segment.id);
  body += ",\"t0\":" + std::to_string(segment.t0);
  body += ",\"t1\":" + std::to_string(segment.t1);
  body += ",\"text\":" + protocol::json_string(segment.text);
  if (include_language) {
    body += ",\"language\":" + protocol::json_string(language);
  }
  return "{" + body + "}";
}

}  // namespace

std::string render_transcript(const inference::Transcript& transcript, const Arguments& arguments,
                              const std::string& source_name, const std::string& version) {
  std::vector<std::string> segments;
  segments.reserve(transcript.segments.size());
  for (const auto& segment : transcript.segments) {
    segments.push_back(segment_json(segment, transcript.language, false));
  }

  switch (arguments.format) {
    case OutputFormat::Text: {
      std::string text;
      for (const auto& segment : transcript.segments) {
        text += segment.text;
        text += "\n";
      }
      return text;
    }
    case OutputFormat::Json: {
      std::string body;
      body += "\"protocol\":1";
      body += ",\"ok\":true";
      body += ",\"version\":" + protocol::json_string(version);
      body += ",\"model\":" + protocol::json_string(arguments.model_id);
      body += ",\"language\":" + protocol::json_string(transcript.language);
      body += ",\"source\":" + protocol::json_string(source_name);
      body += ",\"durationMs\":" +
              std::to_string(static_cast<long long>(transcript.duration_seconds * 1000.0));
      body += ",\"inferenceMs\":" +
              std::to_string(static_cast<long long>(transcript.inference_seconds * 1000.0));
      body += ",\"text\":" + protocol::json_string(transcript.text);
      body += ",\"segments\":[";
      for (size_t i = 0; i < segments.size(); ++i) {
        if (i > 0) {
          body += ",";
        }
        body += segments[i];
      }
      body += "]";
      return "{" + body + "}\n";
    }
    case OutputFormat::Jsonl: {
      std::string output;
      for (const auto& segment : segments) {
        std::string body;
        body += "\"protocol\":1";
        body += ",\"kind\":\"segment\"";
        body += ",\"model\":" + protocol::json_string(arguments.model_id);
        body += ",\"language\":" + protocol::json_string(transcript.language);
        body += ",\"segment\":" + segment;
        output += "{" + body + "}\n";
      }
      std::string body;
      body += "\"protocol\":1";
      body += ",\"kind\":\"summary\"";
      body += ",\"model\":" + protocol::json_string(arguments.model_id);
      body += ",\"language\":" + protocol::json_string(transcript.language);
      body += ",\"source\":" + protocol::json_string(source_name);
      body += ",\"segments\":" + std::to_string(transcript.segments.size());
      body += ",\"durationMs\":" +
              std::to_string(static_cast<long long>(transcript.duration_seconds * 1000.0));
      body += ",\"text\":" + protocol::json_string(transcript.text);
      output += "{" + body + "}\n";
      return output;
    }
    case OutputFormat::Srt: {
      std::string output;
      size_t index = 1;
      for (const auto& segment : transcript.segments) {
        output += std::to_string(index++) + "\n";
        output += formatSrtTime(segment.t0) + " --> " + formatSrtTime(segment.t1) + "\n";
        output += segment.text + "\n\n";
      }
      return output;
    }
    case OutputFormat::Vtt: {
      std::string output = "WEBVTT\n\n";
      for (const auto& segment : transcript.segments) {
        output += formatVttTime(segment.t0) + " --> " + formatVttTime(segment.t1) + "\n";
        output += segment.text + "\n\n";
      }
      return output;
    }
  }
  return std::string();
}

bool write_output(const std::string& path, const std::string& content, Error& error) {
  if (path.empty() || path == "-") {
    size_t written = std::fwrite(content.data(), 1, content.size(), stdout);
    std::fflush(stdout);
    if (written != content.size()) {
      error = {ErrorCategory::Output, "output_error", "Results could not be written to stdout",
               true, std::string()};
      return false;
    }
    return true;
  }
  std::FILE* file = nullptr;
#if defined(_WIN32)
  if (_wfopen_s(&file, std::filesystem::path(path).wstring().c_str(), L"wb") != 0) {
    file = nullptr;
  }
#else
  file = std::fopen(path.c_str(), "wb");
#endif
  if (file == nullptr) {
    error = {ErrorCategory::Output, "output_error", "Output file could not be opened", true,
             "path=" + path};
    return false;
  }
  size_t written = std::fwrite(content.data(), 1, content.size(), file);
  std::fclose(file);
  if (written != content.size()) {
    error = {ErrorCategory::Output, "output_error", "Output file could not be written", true,
             "path=" + path};
    return false;
  }
  return true;
}

}  // namespace kotoba::cli
