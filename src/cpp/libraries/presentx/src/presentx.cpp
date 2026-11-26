// PresentX plane parsing: stride walk + rect/uv math + config gate.

#include "sb/presentx.h"

namespace sb::presentx {
namespace {

std::uint64_t rd64(const std::uint8_t* p) {
  std::uint64_t v = 0;
  for (int k = 0; k < 8; ++k) v |= static_cast<std::uint64_t>(p[k]) << (8 * k);
  return v;
}

std::uint32_t rd32(const std::uint8_t* p) {
  return static_cast<std::uint32_t>(p[0]) |
         (static_cast<std::uint32_t>(p[1]) << 8) |
         (static_cast<std::uint32_t>(p[2]) << 16) |
         (static_cast<std::uint32_t>(p[3]) << 24);
}

std::int32_t rd32s(const std::uint8_t* p) {
  return static_cast<std::int32_t>(rd32(p));
}

}  // namespace

ValueOr<std::vector<Plane>> parse_planes(const std::uint8_t* bytes,
                                         std::size_t count,
                                         std::uint32_t plane_count) {
  if (bytes == nullptr && count != 0) {
    return ValueOr<std::vector<Plane>>::Err("null input");
  }
  const std::uint32_t n =
      plane_count < kMaxPlanes ? plane_count : kMaxPlanes;
  std::vector<Plane> out;
  for (std::uint32_t k = 0; k < n; ++k) {
    if (kPlaneStride > count - k * kPlaneStride) break;
    const std::size_t plane = k * kPlaneStride;
    // Need token/count/list/rect-ptr words: plane + 0x20 must fit.
    if (0x20 > count - plane) break;
    const std::uint32_t res_count = rd32(bytes + plane + 8);
    const std::uint64_t list = rd64(bytes + plane + 0x10);
    if (res_count == 0) continue;
    // First resource pointer must be readable (8 bytes).
    if (list > count || 8 > count - static_cast<std::size_t>(list)) continue;
    const std::uint64_t res =
        rd64(bytes + static_cast<std::size_t>(list));
    if (res == 0) continue;
    Plane pl;
    pl.resource = res;
    pl.rect_ptr = rd64(bytes + plane + 0x18);
    out.push_back(pl);
  }
  return ValueOr<std::vector<Plane>>::Of(std::move(out));
}

ValueOr<std::array<std::int32_t, 4>> parse_rect(const std::uint8_t* bytes,
                                                std::size_t count) {
  if (bytes == nullptr || count < 16) {
    return ValueOr<std::array<std::int32_t, 4>>::Err("rect needs 16 bytes");
  }
  return ValueOr<std::array<std::int32_t, 4>>::Of(
      {rd32s(bytes), rd32s(bytes + 4), rd32s(bytes + 8), rd32s(bytes + 12)});
}

std::array<float, 4> source_uv(
    const std::optional<std::array<std::int32_t, 4>>& rect, std::uint32_t w,
    std::uint32_t h) {
  if (rect.has_value() && w > 0 && h > 0) {
    const auto [l, t, r, b] = rect.value();
    if (l >= 0 && t >= 0 && r > l && b > t &&
        r <= static_cast<std::int32_t>(w) &&
        b <= static_cast<std::int32_t>(h)) {
      return {static_cast<float>(l) / w, static_cast<float>(t) / h,
              static_cast<float>(r) / w, static_cast<float>(b) / h};
    }
  }
  return {0.0f, 0.0f, 1.0f, 1.0f};
}

std::optional<Format> swap_format(Format f) {
  switch (f) {
    case Format::R8G8B8A8_Unorm:
    case Format::R8G8B8A8_Srgb:
    case Format::R8G8B8A8_Typeless:
      return Format::R8G8B8A8_Unorm;
    case Format::B8G8R8A8_Unorm:
    case Format::B8G8R8A8_Srgb:
    case Format::B8G8R8A8_Typeless:
      return Format::B8G8R8A8_Unorm;
    case Format::R10G10B10A2_Unorm:
    case Format::R10G10B10A2_Typeless:
      return Format::R10G10B10A2_Unorm;
    case Format::R16G16B16A16_Float:
    case Format::R16G16B16A16_Typeless:
      return Format::R16G16B16A16_Float;
    default:
      return std::nullopt;
  }
}

bool is_backbuffer_like(const ResourceDesc& d) {
  if (d.dim != Dimension::Texture2D) return false;
  if (d.width < 640 || d.height < 360) return false;
  if (d.depth_or_array != 1) return false;
  if (d.sample_count != 1) return false;
  return swap_format(d.format).has_value();
}

std::optional<std::uint64_t> rt0_resource_for(
    std::uint64_t list, const std::map<std::uint64_t, std::uint64_t>& list_to_handle,
    const std::map<std::uint64_t, std::uint64_t>& handle_to_res) {
  auto lh = list_to_handle.find(list);
  if (lh == list_to_handle.end()) return std::nullopt;
  auto hr = handle_to_res.find(lh->second);
  if (hr == handle_to_res.end()) return std::nullopt;
  return hr->second;
}

std::optional<std::uint64_t> fallback_candidate(
    const std::vector<std::uint64_t>& lists,
    const std::map<std::uint64_t, std::uint64_t>& list_to_handle,
    const std::map<std::uint64_t, std::uint64_t>& handle_to_res,
    const std::map<std::uint64_t, ResourceDesc>& res_to_desc) {
  for (std::size_t i = lists.size(); i > 0; --i) {
    auto r = rt0_resource_for(lists[i - 1], list_to_handle, handle_to_res);
    if (!r.has_value()) continue;
    auto dd = res_to_desc.find(r.value());
    if (dd == res_to_desc.end()) continue;
    if (is_backbuffer_like(dd->second)) return r;
  }
  return std::nullopt;
}

bool present_rate_due(std::uint64_t now_ms,
                                    std::uint64_t last_boundary_ms) {
  if (now_ms < last_boundary_ms) return false;
  return now_ms - last_boundary_ms > 500;
}

bool is_enabled(const std::string& present_cfg) {
  if (present_cfg.size() != 3) return true;
  auto lower = [](char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
  };
  return !(lower(present_cfg[0]) == 'o' && lower(present_cfg[1]) == 'f' &&
           lower(present_cfg[2]) == 'f');
}

}  // namespace sb::presentx
