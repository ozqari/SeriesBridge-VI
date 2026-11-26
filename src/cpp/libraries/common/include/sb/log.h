#pragma once
// Minimal structured logger. The sink is explicit and replaceable
// (tests capture it); the default writes to stderr. Thread-safe.

#include <functional>
#include <mutex>
#include <string>

namespace sb {

enum class LogLevel { Debug, Info, Warning, Error };

const char* to_string(LogLevel level);

class Logger {
 public:
  using Sink = std::function<void(LogLevel, const std::string&)>;

  Logger();
  void set_sink(Sink sink);
  void log(LogLevel level, const std::string& message);
  void debug(const std::string& message);
  void info(const std::string& message);
  void warning(const std::string& message);
  void error(const std::string& message);

 private:
  std::mutex mutex_;
  Sink sink_;
};

}  // namespace sb
