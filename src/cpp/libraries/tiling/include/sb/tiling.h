#pragma once
// GFX10 tiling geometry foundation (portable; no GPU).
//
// Geometry facts from the fetched XCL code
// (scratch/code/xcl/crates/xcl/src/gpu/tiling.rs):
//   offset(x,y,z) is linear over GF(2): ox[x] ^ oy[y] ^ oz[z]; blocks
//   (256 B / 4 KiB / 64 KiB) lay out row-major; Chain lays out mips.
//   block_log2(mode): 1,2 -> 8 (256 B); 5,6,21,22 -> 12 (4 KiB);
//                     9,10,17,18,24..27 -> 16 (64 KiB); else reserved.
//   Linear (mode 0): rows padded to 256 B, a 256 B "block" one row high.
//   Micro-block growth (elements): elem_log2 -> (w256,h256) in
//     [(4,4),(4,3),(3,3),(3,2),(2,2)]; amp = blk-8;
//     (w_log, h_log) = (w256 + amp/2, h256 + amp - amp/2).
//   base_xor = low bits of the T# address inside one block
//     (base & (block_bytes - 1)), 0 for linear.
//   PipeConfig { pipes_log2, pkrs_log2 }; XOR modes (mode >= 16) take pipe
//   bits from neighbouring coordinates; group() = pipes_log2 +
//   (pkrs_log2 >= 2 ? 2*pkrs_log2 - 2 : 0).
// Full XOR swizzle tables (Mesa addrlib, MIT; XCL tiling_tables.rs via
// gen_tiling.py) are NOT copied here: this library exposes geometry,
// validation, linear offsets, and base_xor. Tiled detile/untiling needs
// those tables and lands after they are ported with attribution.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <tuple>

#include "sb/result.h"

namespace sb::tiling {

struct PipeConfig {
  std::uint32_t pipes_log2 = 0;
  std::uint32_t pkrs_log2 = 0;
};

[[nodiscard]] constexpr bool is_xor_mode(std::uint32_t mode) { return mode >= 16; }
[[nodiscard]] std::optional<std::uint32_t> block_log2(std::uint32_t mode);
[[nodiscard]] constexpr std::size_t block_bytes(std::uint32_t blk_log2) {
  return std::size_t{1} << blk_log2;
}

// (w_log2, h_log2) block extent for tiled modes; nullopt when reserved or
// elem_log2 > 4 (elements over 16 B unsupported, as in XCL Layout::new).
[[nodiscard]] std::optional<std::pair<unsigned, unsigned>> block_extent_log2(
    std::uint32_t mode, unsigned elem_log2);

// Linear-mode (SW_MODE 0) row pitch, in elements (rows padded to 256 B).
[[nodiscard]] ValueOr<std::size_t> linear_pitch_elements(unsigned elem_log2);
// Linear byte offset of (x,y) in a linear surface with the padded pitch.
[[nodiscard]] ValueOr<std::size_t> linear_offset(std::size_t x, std::size_t y,
                                                 unsigned elem_log2);
// Pipe/bank swizzle a T# base address carries: low block bits, else 0.
[[nodiscard]] std::size_t base_xor(std::uint64_t address, std::size_t block_bytes_val,
                                   bool linear);
// PipeConfig group index (addrlib HwlInitGlobalParams m_colorBaseIndex).
[[nodiscard]] unsigned pipe_group(PipeConfig cfg);
// 3D texture class helpers (tiling.rs Layout::new_3d): thick modes tile x, y
// and z together in one block; linear (0) and the thin modes (24, 27) lay out
// each depth slice as a 2D surface. Supported 3D modes are exactly
// {0, 5, 9, 17, 21, 24, 25, 26, 27}; everything else has no 3D layout.
[[nodiscard]] constexpr bool is_thick_3d(std::uint32_t mode) {
  return mode == 5 || mode == 9 || mode == 17 || mode == 21 || mode == 25 ||
         mode == 26;
}
[[nodiscard]] constexpr bool is_3d_supported(std::uint32_t mode) {
  return is_thick_3d(mode) || mode == 0 || mode == 24 || mode == 27;
}
// Thick-block (w, h, d) log2 dims for (mode, elem_log2): 1 KiB micro block
// grown evenly in w, h, d (addrlib Block1K_3d); nullopt for non-thick modes
// or elem_log2 > 4.
[[nodiscard]] std::optional<std::tuple<unsigned, unsigned, unsigned>>
thick_extent_log2(std::uint32_t mode, unsigned elem_log2);
// GFX10 IMG_FORMAT element: (log2 bytes, pixel side; 4 for BCn blocks).
// Nullopt for 96-bit formats and unknown formats (not tiled with these
// patterns).
[[nodiscard]] std::optional<std::pair<unsigned, unsigned>> element(
    std::uint32_t format);

}  // namespace sb::tiling
