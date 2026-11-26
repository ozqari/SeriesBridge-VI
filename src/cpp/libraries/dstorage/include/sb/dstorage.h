#pragma once
// Console DirectStorage request/queue shapes (portable parsing, no COM).
//
// Layout facts from the fetched XCL code
// (scratch/code/xcl/crates/xcl/src/hle/dstorage.rs, GPL-2.0-only —
// independent implementation of the observed structs, no code copied;
// interface order observed on Fortnite; Xbox Series X|S dstorage_xs.h):
//   REQUEST_OPTIONS u64 @0 of a 0x48-byte request: bit 0 ZlibDecompress;
//     bits 1..4 BcpackMode (0 none, 1..7 BC1..BC7); bits 5..20 SwizzleMode
//     (0 none, 1..4); bit 21 DestinationIsPhysicalPages; bit 22 SourceType
//     (0 file / 1 memory); bit 23 SourceIsPhysicalPages; bits 24..63
//     reserved (KNOWN_OPTIONS_MASK = (1<<24)-1).
//   Rest of request: destination @8, DestinationPageOffset u16 @0x10,
//     destination size u32 @0x18, source @0x20, file offset u64 (or
//     SourcePageOffset u16) @0x28, source size u32 @0x30, intermediate
//     size u32 @0x34, cancellation tag @0x38, name @0x40.
//   Queue desc (0x18): source type u32 @0 (0 file, 1 memory), capacity
//     u16 @8, priority i8 @10 (-1..2; memory queues 2), name @0x10;
//     Query (0x1C): empty slots u16 @0x18, requests-until-autosubmit
//     u16 @0x1A. ERROR_RECORD_BYTES = 0x290.
//   BCPACK_NAMES: none/BC1/BC2/BC3/BC4/BC5/BC6H/BC7; >= 8 is "mode {m}".
//   Refused at enqueue (counted per mode 0..15): BC2, mode 0, modes > 7;
//     the rANS decoder (sb_bcpack) handles 1,3,4,5,6,7.
// HRESULTs are data facts of the API shape, not behavior.

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "sb/result.h"

namespace sb::dstorage {

inline constexpr std::uint64_t kZlibBit = 1u << 0;
inline constexpr std::uint32_t kBcpackShift = 1;
inline constexpr std::uint64_t kBcpackMask = 0xFu << kBcpackShift;
inline constexpr std::uint32_t kSwizzleShift = 5;
inline constexpr std::uint64_t kSwizzleMask = 0xFFFFu << kSwizzleShift;
inline constexpr std::uint64_t kDestPhysPagesBit = 1u << 21;
inline constexpr std::uint64_t kSourceMemoryBit = 1u << 22;
inline constexpr std::uint64_t kSourcePhysPagesBit = 1u << 23;
inline constexpr std::uint64_t kKnownOptionsMask = (1u64 << 24) - 1;
inline constexpr std::size_t kRequestBytes = 0x48;
inline constexpr std::size_t kErrorRecordBytes = 0x290;
inline constexpr std::size_t kQueueDescBytes = 0x18;
inline constexpr std::size_t kQueryBytes = 0x1C;

// Console error codes (signed 32-bit HRESULT storage).
inline constexpr std::int32_t kE_NotImpl = static_cast<std::int32_t>(0x80004001u);
inline constexpr std::int32_t kE_QueueCapacity =
    static_cast<std::int32_t>(0x89240003u);
inline constexpr std::int32_t kE_EndOfFile =
    static_cast<std::int32_t>(0x89240007u);
inline constexpr std::int32_t kE_QueueClosed =
    static_cast<std::int32_t>(0x89240010u);
inline constexpr std::int32_t kE_Decompression =
    static_cast<std::int32_t>(0x89240030u);
inline constexpr std::int32_t kE_ZlibData =
    static_cast<std::int32_t>(0x89240032u);

struct Options {
  bool zlib = false;
  std::uint8_t bcpack_mode = 0;  // 0 none, 1..7 BCn
  std::uint16_t swizzle_mode = 0;
  bool dest_phys_pages = false;
  bool source_is_memory = false;
  bool source_phys_pages = false;
  std::uint64_t reserved = 0;  // bits 24..63 (must be 0 to be "known")
};

[[nodiscard]] Options parse_options(std::uint64_t raw);
[[nodiscard]] bool options_known(const Options& o);
// The decoder path (sb_bcpack + zlib) can process this BcpackMode.
[[nodiscard]] bool can_process_bcpack(std::uint8_t mode);
[[nodiscard]] std::string bcpack_name(std::uint8_t mode);

struct Request {
  Options options;
  std::uint64_t destination = 0;
  std::uint16_t dest_page_offset = 0;
  std::uint32_t dest_size = 0;
  std::uint64_t source = 0;
  std::uint64_t file_offset = 0;
  std::uint32_t source_size = 0;
  std::uint32_t intermediate_size = 0;
  std::uint64_t cancel_tag = 0;
  std::uint64_t name_ptr = 0;
};

[[nodiscard]] ValueOr<Request> parse_request(const std::uint8_t* bytes,
                                             std::size_t count);

struct QueueDesc {
  std::uint32_t source_type = 0;  // 0 file, 1 memory
  std::uint16_t capacity = 0;
  std::int8_t priority = 0;  // -1..2
  std::uint64_t name_ptr = 0;
};

[[nodiscard]] ValueOr<QueueDesc> parse_queue_desc(const std::uint8_t* bytes,
                                                  std::size_t count);
[[nodiscard]] Status validate_priority(std::int8_t priority,
                                       bool memory_queue);

// Refused-BCPack counters, one slot per mode nibble (report.json dstorage).
struct BcpackRefusals {
  std::array<std::uint64_t, 16> requests{};
  std::array<std::uint64_t, 16> with_zlib{};
  std::array<std::uint64_t, 16> bytes{};
  std::array<std::uint64_t, 16> filled_bytes{};
  std::uint64_t total = 0;
  void note(std::uint8_t mode, bool with_zlib_flag, std::uint64_t byte_count,
            std::uint64_t filled);
};

}  // namespace sb::dstorage
