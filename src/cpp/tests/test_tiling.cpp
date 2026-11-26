// Unit tests: tiling geometry (facts from XCL tiling.rs) — block sizes,
// linear pitch/offsets, base_xor, pipe group.

#include <cstdio>
#include <tuple>

#include "sb/tiling.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  // Block sizes: 256 B / 4 KiB / 64 KiB; reserved modes empty.
  CHECK(sb::tiling::block_log2(1).value_or(0) == 8);
  CHECK(sb::tiling::block_log2(5).value_or(0) == 12);
  CHECK(sb::tiling::block_log2(9).value_or(0) == 16);
  CHECK(!sb::tiling::block_log2(0).has_value());
  CHECK(!sb::tiling::block_log2(3).has_value());
  CHECK(sb::tiling::is_xor_mode(16) && !sb::tiling::is_xor_mode(9));

  // Micro-block growth: elem 1 B in a 4 KiB block -> (w,h) logs.
  {
    auto e = sb::tiling::block_extent_log2(5, 0);
    CHECK(e.has_value());
    // w256=4,h256=4, amp=4 -> (6,6): 64x64 elements of 1 B = 4 KiB.
    CHECK(e->first == 6 && e->second == 6);
    CHECK(!sb::tiling::block_extent_log2(3, 0).has_value());
    CHECK(!sb::tiling::block_extent_log2(5, 5).has_value());
  }
  // Linear pitch: rows padded to 256 B; offsets row-major.
  {
    auto p = sb::tiling::linear_pitch_elements(2);  // 4 B elements
    CHECK(p.ok() && p.value() == 64);
    auto o = sb::tiling::linear_offset(3, 2, 2);
    CHECK(o.ok() && o.value() == (2 * 64 + 3) * 4);
    CHECK(!sb::tiling::linear_offset(0, 0, 5).ok());
  }
  // base_xor: low block bits, 0 for linear.
  CHECK(sb::tiling::base_xor(0x1234, 4096, false) == 0x234);
  CHECK(sb::tiling::base_xor(0x1234, 4096, true) == 0);
  // Pipe group: pipes + (pkrs>=2 ? 2*pkrs-2 : 0).
  CHECK(sb::tiling::pipe_group({2, 0}) == 2);
  CHECK(sb::tiling::pipe_group({2, 3}) == 2 + 4);
  // Thick 3D extents (tiling.rs Layout::new_3d, 1 KiB micro block).
  CHECK(sb::tiling::is_thick_3d(5) && sb::tiling::is_thick_3d(26));
  CHECK(!sb::tiling::is_thick_3d(24) && !sb::tiling::is_thick_3d(10));
  CHECK(sb::tiling::is_3d_supported(0) && sb::tiling::is_3d_supported(24));
  CHECK(sb::tiling::is_3d_supported(27) && sb::tiling::is_3d_supported(5));
  CHECK(!sb::tiling::is_3d_supported(10) && !sb::tiling::is_3d_supported(3));
  {
    auto e = sb::tiling::thick_extent_log2(5, 0);
    CHECK(e.has_value());
    CHECK(std::get<0>(*e) == 4 && std::get<1>(*e) == 4 && std::get<2>(*e) == 4);
    auto e2 = sb::tiling::thick_extent_log2(9, 4);
    CHECK(e2.has_value());
    CHECK(std::get<0>(*e2) == 4 && std::get<1>(*e2) == 4 && std::get<2>(*e2) == 4);
    auto e3 = sb::tiling::thick_extent_log2(21, 2);
    CHECK(e3.has_value());
    CHECK(std::get<0>(*e3) == 3 && std::get<1>(*e3) == 4 && std::get<2>(*e3) == 3);
    CHECK(!sb::tiling::thick_extent_log2(24, 0).has_value());
    CHECK(!sb::tiling::thick_extent_log2(5, 5).has_value());
    CHECK(!sb::tiling::thick_extent_log2(10, 0).has_value());
  }
  // IMG_FORMAT elements (tiling.rs element).
  {
    CHECK(sb::tiling::element(3).value_or(std::pair<unsigned, unsigned>{9, 9}) ==
          std::pair<unsigned, unsigned>(0, 1));
    CHECK(sb::tiling::element(10).value().first == 1 &&
          sb::tiling::element(10).value().second == 1);
    CHECK(sb::tiling::element(30).value().first == 2);
    CHECK(sb::tiling::element(65).value().first == 3);
    CHECK(sb::tiling::element(76).value().first == 4);
    CHECK(sb::tiling::element(169).value().second == 4);
    CHECK(sb::tiling::element(180).value().first == 4);
    CHECK(!sb::tiling::element(0).has_value());
    CHECK(!sb::tiling::element(72).has_value());
    CHECK(!sb::tiling::element(200).has_value());
  }

  std::printf("test_tiling: PASS\n");
  return 0;
}
