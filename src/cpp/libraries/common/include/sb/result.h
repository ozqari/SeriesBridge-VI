#pragma once
// Explicit outcome type. No exceptions cross module/IPC boundaries;
// every failure carries a message. Check `ok()` before using any value.
// Backed by std::optional so T needs no default constructor and may be
// move-only (e.g. GuestMemory, Pipe).

#include <optional>
#include <string>
#include <utility>

namespace sb {

class Status {
 public:
  static Status Ok() { return Status(true, {}); }
  static Status Fail(std::string message) { return Status(false, std::move(message)); }

  [[nodiscard]] bool ok() const { return ok_; }
  [[nodiscard]] const std::string& message() const { return message_; }
  explicit operator bool() const { return ok_; }

 private:
  Status(bool ok, std::string message) : ok_(ok), message_(std::move(message)) {}
  bool ok_;
  std::string message_;
};

template <typename T>
class ValueOr {
 public:
  static ValueOr<T> Of(T value) {
    ValueOr<T> out(Status::Ok());
    out.value_ = std::move(value);
    return out;
  }
  static ValueOr<T> Err(std::string message) {
    return ValueOr<T>(Status::Fail(std::move(message)));
  }

  [[nodiscard]] bool ok() const { return status_.ok(); }
  [[nodiscard]] const Status& status() const { return status_; }
  T& value() & { return *value_; }
  const T& value() const& { return *value_; }
  T value() && { return std::move(*value_); }
  T&& take() && { return std::move(*value_); }

 private:
  explicit ValueOr(Status status) : status_(std::move(status)) {}
  Status status_;
  std::optional<T> value_;
};

}  // namespace sb
