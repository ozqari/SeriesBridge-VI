#pragma once
// DXC toolchain policy (portable: version math, search order, compile flags).
//
// Behavior learned from the fetched XCL code + handoff:
//   scratch/code/xcl/crates/xcl/src/gpu/recomp/dxc.rs
//     candidates: %XCL_DXC_DIR%, exe folder, Windows SDK bin\<ver>\x64
//                 (newest DXC first; equal DXC -> newest SDK).
//     dxc_release(): file version with major 1..9 is a DXC release
//                    (1.7.2308.16 is itself; old SDK compilers carry the
//                    Windows build number and sort last).
//     RECOMMENDED = (1,8); outdated() when version < (1,8). Measured cost
//                    (OUTDATED_COST): DXC 1.7 DXIL 2-2.7x size of 1.9, driver
//                    pipeline build 1.4-2.2x longer.
//   HANDOFF session 4: optimizer superlinear on large programs (median 0.6 s,
//     but 0.7-1.2 MB HLSL 50-160 s at -O1..-O3, 5 s at -O0) -> add -O0 for
//     HLSL > 256 KiB (driver optimizes anyway). Do not --compile 3000 files
//     at once; --compile 64 for quick checks.
//   dxc.rs + HANDOFF: DXIL cache in %LOCALAPPDATA%\xcl\dxil or $XCL_DXIL_CACHE;
//     unsigned DXIL rejected by D3D12 (dxil.dll from the same folder signs).
// No COM/Win32 here: folder probing + flag building + cache-key only.

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "sb/result.h"

namespace sb::dxc {

using Version = std::array<std::uint32_t, 4>;

// "10.0.26100.0" / "1.9.2602.17" -> [a,b,c,d]; missing parts are 0.
[[nodiscard]] ValueOr<Version> parse_version(const std::string& text);

// True when the file version identifies a DXC release (major 1..9).
[[nodiscard]] bool is_dxc_release(const Version& file_version);

// (major, minor) of a library: release when available, else the
// IDxcVersionInfo answer; empty when neither says anything.
struct LibraryVersion {
  bool has = false;
  std::uint32_t major = 0;
  std::uint32_t minor = 0;
};

[[nodiscard]] LibraryVersion library_version(const Version* file_version_or_null,
                                             std::uint32_t info_major,
                                             std::uint32_t info_minor);

// Oldest recommended DXC: 1.8.
inline constexpr std::uint32_t kRecommendedMajor = 1;
inline constexpr std::uint32_t kRecommendedMinor = 8;

[[nodiscard]] bool outdated(const LibraryVersion& v);

// Order candidate folders newest-DXC-first (SDK name breaks ties).
// Each entry: {folder label, file version or null}. Returns labels sorted.
[[nodiscard]] std::vector<std::string> order_candidates(
    const std::vector<std::pair<std::string, bool>>& has_release);

struct CompileArgs {
  std::string profile;  // e.g. "cs_6_6", "ps_6_6"
  bool optimize_none = false;  // -O0
};

// HLSL > 256 KiB gets -O0 (optimizer superlinear; driver optimizes anyway).
[[nodiscard]] CompileArgs compile_args(const std::string& profile, std::size_t hlsl_bytes);
inline constexpr std::size_t kO0ThresholdBytes = 256u * 1024u;

// Cache key over (source bytes, translator id, DXC version string, profile).
// Demo FNV-1a64 like sb_shader_pipe; production must use a cryptographic hash.
[[nodiscard]] std::string cache_key(const std::string& source, const std::string& translator,
                                    const std::string& dxc_version,
                                    const std::string& profile);

}  // namespace sb::dxc
