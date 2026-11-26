// GF(2)-linear swizzle evaluator: table construction + offset/size/detile.

#include "sb/swizzle.h"

#include <limits>

namespace sb::swizzle {
namespace {

bool is_pow2(std::size_t v) { return v != 0 && (v & (v - 1)) == 0; }

unsigned popcount32(std::uint32_t v) {
  unsigned c = 0;
  while (v != 0) {
    c += v & 1u;
    v >>= 1;
  }
  return c;
}

unsigned clz32(std::uint32_t v) {
  if (v == 0) return 32;
  unsigned n = 0;
  for (int k = 31; k >= 0; --k) {
    if ((v >> k) & 1u) break;
    ++n;
  }
  return n;
}

unsigned ctz32(std::uint32_t v) {
  unsigned n = 0;
  while (n < 32 && ((v >> n) & 1u) == 0) ++n;
  return n;
}

}  // namespace

ValueOr<std::vector<std::uint32_t>> build_table(std::size_t n,
                                                const Masks& masks,
                                                std::uint32_t shift,
                                                std::uint32_t lo) {
  if (masks.count == 0 || masks.count > 20) {
    return ValueOr<std::vector<std::uint32_t>>::Err("mask count out of range");
  }
  if (shift > 48 || lo > 16) {
    return ValueOr<std::vector<std::uint32_t>>::Err("shift/lo out of range");
  }
  if (n == 0 || n > 65536) {
    return ValueOr<std::vector<std::uint32_t>>::Err("table size out of range");
  }
  std::vector<std::uint32_t> out;
  out.reserve(n);
  for (std::size_t c = 0; c < n; ++c) {
    std::uint32_t off = 0;
    for (std::uint32_t i = 0; i < masks.count; ++i) {
      const auto mask =
          static_cast<std::uint32_t>((masks.bits[i] >> shift) & 0xFFFFu);
      const std::uint64_t coord =
          (lo >= 64) ? 0 : (static_cast<std::uint64_t>(c) << lo);
      const std::uint32_t masked =
          mask & static_cast<std::uint32_t>(coord & 0xFFFFFFFFu);
      off |= (popcount32(masked) & 1u) << i;
    }
    out.push_back(off);
  }
  return ValueOr<std::vector<std::uint32_t>>::Of(std::move(out));
}

ValueOr<std::vector<std::uint32_t>> build_high(unsigned l, const Masks& masks,
                                               std::uint32_t shift) {
  if (masks.count == 0 || masks.count > 20) {
    return ValueOr<std::vector<std::uint32_t>>::Err("mask count out of range");
  }
  if (shift > 48 || l > 32) {
    return ValueOr<std::vector<std::uint32_t>>::Err("shift/dim out of range");
  }
  const unsigned cut = l < 16 ? l : 16;
  std::uint32_t used = 0;
  for (std::uint32_t i = 0; i < masks.count; ++i) {
    used |= (static_cast<std::uint32_t>((masks.bits[i] >> shift) & 0xFFFFu) >>
             cut);
  }
  std::size_t n = 1;
  if (used != 0) {
    n = std::size_t{1} << (32 - clz32(used));
  }
  return build_table(n, masks, shift, l);
}

ValueOr<Layout> build_layout(std::size_t bw, std::size_t bh, std::size_t bd,
                             std::uint32_t block_bytes,
                             std::uint32_t base_xor, const Masks& masks) {
  if (!is_pow2(bw) || !is_pow2(bh) || !is_pow2(bd) || bw == 0 || bh == 0 ||
      bd == 0 || bw > 4096 || bh > 4096 || bd > 256) {
    return ValueOr<Layout>::Err("block dims must be powers of two in range");
  }
  if (block_bytes != 256 && block_bytes != 4096 && block_bytes != 65536) {
    return ValueOr<Layout>::Err("block bytes must be 256/4096/65536");
  }
  if (masks.count == 0 || masks.count > 20) {
    return ValueOr<Layout>::Err("mask count out of range");
  }
  auto wl = ctz32(static_cast<std::uint32_t>(bw));
  auto hl = ctz32(static_cast<std::uint32_t>(bh));
  auto dl = ctz32(static_cast<std::uint32_t>(bd));
  auto ox = build_table(bw, masks, 0, 0);
  auto oy = build_table(bh, masks, 16, 0);
  auto oz = build_table(bd, masks, 32, 0);
  auto hx = build_high(wl, masks, 0);
  auto hy = build_high(hl, masks, 16);
  auto hz = build_high(dl, masks, 32);
  if (!ox.ok() || !oy.ok() || !oz.ok() || !hx.ok() || !hy.ok() || !hz.ok()) {
    return ValueOr<Layout>::Err("table build failed");
  }
  Layout layout;
  layout.block_w = bw;
  layout.block_h = bh;
  layout.block_d = bd;
  layout.block_bytes = block_bytes;
  layout.base_xor = base_xor;
  layout.ox = std::move(ox).value();
  layout.oy = std::move(oy).value();
  layout.oz = std::move(oz).value();
  layout.hx = std::move(hx).value();
  layout.hy = std::move(hy).value();
  layout.hz = std::move(hz).value();
  return ValueOr<Layout>::Of(std::move(layout));
}

ValueOr<std::pair<std::size_t, std::size_t>> blocks(const Layout& layout,
                                                    std::size_t w,
                                                    std::size_t h) {
  if (layout.block_w == 0 || layout.block_h == 0) {
    return ValueOr<std::pair<std::size_t, std::size_t>>::Err("empty layout");
  }
  if (w > 262144 || h > 262144) {
    return ValueOr<std::pair<std::size_t, std::size_t>>::Err(
        "surface too large");
  }
  const std::size_t bx = (w + layout.block_w - 1) / layout.block_w;
  const std::size_t by = (h + layout.block_h - 1) / layout.block_h;
  return ValueOr<std::pair<std::size_t, std::size_t>>::Of({bx, by});
}

ValueOr<std::size_t> byte_size(const Layout& layout, std::size_t w,
                               std::size_t h) {
  auto b = blocks(layout, w, h);
  if (!b.ok()) {
    return ValueOr<std::size_t>::Err(b.status().message());
  }
  const auto [bx, by] = b.value();
  if (bx != 0 && by > std::numeric_limits<std::size_t>::max() / bx) {
    return ValueOr<std::size_t>::Err("block grid overflows");
  }
  const std::size_t n = bx * by;
  if (n != 0 &&
      layout.block_bytes > std::numeric_limits<std::size_t>::max() / n) {
    return ValueOr<std::size_t>::Err("surface size overflows");
  }
  return ValueOr<std::size_t>::Of(n * layout.block_bytes);
}

ValueOr<std::size_t> offset(const Layout& layout, std::size_t x, std::size_t y,
                            std::size_t z, std::size_t w) {
  if (layout.ox.empty() || layout.oy.empty() || layout.oz.empty() ||
      layout.hx.empty() || layout.hy.empty() || layout.hz.empty()) {
    return ValueOr<std::size_t>::Err("empty layout");
  }
  if (x >= 262144 || y >= 262144 || z >= 256 || w == 0 || w > 262144) {
    return ValueOr<std::size_t>::Err("coordinate out of range");
  }
  const std::size_t pitch_blocks = (w + layout.block_w - 1) / layout.block_w;
  const std::size_t block =
      (y / layout.block_h) * pitch_blocks + x / layout.block_w;
  const std::uint32_t in_block =
      layout.ox[x % layout.block_w] ^ layout.oy[y % layout.block_h] ^
      layout.oz[z % layout.block_d] ^
      layout.hx[(x / layout.block_w) % layout.hx.size()] ^
      layout.hy[(y / layout.block_h) % layout.hy.size()] ^
      layout.hz[(z / layout.block_d) % layout.hz.size()] ^ layout.base_xor;
  if (block != 0 &&
      layout.block_bytes >
          std::numeric_limits<std::size_t>::max() / block) {
    return ValueOr<std::size_t>::Err("block offset overflows");
  }
  const std::size_t base = block * layout.block_bytes;
  if (in_block >
      std::numeric_limits<std::size_t>::max() - base) {
    return ValueOr<std::size_t>::Err("offset overflows");
  }
  return ValueOr<std::size_t>::Of(base + in_block);
}

ValueOr<std::vector<std::uint8_t>> detile(const Layout& layout,
                                          const std::uint8_t* src,
                                          std::size_t src_len, std::size_t w,
                                          std::size_t h,
                                          std::size_t elem_bytes) {
  if (src == nullptr && (w != 0 && h != 0)) {
    return ValueOr<std::vector<std::uint8_t>>::Err("null source");
  }
  if (elem_bytes == 0 || elem_bytes > 16 || w > 262144 || h > 262144) {
    return ValueOr<std::vector<std::uint8_t>>::Err("dims out of range");
  }
  if (w != 0 && h > std::numeric_limits<std::size_t>::max() / w) {
    return ValueOr<std::vector<std::uint8_t>>::Err("surface too large");
  }
  if (elem_bytes != 0 &&
      w * h > std::numeric_limits<std::size_t>::max() / elem_bytes) {
    return ValueOr<std::vector<std::uint8_t>>::Err("surface too large");
  }
  std::vector<std::uint8_t> out(w * h * elem_bytes, 0);
  for (std::size_t y = 0; y < h; ++y) {
    for (std::size_t x = 0; x < w; ++x) {
      auto o = offset(layout, x, y, 0, w);
      if (!o.ok()) {
        return ValueOr<std::vector<std::uint8_t>>::Err(o.status().message());
      }
      const std::size_t off = o.value();
      if (off + elem_bytes <= src_len) {
        const std::size_t d = (y * w + x) * elem_bytes;
        for (std::size_t k = 0; k < elem_bytes; ++k) out[d + k] = src[off + k];
      }
    }
  }
  return ValueOr<std::vector<std::uint8_t>>::Of(std::move(out));
}

ValueOr<std::vector<std::uint8_t>> tile(const Layout& layout,
                                        const std::uint8_t* linear,
                                        std::size_t lin_len, std::size_t w,
                                        std::size_t h,
                                        std::size_t elem_bytes) {
  if (linear == nullptr && (w != 0 && h != 0)) {
    return ValueOr<std::vector<std::uint8_t>>::Err("null source");
  }
  if (elem_bytes == 0 || elem_bytes > 16) {
    return ValueOr<std::vector<std::uint8_t>>::Err("element size out of range");
  }
  auto size = byte_size(layout, w, h);
  if (!size.ok()) {
    return ValueOr<std::vector<std::uint8_t>>::Err(size.status().message());
  }
  if (w != 0 && h != 0 && elem_bytes != 0 &&
      w > (std::numeric_limits<std::size_t>::max() / h) / elem_bytes) {
    return ValueOr<std::vector<std::uint8_t>>::Err("surface too large");
  }
  if (lin_len < w * h * elem_bytes) {
    return ValueOr<std::vector<std::uint8_t>>::Err("linear input too short");
  }
  std::vector<std::uint8_t> out(size.value(), 0);
  for (std::size_t y = 0; y < h; ++y) {
    for (std::size_t x = 0; x < w; ++x) {
      auto o = offset(layout, x, y, 0, w);
      if (!o.ok()) {
        return ValueOr<std::vector<std::uint8_t>>::Err(o.status().message());
      }
      const std::size_t off = o.value();
      if (off + elem_bytes > out.size()) {
        return ValueOr<std::vector<std::uint8_t>>::Err("tiled offset escapes");
      }
      const std::size_t s = (y * w + x) * elem_bytes;
      for (std::size_t k = 0; k < elem_bytes; ++k) out[off + k] = linear[s + k];
    }
  }
  return ValueOr<std::vector<std::uint8_t>>::Of(std::move(out));
}

ThickClass classify_3d(std::uint32_t mode) {
  if (mode == 0) return ThickClass::Linear;
  switch (mode) {
    case 5:
    case 9:
    case 17:
    case 21:
    case 25:
    case 26:
      return ThickClass::Thick;
    case 24:
    case 27:
      return ThickClass::Thin;
    default:
      return ThickClass::Invalid;
  }
}

ValueOr<std::size_t> pattern_row(bool is_xor, unsigned group,
                                 unsigned elem_log2,
                                 std::size_t row_count) {
  if (elem_log2 > 4) {
    return ValueOr<std::size_t>::Err("element size over 16 B");
  }
  const std::size_t row =
      (is_xor ? static_cast<std::size_t>(group) * 5 : 0) + elem_log2;
  if (row >= row_count) {
    return ValueOr<std::size_t>::Err("no pattern for this layout");
  }
  return ValueOr<std::size_t>::Of(row);
}

}  // namespace sb::swizzle
