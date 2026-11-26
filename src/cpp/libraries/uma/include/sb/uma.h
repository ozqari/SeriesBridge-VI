#pragma once
// Unified-memory aperture window model (portable).
//
// Measured facts from the fetched XCL code
// (scratch/code/xcl/crates/xcl/src/gpu/uma.rs, session 5):
//   GRAIN = 64 KiB (VirtualAlloc granularity); MAX_SIZE = 4096 MiB - 64 KiB
//   (largest region D3D12 opens as one heap; exactly 4 GiB is rejected,
//   partial commit is rejected, opening 4 GiB takes ~0.5 s on RX 9070).
//   WINDOW = 4 GiB; windows at base + k*4GiB; legacy 4 windows, expanded
//   8/16 with heap-backed shaders; base aligned to the aperture; allocations
//   never straddle windows; low 32 bits of a console address = offset in
//   the window (`(addr >> 32) - (base >> 32)` = window index).
// No OS calls here: pure address math + layout validation. The real
// VirtualAlloc + OpenExistingHeapFromAddress wiring lands with D3D12.

#include <cstddef>
#include <cstdint>

#include "sb/result.h"

namespace sb::uma {

inline constexpr std::size_t kGrain = 0x1'0000u;
inline constexpr std::size_t kMaxSize = (4096u << 20u) - kGrain;
inline constexpr std::uint64_t kWindow = 1ull << 32u;
inline constexpr unsigned kMaxWindowsLegacy = 4;
inline constexpr unsigned kMaxWindowsHeap = 16;

// Requested window count must be 4, 8, or 16 (8/16 need heap windows).
[[nodiscard]] Status validate_window_count(unsigned windows, bool heap_windows);

// Base must be a multiple of the 4 GiB window distance.
[[nodiscard]] Status validate_base(std::uint64_t base);

// Total committed bytes must fit windows * MAX_SIZE, be a multiple of the
// 64 KiB grain, and be non-zero.
[[nodiscard]] Status validate_layout(std::uint64_t base, std::size_t total_bytes,
                                     unsigned windows, bool heap_windows);

// Window index + in-window offset for a console address.
[[nodiscard]] ValueOr<unsigned> window_index(std::uint64_t address, std::uint64_t base,
                                             unsigned windows);
[[nodiscard]] constexpr std::uint32_t window_offset(std::uint64_t address) {
  return static_cast<std::uint32_t>(address & 0xFFFF'FFFFull);
}

// An allocation [offset, offset+size) must live inside one window.
[[nodiscard]] Status check_no_straddle(std::uint32_t offset, std::size_t size);

}  // namespace sb::uma
