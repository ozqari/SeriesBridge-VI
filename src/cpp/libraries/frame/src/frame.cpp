// Frame-clock math: overrides, interval checks, deadline stepping.

#include "sb/frame.h"

#include <cctype>
#include <limits>

namespace sb::frame {

std::optional<std::uint32_t> parse_interval_override(const std::string& raw) {
  std::size_t b = 0, e = raw.size();
  while (b < e && std::isspace(static_cast<unsigned char>(raw[b]))) ++b;
  while (e > b && std::isspace(static_cast<unsigned char>(raw[e - 1]))) --e;
  if (b == e) return std::nullopt;
  std::string s = raw.substr(b, e - b);
  std::string low = s;
  for (auto& c : low) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  if (low == "uncapped" || low == "off") return std::uint32_t{0};
  std::uint64_t v = 0;
  for (char c : s) {
    if (c < '0' || c > '9') return std::nullopt;
    v = v * 10 + static_cast<std::uint64_t>(c - '0');
    if (v > 0xFFFFFFFFull) return std::nullopt;
  }
  return static_cast<std::uint32_t>(v);
}

std::optional<std::uint32_t> effective_clock_interval_us(
    std::uint32_t requested_us, std::optional<std::uint32_t> override_us) {
  if (requested_us == 0) return std::nullopt;
  if (!override_us.has_value()) return requested_us;
  if (override_us.value() == 0) return std::nullopt;
  std::uint32_t v = override_us.value() < requested_us ? override_us.value()
                                                       : requested_us;
  return v < 1000 ? 1000 : v;
}

bool interval_valid(std::uint32_t len_us, bool high_refresh) {
  auto near = [&](std::uint32_t base, std::uint32_t span) {
    return len_us >= base - (base > span ? span : base) &&
           (len_us > base ? len_us - base : base - len_us) <= span;
  };
  if (near(8333, 9) || near(25000, 25)) return high_refresh;
  return near(16667, 16) || near(33333, 34) || near(50000, 49) ||
         near(66667, 67);
}

std::int64_t next_deadline(std::int64_t base, std::int64_t interval,
                           std::int64_t offset, std::int64_t after) {
  if (interval <= 0) return std::numeric_limits<std::int64_t>::max();
  const std::int64_t first = base + offset;
  if (after < first) return first;
  const std::int64_t steps = (after - first) / interval + 1;
  if (steps > 0 &&
      interval > (std::numeric_limits<std::int64_t>::max() - first) / steps) {
    return std::numeric_limits<std::int64_t>::max();
  }
  return first + steps * interval;
}

}  // namespace sb::frame
