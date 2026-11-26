// Standard GFX10 RB+ 2D swizzle patterns: modes 5/9/10 (all elem sizes).
//
// Pattern DATA from AMD addrlib `gfx10SwizzlePattern.h` (Mesa, MIT) via XCL
// `scripts/gen_tiling.py` -> `tiling_tables.rs`
// (scratch/code/xcl/{scripts/gen_tiling.py,crates/xcl/src/gpu/tiling_tables.rs}):
// Copyright (C) 2007-2026 Advanced Micro Devices, Inc., MIT. Used here
// under the same MIT terms. Row selection, block growth, and table folding
// follow XCL `gpu/tiling.rs` `pattern_bits` / `Layout::new` / `from_bits`
// (GPL-2.0-only: independent implementation of the observed math, no code
// copied). Lookup here is deliberately narrow: the three plain 2D color
// modes (4K_S / 64K_S / 64K_D), elem_log2 0..4. XOR modes (16+) and 3D
// thick patterns stay future (caller-supplied masks via sb_swizzle).

#include "sb/swizzle.h"

#include "sb/tiling.h"

namespace sb::swizzle {
namespace {

// Each u64 is one in-block address bit: XOR of the x (bits 0-15),
// y (16-31), z (32-47), sample (48-63) bits it masks.
constexpr std::uint64_t kNibble01[9][8] = {
    {0x1, 0x2, 0x4, 0x8, 0x10000, 0x20000, 0x40000, 0x80000},
    {0x0, 0x1, 0x2, 0x4, 0x10000, 0x20000, 0x40000, 0x8},
    {0x0, 0x0, 0x1, 0x2, 0x10000, 0x20000, 0x40000, 0x4},
    {0x0, 0x0, 0x0, 0x1, 0x10000, 0x20000, 0x2, 0x4},
    {0x0, 0x0, 0x0, 0x0, 0x10000, 0x20000, 0x1, 0x2},
    {0x1, 0x2, 0x4, 0x20000, 0x10000, 0x40000, 0x8, 0x80000},
    {0x0, 0x0, 0x1, 0x2, 0x10000, 0x20000, 0x4, 0x40000},
    {0x0, 0x0, 0x0, 0x1, 0x10000, 0x2, 0x4, 0x20000},
    {0x0, 0x0, 0x0, 0x0, 0x1, 0x10000, 0x2, 0x20000},
};

constexpr std::uint64_t kNibble2[6][4] = {
    {0x0, 0x0, 0x0, 0x0},
    {0x100000, 0x10, 0x200000, 0x20},
    {0x80000, 0x10, 0x100000, 0x20},
    {0x80000, 0x8, 0x100000, 0x10},
    {0x40000, 0x8, 0x80000, 0x10},
    {0x40000, 0x4, 0x80000, 0x8},
};

constexpr std::uint64_t kNibble3[6][4] = {
    {0x0, 0x0, 0x0, 0x0},
    {0x400000, 0x40, 0x800000, 0x80},
    {0x200000, 0x40, 0x400000, 0x80},
    {0x200000, 0x20, 0x400000, 0x40},
    {0x100000, 0x20, 0x200000, 0x40},
    {0x100000, 0x10, 0x200000, 0x20},
};

constexpr std::uint64_t kNibble4[1][4] = {{0x0, 0x0, 0x0, 0x0}};

// [nibble01, nibble2, nibble3, nibble4] per elem_log2 0..4 (plain modes use
// row elem_log2; pipe group is irrelevant, as in tiling.rs pattern_bits).
struct ModeRows {
  std::uint32_t mode;
  std::uint16_t idx[5][4];
};

constexpr ModeRows kModes[3] = {
    {5,
     {{0, 1, 0, 0},
      {1, 2, 0, 0},
      {2, 3, 0, 0},
      {3, 4, 0, 0},
      {4, 5, 0, 0}}},
    {9,
     {{0, 1, 1, 0},
      {1, 2, 2, 0},
      {2, 3, 3, 0},
      {3, 4, 4, 0},
      {4, 5, 5, 0}}},
    {10,
     {{5, 1, 1, 0},
      {1, 2, 2, 0},
      {6, 3, 3, 0},
      {7, 4, 4, 0},
      {8, 5, 5, 0}}},
};

const ModeRows* find_mode(std::uint32_t mode) {
  for (const auto& m : kModes) {
    if (m.mode == mode) return &m;
  }
  return nullptr;
}

}  // namespace

bool has_standard_2d(std::uint32_t mode) { return find_mode(mode) != nullptr; }

ValueOr<Masks> standard_masks_2d(std::uint32_t mode, unsigned elem_log2) {
  const ModeRows* m = find_mode(mode);
  if (m == nullptr) {
    return ValueOr<Masks>::Err("no standard 2D pattern for this mode");
  }
  if (elem_log2 > 4) {
    return ValueOr<Masks>::Err("element size over 16 B");
  }
  auto blk = sb::tiling::block_log2(mode);
  if (!blk.has_value() || blk.value() > 20) {
    return ValueOr<Masks>::Err("bad block size for mode");
  }
  Masks out;
  out.count = blk.value();
  const std::uint16_t* idx = m->idx[elem_log2];
  for (int i = 0; i < 8; ++i) out.bits[i] = kNibble01[idx[0]][i];
  for (int i = 0; i < 4; ++i) out.bits[8 + i] = kNibble2[idx[1]][i];
  for (int i = 0; i < 4; ++i) out.bits[12 + i] = kNibble3[idx[2]][i];
  for (int i = 0; i < 4; ++i) out.bits[16 + i] = kNibble4[idx[3]][i];
  return ValueOr<Masks>::Of(out);
}

ValueOr<Layout> standard_layout_2d(std::uint32_t mode, unsigned elem_log2) {
  if (elem_log2 > 4) {
    return ValueOr<Layout>::Err("element size over 16 B");
  }
  auto masks = standard_masks_2d(mode, elem_log2);
  if (!masks.ok()) {
    return ValueOr<Layout>::Err(masks.status().message());
  }
  auto blk = sb::tiling::block_log2(mode);
  if (!blk.has_value()) {
    return ValueOr<Layout>::Err("no block size for mode");
  }
  // 256 B micro block grown evenly both ways (tiling.rs Layout::new).
  constexpr unsigned kMicro[5][2] = {{4, 4}, {4, 3}, {3, 3}, {3, 2}, {2, 2}};
  const unsigned amp = blk.value() - 8;
  const std::size_t bw =
      std::size_t{1} << (kMicro[elem_log2][0] + amp / 2);
  const std::size_t bh =
      std::size_t{1} << (kMicro[elem_log2][1] + amp - amp / 2);
  return build_layout(bw, bh, 1, 1u << blk.value(), 0, masks.value());
}

}  // namespace sb::swizzle
