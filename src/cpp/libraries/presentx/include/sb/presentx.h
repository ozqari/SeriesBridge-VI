#pragma once
// Console PresentX plane parsing (portable validation, no D3D12).
//
// Layout facts from the fetched XCL code
// (scratch/code/xcl/crates/xcl/src/hle/d3d12x/present.rs, GPL-2.0-only —
// independent implementation of the observed struct, no code copied):
//   Console titles present via command queue slot 30:
//     PresentX(planeCount, planes, parameters); S_OK always.
//   Plane i at planes + i * 0x48 (PLANE_STRIDE), at most 8 (MAX_PLANES):
//     u64 frame token @ planes+0 (plane 0); u32 resource count @ +8;
//     resource* @ +0x10 (first entry is the frame); source-rect* @ +0x18
//     (4 x i32: l,t,r,b). Plane skipped when count == 0.
//   source_uv_rect: full [0,0,1,1] unless 0 <= l,t and l < r <= w and
//     t < b <= h, then [l/w, t/h, r/w, b/h].
//   enabled() = config present != "off" (ASCII case-insensitive).
//   fallback (portable part of present.rs): RTV handle -> resource and
//     list -> first-RT handle maps, rt0 lookup, backbuffer_like predicate
//     (Texture2D, >=640x360, single slice, single sample, presentable
//     swap_format), reverse-order candidate pick over a submission, and the
//     >500 ms rate-limit gate for submission-driven presents. Ref counting,
//     live ID3D12Resource reads, queue tracking and the actual present call
//     need D3D12 and stay in the backend.
// Guest addresses (resource*/rect*) are NOT dereferenced here: the caller
// reads bytes through sb_guest/sb_phys readability checks and feeds them
// to parse_planes/parse_rect.

#include <array>
#include <map>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "sb/result.h"

namespace sb::presentx {

inline constexpr std::size_t kPlaneStride = 0x48;
inline constexpr std::uint32_t kMaxPlanes = 8;
inline constexpr int kPresentOk = 0;  // console present never fails the title

struct Plane {
  std::uint64_t resource = 0;  // first resource* of the plane
  std::uint64_t rect_ptr = 0;  // source-rect* (0 = none)
};

// Parse at most min(plane_count, 8) planes from `bytes` (stops at the end).
[[nodiscard]] ValueOr<std::vector<Plane>> parse_planes(
    const std::uint8_t* bytes, std::size_t count, std::uint32_t plane_count);

// 16 raw bytes (4 x i32 LE) -> source rect.
[[nodiscard]] ValueOr<std::array<std::int32_t, 4>> parse_rect(
    const std::uint8_t* bytes, std::size_t count);

// UV rect for an optional source rect over a w x h target.
[[nodiscard]] std::array<float, 4> source_uv(
    const std::optional<std::array<std::int32_t, 4>>& rect, std::uint32_t w,
    std::uint32_t h);

// Config gate: false only for "off" (any ASCII case).
[[nodiscard]] bool is_enabled(const std::string& present_cfg);

// ---- Fallback frame guess (portable present.rs shapes) ----

enum class Dimension { Unknown, Texture1D, Texture2D, Texture3D };

enum class Format {
  Unknown,
  R8G8B8A8_Unorm,
  R8G8B8A8_Srgb,
  R8G8B8A8_Typeless,
  B8G8R8A8_Unorm,
  B8G8R8A8_Srgb,
  B8G8R8A8_Typeless,
  R10G10B10A2_Unorm,
  R10G10B10A2_Typeless,
  R16G16B16A16_Float,
  R16G16B16A16_Typeless,
  Other
};

struct ResourceDesc {
  Dimension dim = Dimension::Unknown;
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::uint32_t depth_or_array = 0;
  std::uint32_t sample_count = 0;
  Format format = Format::Unknown;
};

// Canonical presentable format for a back buffer, or nullopt when the
// format cannot present (upstream swap_format: the R8/B8/R10/R16 families
// collapse to their UNORM/FLOAT member, everything else is None).
[[nodiscard]] std::optional<Format> swap_format(Format f);
// Back-buffer predicate (upstream backbuffer_like): Texture2D, at least
// 640x360, exactly one slice, no MSAA, presentable format.
[[nodiscard]] bool is_backbuffer_like(const ResourceDesc& d);
// First-RT resource of a command list via the two tracking maps.
[[nodiscard]] std::optional<std::uint64_t> rt0_resource_for(
    std::uint64_t list, const std::map<std::uint64_t, std::uint64_t>& list_to_handle,
    const std::map<std::uint64_t, std::uint64_t>& handle_to_res);
// Reverse-order candidate over one ExecuteCommandLists submission: the last
// list's RT0 wins (upstream lists.iter().rev().find_map), skipping lists
// without a tracked RT and resources that are not backbuffer-like.
[[nodiscard]] std::optional<std::uint64_t> fallback_candidate(
    const std::vector<std::uint64_t>& lists,
    const std::map<std::uint64_t, std::uint64_t>& list_to_handle,
    const std::map<std::uint64_t, std::uint64_t>& handle_to_res,
    const std::map<std::uint64_t, ResourceDesc>& res_to_desc);
// Submission-driven present gate (upstream 500 ms rate limit): true when the
// last console boundary is more than 500 ms ago (saturating, never true when
// the clock ran backwards).
[[nodiscard]] bool present_rate_due(std::uint64_t now_ms,
                                    std::uint64_t last_boundary_ms);

}  // namespace sb::presentx
