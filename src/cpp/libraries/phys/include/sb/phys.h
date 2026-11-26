#pragma once
// Title physical pages in UMA (portable model).
//
// Behavior from the fetched XCL handoff + kernelx.rs:
//   Allocate/Free/MapTitlePhysicalPages in UMA, 64 KiB pages; an allocation
//   is a contiguous UMA block, page number = offset / 64 KiB; mapping
//   consecutive pages returns their UMA address (visible to the GPU, no
//   copy); mapping at a game-chosen address, or scattered pages, is refused
//   with a log (aliasing would need a memory section).
// No VirtualAlloc here: pure page math + contiguity validation for the
// future UMA-backed implementation.

#include <cstdint>
#include <vector>

#include "sb/result.h"

namespace sb::phys {

inline constexpr std::uint64_t kPageBytes = 64ull << 10;
inline constexpr std::size_t kMaxPagesPerMap = 262144;  // 16 GiB / 64 KiB

// Byte offset -> page number (offset must be page aligned).
[[nodiscard]] ValueOr<std::uint64_t> page_number(std::uint64_t byte_offset);
// Page number -> byte offset (saturating validation).
[[nodiscard]] ValueOr<std::uint64_t> page_offset(std::uint64_t page);

// Pages must be non-empty, bounded, and consecutive increasing by 1.
[[nodiscard]] Status validate_consecutive(const std::vector<std::uint64_t>& pages);
// UMA address of a mapped range: uma_base + first_page * 64 KiB.
[[nodiscard]] ValueOr<std::uint64_t> map_address(std::uint64_t uma_base,
                                                 const std::vector<std::uint64_t>& pages);

}  // namespace sb::phys
