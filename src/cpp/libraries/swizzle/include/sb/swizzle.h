#pragma once
// Generic GF(2)-linear swizzle evaluator (portable; no GPU, no tables pasted).
//
// Algorithm facts from the fetched XCL code
// (scratch/code/xcl/crates/xcl/src/gpu/tiling.rs, GPL-2.0-only —
// independent implementation of the observed math, no code copied):
//   offset(x,y,z) = ox[x % bw] ^ oy[y % bh] ^ oz[z % bd]
//                 ^ hx[(x / bw) % hx.len] ^ hy[...] ^ hz[...] ^ base_xor;
//   block = (y / bh) * pitch_blocks + x / bw, pitch_blocks = ceil(w / bw);
//   size(w,h) = bx * by * block_bytes; detile/tile loop every element and
//   copy e bytes at the computed offset (detile reads past `src` as 0).
//   table(n, shift, lo): off[c] = parity(mask & (c << lo)) per address bit:
//     off[c] |= ((popcount((((bits[i] >> shift) & 0xFFFF)) & (c << lo))) & 1) << i.
//   high(l, shift): used = OR of 16-bit masks >> min(l,16);
//     table length = 1 << (32 - leading_zeros(used)) (1 when used == 0).
// The 20 u64 pattern masks themselves (Mesa addrlib MIT tables in XCL
// tiling_tables.rs via gen_tiling.py) are NOT pasted here: callers supply
// the 20 masks for their (mode, elem_log2, pipe config); sb_tiling answers
// which block/mode questions need no tables. XOR-mode row selection
// (group * 5 + elem_log2 into PATTERNS) is documented in sb_tiling.

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "sb/result.h"

namespace sb::swizzle {

// Caller-supplied pattern: one u64 per address bit inside a block
// (XOR of the x/y/z/sample bits it masks), exactly as generated.
struct Masks {
  std::array<std::uint64_t, 20> bits{};
  std::uint32_t count = 0;  // address bits used (block_log2); 1..20
};

// In-block offset tables for one surface (built by build_layout).
struct Layout {
  std::size_t block_w = 0;
  std::size_t block_h = 0;
  std::size_t block_d = 0;
  std::uint32_t block_bytes = 0;
  std::uint32_t base_xor = 0;
  std::vector<std::uint32_t> ox;
  std::vector<std::uint32_t> oy;
  std::vector<std::uint32_t> oz;
  std::vector<std::uint32_t> hx;
  std::vector<std::uint32_t> hy;
  std::vector<std::uint32_t> hz;
};

// One offset table: n entries from `count` masks at (shift, lo).
[[nodiscard]] ValueOr<std::vector<std::uint32_t>> build_table(
    std::size_t n, const Masks& masks, std::uint32_t shift, std::uint32_t lo);

// High-coordinate table length for block-dim log `l` (1 when unused == 0).
[[nodiscard]] ValueOr<std::vector<std::uint32_t>> build_high(
    unsigned l, const Masks& masks, std::uint32_t shift);

// Full layout from block dims + masks (validates powers of two, sizes).
[[nodiscard]] ValueOr<Layout> build_layout(std::size_t bw, std::size_t bh,
                                            std::size_t bd,
                                            std::uint32_t block_bytes,
                                            std::uint32_t base_xor,
                                            const Masks& masks);

// Standard GFX10 RB+ 2D patterns (MIT AMD addrlib data, modes 5/9/10).
//
// The 20-mask tables behind standard_masks_2d live in swizzle_tables.cpp
// with their AMD/MIT provenance note. Only the plain 2D color modes
// 5 (4K_S), 9 (64K_S), 10 (64K_D) are covered, elem_log2 0..4 (pipe group
// is irrelevant for non-XOR modes, as in tiling.rs pattern_bits). Every
// other mode still needs caller-supplied masks via build_layout.
[[nodiscard]] bool has_standard_2d(std::uint32_t mode);
[[nodiscard]] ValueOr<Masks> standard_masks_2d(std::uint32_t mode,
                                               unsigned elem_log2);
// Full Layout::new-equivalent 2D layout (256 B micro block grown evenly,
// block dims + GF(2) tables folded from the standard masks).
[[nodiscard]] ValueOr<Layout> standard_layout_2d(std::uint32_t mode,
                                                 unsigned elem_log2);
// 3D texture class of a mode (tiling.rs Layout::new_3d): Linear (mode 0),
// Thick (4KB_S / 64KB_S(+T) / 4KB_S_X / 64KB_S_X / 64KB_D_X tile x, y, z
// together), Thin (64KB_Z_X / R_X: one 2D surface per depth slice), Invalid
// (a mode 3D textures cannot have).
enum class ThickClass { Linear, Thick, Thin, Invalid };

[[nodiscard]] ThickClass classify_3d(std::uint32_t mode);

// Pattern-table row for (mode class, pipe group, elem_log2): XOR modes use
// group * 5 + elem_log2, plain modes use elem_log2 (tiling.rs pattern_bits).
// Fails when elem_log2 > 4 or the row is outside the table.
[[nodiscard]] ValueOr<std::size_t> pattern_row(bool is_xor, unsigned group,
                                               unsigned elem_log2,
                                               std::size_t row_count);

// Surface helpers (overflow-checked, untrusted dims rejected).
[[nodiscard]] ValueOr<std::pair<std::size_t, std::size_t>> blocks(
    const Layout& layout, std::size_t w, std::size_t h);
[[nodiscard]] ValueOr<std::size_t> byte_size(const Layout& layout,
                                             std::size_t w, std::size_t h);
[[nodiscard]] ValueOr<std::size_t> offset(const Layout& layout, std::size_t x,
                                          std::size_t y, std::size_t z,
                                          std::size_t w);

// Tiled -> linear rows (w*h*elem_bytes); bytes past src read as 0.
// Linear -> tiled (inverse); both bounds-checked.
[[nodiscard]] ValueOr<std::vector<std::uint8_t>> detile(
    const Layout& layout, const std::uint8_t* src, std::size_t src_len,
    std::size_t w, std::size_t h, std::size_t elem_bytes);
[[nodiscard]] ValueOr<std::vector<std::uint8_t>> tile(
    const Layout& layout, const std::uint8_t* linear, std::size_t lin_len,
    std::size_t w, std::size_t h, std::size_t elem_bytes);

}  // namespace sb::swizzle
