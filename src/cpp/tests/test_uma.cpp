// Unit tests: UMA aperture windows (facts from XCL uma.rs) — counts, base
// alignment, size caps, index/offset math, no-straddle rule.

#include <cstdio>

#include "sb/uma.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  CHECK(sb::uma::validate_window_count(4, false).ok());
  CHECK(sb::uma::validate_window_count(8, true).ok());
  CHECK(sb::uma::validate_window_count(16, true).ok());
  CHECK(!sb::uma::validate_window_count(8, false).ok());
  CHECK(!sb::uma::validate_window_count(6, true).ok());

  const std::uint64_t base = 0x7F00000000ull & ~(sb::uma::kWindow - 1);
  CHECK(sb::uma::validate_base(base).ok());
  CHECK(!sb::uma::validate_base(base + 1).ok());

  CHECK(sb::uma::validate_layout(base, 2048u << 20u, 4, false).ok());
  CHECK(!sb::uma::validate_layout(base, 100, 4, false).ok());  // grain
  CHECK(!sb::uma::validate_layout(base, 0, 4, false).ok());
  CHECK(!sb::uma::validate_layout(base, sb::uma::kMaxSize * 4 + sb::uma::kGrain, 4,
                                  false)
             .ok());  // over cap

  // Window index = high-32 delta, offset = low 32.
  {
    const std::uint64_t addr = base + (2ull << 32u) + 0x1234u;
    auto idx = sb::uma::window_index(addr, base, 4);
    CHECK(idx.ok() && idx.value() == 2);
    CHECK(sb::uma::window_offset(addr) == 0x1234u);
    CHECK(!sb::uma::window_index(base - 1, base, 4).ok());
    CHECK(!sb::uma::window_index(base + (4ull << 32u), base, 4).ok());
  }
  // Allocations never straddle windows.
  CHECK(sb::uma::check_no_straddle(0, sb::uma::kGrain).ok());
  CHECK(!sb::uma::check_no_straddle(0xFFFF0000u, 0x20000u).ok());
  CHECK(!sb::uma::check_no_straddle(0, 0).ok());

  std::printf("test_uma: PASS\n");
  return 0;
}
