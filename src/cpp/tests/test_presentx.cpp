// Unit tests: PresentX plane parsing + UV rect + config gate (synthetic).

#include <cstdio>
#include <vector>

#include "sb/presentx.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

namespace {

void put64(std::vector<std::uint8_t>& v, std::size_t at, std::uint64_t x) {
  for (int k = 0; k < 8; ++k)
    v.at(at + k) = static_cast<std::uint8_t>((x >> (8 * k)) & 0xFF);
}
void put32(std::vector<std::uint8_t>& v, std::size_t at, std::uint32_t x) {
  for (int k = 0; k < 4; ++k)
    v.at(at + k) = static_cast<std::uint8_t>((x >> (8 * k)) & 0xFF);
}

}  // namespace

int main() {
  // One plane: token @0, count=1 @8, list @0x10 -> resource slot @0x100.
  std::vector<std::uint8_t> buf(0x200, 0);
  put64(buf, 0x00, 0x1111);   // frame token (plane 0)
  put32(buf, 0x08, 1);        // resource count
  put64(buf, 0x10, 0x100);    // resource* (test-buffer offset)
  put64(buf, 0x18, 0);        // no source rect
  put64(buf, 0x100, 0xABCD);  // the presented resource
  {
    auto planes = sb::presentx::parse_planes(buf.data(), buf.size(), 1);
    CHECK(planes.ok() && planes.value().size() == 1);
    CHECK(planes.value()[0].resource == 0xABCD);
    CHECK(planes.value()[0].rect_ptr == 0);
  }
  // count == 0 planes are skipped.
  {
    put32(buf, 0x08, 0);
    auto planes = sb::presentx::parse_planes(buf.data(), buf.size(), 1);
    CHECK(planes.ok() && planes.value().empty());
    put32(buf, 0x08, 1);
  }
  // plane_count larger than the buffer stops at the end; cap is 8.
  {
    auto planes = sb::presentx::parse_planes(buf.data(), buf.size(), 100);
    CHECK(planes.ok() && planes.value().size() == 1);
    auto empty = sb::presentx::parse_planes(buf.data(), 8, 4);
    CHECK(empty.ok() && empty.value().empty());
  }
  // Rect parsing + UV mapping.
  {
    std::uint8_t raw[16] = {10, 0, 0, 0, 20, 0, 0, 0,
                            30, 0, 0, 0, 40, 0, 0, 0};
    auto rect = sb::presentx::parse_rect(raw, sizeof(raw));
    CHECK(rect.ok());
    auto uv = sb::presentx::source_uv(rect.value(), 100, 100);
    CHECK(uv[0] == 0.1f && uv[1] == 0.2f && uv[2] == 0.3f && uv[3] == 0.4f);
    // Invalid rects (r <= l, past the target) fall back to full.
    std::optional<std::array<std::int32_t, 4>> bad{
        std::array<std::int32_t, 4>{30, 20, 10, 40}};
    auto full = sb::presentx::source_uv(bad, 100, 100);
    CHECK(full[0] == 0.0f && full[2] == 1.0f);
    std::optional<std::array<std::int32_t, 4>> oob{
        std::array<std::int32_t, 4>{0, 0, 200, 100}};
    CHECK(sb::presentx::source_uv(oob, 100, 100)[2] == 1.0f);
    CHECK(sb::presentx::source_uv(std::nullopt, 100, 100)[3] == 1.0f);
    CHECK(!sb::presentx::parse_rect(raw, 15).ok());
  }
  // Config gate + S_OK fact.
  CHECK(sb::presentx::is_enabled("") == true);
  CHECK(sb::presentx::is_enabled("off") == false);
  CHECK(sb::presentx::is_enabled("OFF") == false);
  CHECK(sb::presentx::is_enabled("on") == true);
  CHECK(sb::presentx::kPresentOk == 0);
  CHECK(sb::presentx::kPlaneStride == 0x48 && sb::presentx::kMaxPlanes == 8);
  // Round 19: fallback frame-guess shapes (present.rs portable part).
  {
    using sb::presentx::Dimension;
    using sb::presentx::Format;
    using sb::presentx::ResourceDesc;
    CHECK(sb::presentx::swap_format(Format::R8G8B8A8_Srgb).value_or(Format::Other) ==
          Format::R8G8B8A8_Unorm);
    CHECK(sb::presentx::swap_format(Format::B8G8R8A8_Typeless).value_or(Format::Other) ==
          Format::B8G8R8A8_Unorm);
    CHECK(sb::presentx::swap_format(Format::R10G10B10A2_Typeless).value_or(Format::Other) ==
          Format::R10G10B10A2_Unorm);
    CHECK(sb::presentx::swap_format(Format::R16G16B16A16_Typeless).value_or(Format::Other) ==
          Format::R16G16B16A16_Float);
    CHECK(!sb::presentx::swap_format(Format::Other).has_value());
    CHECK(!sb::presentx::swap_format(Format::Unknown).has_value());
    ResourceDesc good{Dimension::Texture2D, 1920, 1080, 1, 1, Format::R8G8B8A8_Unorm};
    CHECK(sb::presentx::is_backbuffer_like(good));
    ResourceDesc narrow{Dimension::Texture2D, 639, 1080, 1, 1, Format::R8G8B8A8_Unorm};
    CHECK(!sb::presentx::is_backbuffer_like(narrow));
    ResourceDesc short_{Dimension::Texture2D, 1920, 359, 1, 1, Format::R8G8B8A8_Unorm};
    CHECK(!sb::presentx::is_backbuffer_like(short_));
    ResourceDesc array{Dimension::Texture2D, 1920, 1080, 2, 1, Format::R8G8B8A8_Unorm};
    CHECK(!sb::presentx::is_backbuffer_like(array));
    ResourceDesc msaa{Dimension::Texture2D, 1920, 1080, 1, 4, Format::R8G8B8A8_Unorm};
    CHECK(!sb::presentx::is_backbuffer_like(msaa));
    ResourceDesc flat{Dimension::Texture1D, 1920, 1080, 1, 1, Format::R8G8B8A8_Unorm};
    CHECK(!sb::presentx::is_backbuffer_like(flat));
    ResourceDesc badfmt{Dimension::Texture2D, 1920, 1080, 1, 1, Format::Other};
    CHECK(!sb::presentx::is_backbuffer_like(badfmt));
    std::map<std::uint64_t, std::uint64_t> l2h{{10, 100}, {20, 200}};
    std::map<std::uint64_t, std::uint64_t> h2r{{100, 1000}, {200, 2000}};
    CHECK(sb::presentx::rt0_resource_for(10, l2h, h2r).value_or(0) == 1000);
    CHECK(!sb::presentx::rt0_resource_for(99, l2h, h2r).has_value());
    std::map<std::uint64_t, ResourceDesc> r2d{
        {1000, good}, {2000, ResourceDesc{Dimension::Texture2D, 1280, 720, 1, 1, Format::B8G8R8A8_Unorm}}};
    CHECK(sb::presentx::fallback_candidate({10, 20}, l2h, h2r, r2d).value_or(0) == 2000);
    CHECK(sb::presentx::fallback_candidate({10}, l2h, h2r, r2d).value_or(0) == 1000);
    std::map<std::uint64_t, ResourceDesc> tiny{
        {1000, ResourceDesc{Dimension::Texture2D, 100, 100, 1, 1, Format::R8G8B8A8_Unorm}}};
    CHECK(!sb::presentx::fallback_candidate({10}, l2h, h2r, tiny).has_value());
    CHECK(!sb::presentx::fallback_candidate({}, l2h, h2r, r2d).has_value());
    CHECK(sb::presentx::present_rate_due(1000, 400));
    CHECK(!sb::presentx::present_rate_due(1000, 600));
    CHECK(!sb::presentx::present_rate_due(1000, 500));
    CHECK(!sb::presentx::present_rate_due(100, 1000));
  }
  std::printf("test_presentx: PASS\n");
  return 0;
}
