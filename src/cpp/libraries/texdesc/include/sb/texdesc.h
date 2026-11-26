#pragma once
// GFX10 T# (image descriptor) decode, portable subset.
//
// Bit layout facts from the fetched XCL code
// (scratch/code/xcl/crates/xcl/src/gpu/desc.rs, itself cross-checked
// against AnyPS5 and AMD's GFX10 register docs):
//   address  = ((w0 | ((w1 & 0xFF) << 32)) << 8)   // BASE_ADDRESS in 256 B units
//   format   = (w1 >> 20) & 0x1FF                  // GFX10 IMG_FORMAT
//   width    = (((w1 >> 30) & 3) | ((w2 & 0xFFF) << 2)) + 1
//   height   = ((w2 >> 14) & 0x3FFF) + 1
//   depth    = (w4 & 0x1FFF) + 1                   // 3D depth / array slices
//   type     = w3 >> 28  (8 D1, 9 D2, 10 D3, 11 Cube, 12 D1Array,
//                        13 D2Array, 14 D2Msaa, 15 D2MsaaArray)
//   base_lvl = (w3 >> 12) & 0xF, last_lvl = (w3 >> 16) & 0xF
//   max_mip  = (w5 >> 4) & 0xF, base_array = (w4 >> 16) & 0x1FFF
//   dst_sel  = w3 bits [2:0],[5:3],[8:6],[11:9] (0=0,1=1,4..7=x..w)
//   swizzle  = (w3 >> 20) & 0x1F                   // SW_MODE tiling selector
//   min_lod  = ((w1 >> 8) & 0xFFF) / 256.0         // u4.8
// Format numbers below are the GFX10 IMG_FORMAT values used by XCL's
// dxgi_format(); channel orders follow its RGBA/BGRA + B-first packed notes.
// No Windows/DXGI types here: FormatClass is portable. Full D3D12 resource
// creation (XCL image_d3d12) stays in the future D3D12 backend.

#include <array>
#include <cstdint>

#include "sb/result.h"

namespace sb::texdesc {

enum class ImageType { D1, D2, D3, Cube, D1Array, D2Array, D2Msaa, D2MsaaArray };

enum class FormatClass {
  Unknown,
  Unorm8,
  Snorm8,
  Uint8,
  Sint8,
  Unorm16,
  Snorm16,
  Uint16,
  Sint16,
  Float16,
  UnormShort2,
  FloatShort2,
  Packed10,  // R11G11B10F, R10G10B10A2*
  UnormRGBA8,
  FloatRGBA32,
  Srgb,
  SharedExp,  // R9G9B9E5
  Packed555,  // B5G6R5 / B5G5R5A1 / B4G4R4A4 (B-first)
  BC,         // BC1..BC7 (4x4 blocks)
};

struct ImageDesc {
  std::uint64_t address = 0;
  std::uint32_t format = 0;
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::uint32_t depth = 0;
  ImageType type = ImageType::D2;
  std::uint32_t base_level = 0;
  std::uint32_t last_level = 0;
  std::uint32_t max_mip = 0;
  std::uint32_t base_array = 0;
  std::array<std::uint32_t, 4> dst_sel = {4, 5, 6, 7};
  std::uint32_t swizzle_mode = 0;
  float min_lod = 0.0f;
};

[[nodiscard]] const char* to_string(ImageType type);
[[nodiscard]] const char* to_string(FormatClass fc);

// Decode 8 raw T# dwords. Fails on short input or unknown type nibble.
[[nodiscard]] ValueOr<ImageDesc> decode_tsharp(const std::uint32_t* words, std::size_t count);

// Portable IMG_FORMAT classification (subset attested in XCL desc.rs).
[[nodiscard]] FormatClass classify_format(std::uint32_t img_format);

// DST_SEL component: 0 -> 0, 1 -> 1, 4..7 -> channel, else invalid.
// Mirrors XCL component_mapping's fallback (invalid -> 0).
[[nodiscard]] bool valid_dst_sel(std::uint32_t sel);

// D3D12_ENCODE_SHADER_4_COMPONENT_MAPPING-compatible packing of a T#'s
// DST_SEL over an RGBA (order {0,1,2,3}) or BGRA (order {2,1,0,3}) format.
[[nodiscard]] std::uint32_t component_mapping(const std::array<std::uint32_t, 4>& dst_sel,
                                              bool bgra_order);

// Shape validation subset (no D3D12 limits header here; uses 16384 caps):
// non-zero extents, array/cube/depth rules, mip chain base<=last<=max with
// max <= log2(largest), cube faces multiple of 6.
[[nodiscard]] Status valid_image_shape(const ImageDesc& img);

}  // namespace sb::texdesc
