// Unit tests: GFX10 T# decode (bit facts from XCL desc.rs), format
// classification subset, DST_SEL mapping, shape validation.

#include <cstdio>

#include "sb/texdesc.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

namespace {
// Build a minimal 2D T# (format f, w x h, identity swizzle) for tests.
void make_tsharp(std::uint32_t w[8], std::uint32_t format, std::uint32_t width,
                 std::uint32_t height) {
  for (int i = 0; i < 8; ++i) {
    w[i] = 0;
  }
  // width-1 = low2(w1>>30) | low12(w2)<<2 ; height-1 = (w2>>14).
  const std::uint32_t wm1 = width - 1, hm1 = height - 1;
  w[1] = ((format & 0x1FFu) << 20u) | ((wm1 & 3u) << 30u);
  w[2] = ((wm1 >> 2u) & 0xFFFu) | ((hm1 & 0x3FFFu) << 14u);
  w[3] = (9u << 28u) | (4u) | (5u << 3u) | (6u << 6u) | (7u << 9u);  // 2D, dst x,y,z,w
  w[4] = 0;  // depth 1, base_array 0
  w[5] = 0;  // max_mip 0
}
}  // namespace

int main() {
  // 64x64 RGBA8 2D: address/format/extents/type/swizzle/min_lod.
  {
    std::uint32_t w[8];
    make_tsharp(w, 56, 64, 64);
    auto img = sb::texdesc::decode_tsharp(w, 8);
    CHECK(img.ok());
    CHECK(img.value().format == 56 && img.value().width == 64 && img.value().height == 64);
    CHECK(img.value().type == sb::texdesc::ImageType::D2);
    CHECK(img.value().depth == 1 && img.value().swizzle_mode == 0);
    CHECK(sb::texdesc::classify_format(56) == sb::texdesc::FormatClass::UnormRGBA8);
    CHECK(sb::texdesc::valid_image_shape(img.value()).ok());
  }
  // Format classes cover the attested table.
  CHECK(sb::texdesc::classify_format(169) == sb::texdesc::FormatClass::BC);
  CHECK(sb::texdesc::classify_format(130) == sb::texdesc::FormatClass::Srgb);
  CHECK(sb::texdesc::classify_format(132) == sb::texdesc::FormatClass::SharedExp);
  CHECK(sb::texdesc::classify_format(133) == sb::texdesc::FormatClass::Packed555);
  CHECK(sb::texdesc::classify_format(999) == sb::texdesc::FormatClass::Unknown);

  // DST_SEL: 0/1 forced, 4..7 channels, others invalid -> 0 in mapping.
  CHECK(sb::texdesc::valid_dst_sel(0) && sb::texdesc::valid_dst_sel(7));
  CHECK(!sb::texdesc::valid_dst_sel(2) && !sb::texdesc::valid_dst_sel(8));
  {
    const std::array<std::uint32_t, 4> id = {4, 5, 6, 7};
    const std::uint32_t m = sb::texdesc::component_mapping(id, false);
    CHECK((m & 0xFFFu) != 0 && (m & (1u << 12u)) != 0);  // channels + flag bit
  }
  // Bad mip chain / cube faces rejected; short input rejected.
  {
    std::uint32_t w[8];
    make_tsharp(w, 56, 64, 64);
    auto img = sb::texdesc::decode_tsharp(w, 8);
    CHECK(img.ok());
    auto bad = img.value();
    bad.base_level = 2;
    bad.last_level = 1;
    CHECK(!sb::texdesc::valid_image_shape(bad).ok());
    CHECK(!sb::texdesc::decode_tsharp(w, 4).ok());
    std::uint32_t wbad[8];
    for (int i = 0; i < 8; ++i) {
      wbad[i] = w[i];
    }
    wbad[3] = (0u << 28u);  // unknown type nibble
    CHECK(!sb::texdesc::decode_tsharp(wbad, 8).ok());
  }

  std::printf("test_texdesc: PASS\n");
  return 0;
}
