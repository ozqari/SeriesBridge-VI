#pragma once
// BCPack front door: mode table + request validation (portable, no rANS).
//
// Front-door facts from the fetched XCL code
// (scratch/code/xcl/crates/xcl/src/hle/bcpack/mod.rs, GPL-2.0-only —
// independent implementation of the observed checks, no code copied):
//   block_size(mode): 1|4 -> 8 B; 3|5|6|7 -> 16 B; else unsupported
//     (BC2 has no lane layout; BC1/BC3/BC4/BC5/BC6H/BC7 decode).
//   decode(mode, out_len): Unsupported for unknown mode; OutputSize when
//     out_len == 0 or not a whole number of blocks.
//   Error::kind(): "unsupported" / "output size" / "decode".
// The rANS lane unpack itself (VIctory port + tables from
// gen_bcpack_victory_tables.py) is future work; parity vectors live in
// tests/data/bcpack/*.bin + *.lanes as the oracle when it lands.

#include <cstddef>
#include <cstdint>
#include <optional>

#include "sb/result.h"

namespace sb::bcpack {

enum class ErrorKind { None, Unsupported, OutputSize, Decode };

[[nodiscard]] std::optional<std::size_t> block_size(std::uint8_t mode);
[[nodiscard]] bool can_decode(std::uint8_t mode);
[[nodiscard]] const char* kind_string(ErrorKind kind);

// Validate a decode request (mode + output size). Ok means the request is
// well-formed; the byte stream still needs the lane decoder.
[[nodiscard]] Status validate_decode(std::uint8_t mode, std::size_t out_len);

}  // namespace sb::bcpack
