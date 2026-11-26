#pragma once
// XMA table-descriptor facts (portable; NO coefficient data copied).
//
// Structural facts from the fetched XCL code
// (scratch/code/xcl/crates/xcl/src/hle/xma2/tables.rs, whose tables are
// ported from FFmpeg libavcodec/wmaprodata.h LGPL-2.1+ — the DATA stays
// there; only counts/shapes/rules are recorded here):
//   CRITICAL_FREQ: 28 edges splitting the spectrum into scale-factor bands.
//   SCALE_TABLE: 121 (symbol, bit_length) entries, MAXBITS 19, values
//     applied with offset -60 (decoded = symbol - 60).
//   SCALE_RL_TABLE: 120 entries, MAXBITS 21, with parallel RUN and LEVEL
//     arrays of the same length (zero-terminated runs + level classes).
//   COEF0: 272 lengths + 272 symbols, MAXBITS 21.
//   COEF1: 244 (symbol, bit_length) entries, MAXBITS 22.
// A decoder brings its own LGPL-compatible tables; this library validates
// descriptors and maps frequencies to bands over caller-supplied edges.

#include <cstddef>
#include <cstdint>
#include <optional>

#include "sb/result.h"

namespace sb::xma {

inline constexpr std::size_t kBandEdges = 28;
inline constexpr std::size_t kScaleCount = 121;
inline constexpr unsigned kScaleMaxBits = 19;
inline constexpr int kScaleOffset = -60;
inline constexpr std::size_t kScaleRlCount = 120;
inline constexpr unsigned kScaleRlMaxBits = 21;
inline constexpr std::size_t kCoef0Count = 272;
inline constexpr unsigned kCoef0MaxBits = 21;
inline constexpr std::size_t kCoef1Count = 244;
inline constexpr unsigned kCoef1MaxBits = 22;

// Band index of freq_hz over 28 ascending caller-supplied edges
// (edges[i] = top of band i): clamps to [0, 27].
[[nodiscard]] ValueOr<std::size_t> band_index(const std::uint16_t* edges,
                                              std::size_t edge_count,
                                              std::uint16_t freq_hz);
// DPCM scale value rule: decoded = symbol + offset(-60).
[[nodiscard]] int scale_value(std::uint8_t symbol);
// (symbol, bit_length) entry validation against a table's MAXBITS.
[[nodiscard]] Status validate_entry(std::uint64_t symbol,
                                    unsigned bit_length, unsigned max_bits,
                                    std::uint64_t symbol_count);
// Parallel run/level arrays must match the table length.
[[nodiscard]] Status validate_parallel(std::size_t table_len,
                                       std::size_t aux_len);

}  // namespace sb::xma
