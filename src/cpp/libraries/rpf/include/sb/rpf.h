#pragma once
// Packed-archive (RPF9) shader-record scanner (portable, read-only).
//
// Record-layout facts from the fetched XCL code
// (scratch/code/xcl/crates/xcl/src/gpu/pack.rs, GPL-2.0-only —
// independent implementation of the observed format, no code copied):
//   RPF9 packs ("9FPR" magic) store shaders as plain records:
//     u8 len | name[len-1] | 0x00 | u8 flag | u32 csize | u32 unk |
//     u32 csize | u32 usize | deflate-raw[csize]
//   len >= 4; name[0] alphabetic or '_'; name[1..] alnum / '_' / ':'
//   (effect-qualified names like effect:CS_Foo); c1 == c2, c1 in
//   (0, 16 MiB), u in (0, 64 MiB); resume after an accepted payload so a
//   name byte equal to the distance-to-terminator (alias suffix) is skipped.
//   name_stage(): stage prefix of the rsplit(':') tail's first 2 upper
//   letters in {PS,VS,MS,GS,CS,HS,DS,AS}.
//   inflate_nodynamic(): stored + fixed-Huffman raw-deflate decoder over
//   r.data[r.csize]; dynamic blocks refused (full decoder = miniz_oxide
//   upstream), output must equal r.usize.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "sb/result.h"

namespace sb::rpf {

inline constexpr std::uint8_t kMagic[4] = {'9', 'F', 'P', 'R'};
inline constexpr std::size_t kMaxCSize = 16u << 20;
inline constexpr std::size_t kMaxUSize = 64u << 20;

struct Record {
  std::string name;
  std::size_t offset = 0;  // record's length byte
  std::uint8_t flag = 0;
  std::size_t data = 0;  // raw deflate stream offset
  std::size_t csize = 0;
  std::size_t usize = 0;
};

// Find shader records in `bytes` starting at `from` (clamped).
[[nodiscard]] ValueOr<std::vector<Record>> scan(const std::uint8_t* bytes,
                                                std::size_t count,
                                                std::size_t from = 0);

// Stage prefix of a shader name ("PS_Foo" -> "PS",
// "effect:CS_Foo" -> "CS"); nullopt when unknown.
[[nodiscard]] std::optional<std::string> name_stage(const std::string& name);

// Raw-deflate decoder for record payloads: stored (BTYPE 00) + fixed
// Huffman (BTYPE 01) blocks only, per RFC 1951 §3.2:
//   stored: byte-align, LEN/NLEN complement, LEN literal bytes.
//   fixed: canonical codes (lit 0-143:8 / 144-255:9 / 256-279:7 /
//     280-287:8; dist 5-bit) + length/distance base+extra tables.
// Dynamic blocks (BTYPE 10) are REFUSED — the full decoder (miniz_oxide
// upstream) is future work — as are reserved blocks (BTYPE 11) and any
// truncation, bad code/distance, or overrun. Inflates the record's
// [data, data+csize) stream; the output must be exactly r.usize bytes
// (the upstream size-mismatch rejection), with r.usize in 1..kMaxUSize.
// All offsets are bounds-checked; integer-only; no exceptions.
[[nodiscard]] ValueOr<std::vector<std::uint8_t>> inflate_nodynamic(
    const std::uint8_t* bytes, std::size_t count, const Record& r);

}  // namespace sb::rpf
