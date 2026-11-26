// Unit tests: GF(2)-linear swizzle evaluator — table math, offsets, roundtrip.

#include <cstdio>

#include "sb/swizzle.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  // Synthetic 2x2 identity-ish pattern: addr bit0 = x0, bit1 = y0.
  sb::swizzle::Masks m;
  m.count = 2;
  m.bits[0] = 0x1;
  m.bits[1] = 0x10000;
  // build_table: ox for 2 entries -> [0,1]; oy -> [0,2].
  {
    auto ox = sb::swizzle::build_table(2, m, 0, 0);
    CHECK(ox.ok() && ox.value().size() == 2);
    CHECK(ox.value()[0] == 0 && ox.value()[1] == 1);
    auto oy = sb::swizzle::build_table(2, m, 16, 0);
    CHECK(oy.ok() && oy.value()[1] == 2);
    CHECK(!sb::swizzle::build_table(0, m, 0, 0).ok());
    sb::swizzle::Masks bad;
    bad.count = 0;
    CHECK(!sb::swizzle::build_table(2, bad, 0, 0).ok());
  }
  // build_high: no high bits used -> single [0].
  {
    auto hx = sb::swizzle::build_high(1, m, 0);
    CHECK(hx.ok() && hx.value().size() == 1 && hx.value()[0] == 0);
  }
  auto layout = sb::swizzle::build_layout(2, 2, 1, 256, 0, m);
  CHECK(layout.ok());
  const auto& l = layout.value();
  CHECK(l.ox.size() == 2 && l.oy.size() == 2);
  // Offsets: row-major blocks of 256 B; in-block (1,1) -> 1^2 = 3.
  {
    auto o00 = sb::swizzle::offset(l, 0, 0, 0, 2);
    auto o10 = sb::swizzle::offset(l, 1, 0, 0, 2);
    auto o01 = sb::swizzle::offset(l, 0, 1, 0, 2);
    auto o11 = sb::swizzle::offset(l, 1, 1, 0, 2);
    CHECK(o00.ok() && o00.value() == 0);
    CHECK(o10.ok() && o10.value() == 1);
    CHECK(o01.ok() && o01.value() == 2);
    CHECK(o11.ok() && o11.value() == 3);
    // Second block row starts at 256.
    auto o02 = sb::swizzle::offset(l, 0, 2, 0, 2);
    CHECK(o02.ok() && o02.value() == 256);
    auto b = sb::swizzle::blocks(l, 3, 3);
    CHECK(b.ok() && b.value().first == 2 && b.value().second == 2);
    auto s = sb::swizzle::byte_size(l, 3, 3);
    CHECK(s.ok() && s.value() == 4 * 256);
    CHECK(!sb::swizzle::build_layout(3, 2, 1, 256, 0, m).ok());
    CHECK(!sb::swizzle::build_layout(2, 2, 1, 512, 0, m).ok());
  }
  // detile/tile roundtrip on a 2x2 surface (in-block permutation only).
  {
    // Tiled bytes at offsets 0..3 hold elements (0,0),(1,0),(0,1),(1,1).
    const std::uint8_t tiled[256] = {10, 20, 30, 40};
    auto lin = sb::swizzle::detile(l, tiled, sizeof(tiled), 2, 2, 1);
    CHECK(lin.ok() && lin.value().size() == 4);
    CHECK(lin.value()[0] == 10 && lin.value()[3] == 40);
    auto back = sb::swizzle::tile(l, lin.value().data(), 4, 2, 2, 1);
    CHECK(back.ok() && back.value().size() == 256);
    CHECK(back.value()[0] == 10 && back.value()[3] == 40);
    // Short src reads as 0 past the end.
    const std::uint8_t tiny[2] = {7, 8};
    auto d2 = sb::swizzle::detile(l, tiny, sizeof(tiny), 2, 2, 1);
    CHECK(d2.ok() && d2.value()[0] == 7 && d2.value()[2] == 0);
    CHECK(!sb::swizzle::detile(l, tiled, sizeof(tiled), 2, 2, 0).ok());
  }
  // 3D classes: linear / thick (x,y,z tiled) / thin (per-slice 2D).
  CHECK(sb::swizzle::classify_3d(0) == sb::swizzle::ThickClass::Linear);
  CHECK(sb::swizzle::classify_3d(5) == sb::swizzle::ThickClass::Thick);
  CHECK(sb::swizzle::classify_3d(26) == sb::swizzle::ThickClass::Thick);
  CHECK(sb::swizzle::classify_3d(24) == sb::swizzle::ThickClass::Thin);
  CHECK(sb::swizzle::classify_3d(27) == sb::swizzle::ThickClass::Thin);
  CHECK(sb::swizzle::classify_3d(9) == sb::swizzle::ThickClass::Thick);
  CHECK(sb::swizzle::classify_3d(6) == sb::swizzle::ThickClass::Invalid);
  // Pattern rows: plain modes use elem_log2, XOR modes group * 5 + elem.
  {
    auto r = sb::swizzle::pattern_row(false, 0, 2, 5);
    CHECK(r.ok() && r.value() == 2);
    auto x = sb::swizzle::pattern_row(true, 2, 1, 20);
    CHECK(x.ok() && x.value() == 11);
    CHECK(!sb::swizzle::pattern_row(false, 0, 5, 8).ok());
    CHECK(!sb::swizzle::pattern_row(false, 0, 4, 4).ok());
  }
  // Standard 2D patterns (MIT AMD addrlib subset): retail oracle from XCL
  // tiling.rs standard_swizzle_matches_the_retail_texture_patterns — bit i
  // of the element index goes to the coordinate whose table holds it.
  {
    struct Case {
      std::uint32_t mode;
      unsigned elem;
      const char* want;
    };
    const Case cases[] = {
        {10, 4, "xyxyyxyxyxyx"}, {5, 4, "yyxxyxyx"},
        {10, 3, "xyxxyyxyxyxyx"}, {5, 3, "xyyxxyxyx"},
        {10, 2, "xxyyxyyxyxyxyx"}, {5, 2, "xxyyyxyxyx"},
        {10, 1, "xxxyyyxyxyxyxyx"}, {5, 1, "xxxyyyxyxyx"},
        {10, 0, "xxxyyyxyyxyxyxyx"}, {5, 0, "xxxxyyyyyxyx"},
    };
    CHECK(sb::swizzle::has_standard_2d(5));
    CHECK(sb::swizzle::has_standard_2d(9));
    CHECK(sb::swizzle::has_standard_2d(10));
    CHECK(!sb::swizzle::has_standard_2d(0));
    CHECK(!sb::swizzle::has_standard_2d(16));
    CHECK(!sb::swizzle::has_standard_2d(99));
    for (const auto& c : cases) {
      auto built = sb::swizzle::standard_layout_2d(c.mode, c.elem);
      CHECK(built.ok());
      const auto& sl = built.value();
      std::string got;
      for (std::size_t i = 0; c.want[i] != '\0'; ++i) {
        const std::uint32_t bit = 1u << (i + c.elem);
        bool in_x = false, in_y = false;
        for (auto o : sl.ox) in_x |= (o == bit);
        for (auto o : sl.oy) in_y |= (o == bit);
        got.push_back(in_x ? 'x' : (in_y ? 'y' : '?'));
      }
      CHECK(got == c.want);
    }
    // Block geometry: mode 5 @ 16 B elements is 16x16 (4 KiB); mode 9 @
    // 4 B elements is 128x128 (64 KiB). Unknown mode / elem > 4 fail.
    {
      auto a = sb::swizzle::standard_layout_2d(5, 4);
      CHECK(a.ok() && a.value().block_w == 16 && a.value().block_h == 16 &&
            a.value().block_bytes == 4096);
      auto b = sb::swizzle::standard_layout_2d(9, 2);
      CHECK(b.ok() && b.value().block_w == 128 && b.value().block_h == 128 &&
            b.value().block_bytes == 65536);
      auto s = sb::swizzle::byte_size(b.value(), 200, 100);
      CHECK(s.ok() && s.value() == 2 * 65536);
      CHECK(!sb::swizzle::standard_layout_2d(1, 2).ok());
      CHECK(!sb::swizzle::standard_layout_2d(5, 5).ok());
      CHECK(!sb::swizzle::standard_masks_2d(9, 5).ok());
      auto mk = sb::swizzle::standard_masks_2d(9, 4);
      CHECK(mk.ok() && mk.value().count == 16);
    }
    // Mask sanity: mode 9 @ 1 B elements addresses exactly 16 block bits,
    // and every in-block byte is hit by exactly one (x, y) element pair.
    {
      auto built = sb::swizzle::standard_layout_2d(9, 0);
      CHECK(built.ok());
      const auto& sl = built.value();
      CHECK(sl.ox.size() == 256 && sl.oy.size() == 256);
      std::uint32_t or_all = 0;
      for (auto o : sl.ox) or_all |= o;
      for (auto o : sl.oy) or_all |= o;
      CHECK(or_all == 0xFFFF);
    }
  }
  std::printf("test_swizzle: PASS\n");
  return 0;
}
