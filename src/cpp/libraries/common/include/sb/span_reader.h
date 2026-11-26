#pragma once
// Bounds-checked little-endian reader over an untrusted byte buffer.
// All reads validate offset/length with overflow-checked arithmetic
// before touching memory. Never reinterpret-casts the buffer.

#include <cstddef>
#include <cstdint>
#include <string>
#include <type_traits>

#include <span>

namespace sb {

[[nodiscard]] inline bool checked_add(std::size_t a, std::size_t b, std::size_t& out) {
  out = a + b;
  return out >= a;
}

[[nodiscard]] inline bool checked_mul(std::size_t a, std::size_t b, std::size_t& out) {
  if (a != 0 && b > (SIZE_MAX / a)) {
    return false;
  }
  out = a * b;
  return true;
}

class SpanReader {
 public:
  explicit SpanReader(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}

  [[nodiscard]] std::size_t size() const { return bytes_.size(); }

  template <typename T>
  [[nodiscard]] bool read_le(std::size_t offset, T& out) const {
    static_assert(std::is_unsigned_v<T>, "read_le is for unsigned integer types");
    if (offset > bytes_.size() || sizeof(T) > bytes_.size() - offset) {
      return false;
    }
    out = 0;
    for (std::size_t i = 0; i < sizeof(T); ++i) {
      out |= static_cast<T>(bytes_[offset + i]) << (8 * i);
    }
    return true;
  }

  [[nodiscard]] bool read_bytes(std::size_t offset, std::size_t len,
                               std::span<const std::uint8_t>& out) const {
    std::size_t end = 0;
    if (!checked_add(offset, len, end) || end > bytes_.size()) {
      return false;
    }
    out = bytes_.subspan(offset, len);
    return true;
  }

  // Reads a NUL-terminated string starting at `offset`. The terminator must
  // appear within `max_len` bytes and inside the buffer; otherwise fails.
  [[nodiscard]] bool read_cstr(std::size_t offset, std::size_t max_len, std::string& out) const {
    out.clear();
    for (std::size_t i = 0; i < max_len; ++i) {
      std::size_t at = 0;
      if (!checked_add(offset, i, at) || at >= bytes_.size()) {
        return false;
      }
      const char c = static_cast<char>(bytes_[at]);
      if (c == '\0') {
        return true;
      }
      out.push_back(c);
    }
    return false;  // no terminator within max_len
  }

 private:
  std::span<const std::uint8_t> bytes_;
};

}  // namespace sb
