// Unit tests: frame-clock math (overrides, intervals, deadlines).

#include <cstdio>

#include "sb/frame.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  // Override parsing: trim, empty -> none, uncapped/off -> 0, u32 else.
  CHECK(!sb::frame::parse_interval_override("").has_value());
  CHECK(!sb::frame::parse_interval_override("   ").has_value());
  CHECK(sb::frame::parse_interval_override("uncapped").value_or(1) == 0);
  CHECK(sb::frame::parse_interval_override("OFF").value_or(1) == 0);
  CHECK(sb::frame::parse_interval_override(" 8333 ").value_or(0) == 8333);
  CHECK(!sb::frame::parse_interval_override("12x").has_value());
  CHECK(!sb::frame::parse_interval_override("99999999999").has_value());
  // Effective interval.
  CHECK(!sb::frame::effective_clock_interval_us(0, std::nullopt).has_value());
  CHECK(sb::frame::effective_clock_interval_us(16667, std::nullopt).value_or(
            0) == 16667);
  CHECK(!sb::frame::effective_clock_interval_us(16667, 0).has_value());
  CHECK(sb::frame::effective_clock_interval_us(16667, 8333).value_or(0) ==
        8333);
  CHECK(sb::frame::effective_clock_interval_us(8333, 16667).value_or(0) ==
        8333);
  // Clamp to >= 1000 us so the thread never busy-spins.
  CHECK(sb::frame::effective_clock_interval_us(16667, 100).value_or(0) ==
        1000);
  // Interval validity: 60/30/20/15 Hz always; 120 Hz set needs hi-refresh.
  CHECK(sb::frame::interval_valid(16667, false));
  CHECK(sb::frame::interval_valid(16666, false));
  CHECK(sb::frame::interval_valid(33333, false));
  CHECK(sb::frame::interval_valid(50000, false));
  CHECK(sb::frame::interval_valid(66667, false));
  CHECK(!sb::frame::interval_valid(8333, false));
  CHECK(sb::frame::interval_valid(8333, true));
  CHECK(sb::frame::interval_valid(25000, true));
  CHECK(!sb::frame::interval_valid(12345, true));
  // Deadlines: first = base + offset; then step by interval.
  CHECK(sb::frame::next_deadline(1000, 100, 50, 500) == 1050);
  CHECK(sb::frame::next_deadline(1000, 100, 50, 1050) == 1150);
  CHECK(sb::frame::next_deadline(1000, 100, 50, 1149) == 1150);
  CHECK(sb::frame::next_deadline(0, 0, 0, 999) ==
        9223372036854775807ll);
  CHECK(sb::frame::kFirstToken == 1 && sb::frame::kTypes == 3);
  CHECK(sb::frame::kTokenMask == 0xFFFF'FFFF'FFFFull);
  std::printf("test_frame: PASS\n");
  return 0;
}
