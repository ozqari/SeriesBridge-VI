// Logger implementation. Default sink: stderr, one line per record.
// No timestamps here; callers prefix their own session clock if needed.

#include "sb/log.h"

#include <cstdio>
#include <utility>

namespace sb {

namespace {
void default_sink(LogLevel level, const std::string& message) {
  std::fprintf(stderr, "[%s] %s\n", to_string(level), message.c_str());
}
}  // namespace

const char* to_string(LogLevel level) {
  switch (level) {
    case LogLevel::Debug:
      return "debug";
    case LogLevel::Info:
      return "info";
    case LogLevel::Warning:
      return "warning";
    case LogLevel::Error:
      return "error";
  }
  return "unknown";
}

Logger::Logger() : sink_(default_sink) {}

void Logger::set_sink(Sink sink) {
  std::lock_guard<std::mutex> lock(mutex_);
  sink_ = sink ? std::move(sink) : Sink(default_sink);
}

void Logger::log(LogLevel level, const std::string& message) {
  std::lock_guard<std::mutex> lock(mutex_);
  sink_(level, message);
}

void Logger::debug(const std::string& message) { log(LogLevel::Debug, message); }
void Logger::info(const std::string& message) { log(LogLevel::Info, message); }
void Logger::warning(const std::string& message) { log(LogLevel::Warning, message); }
void Logger::error(const std::string& message) { log(LogLevel::Error, message); }

}  // namespace sb
