// GFX10 T# decode + format classification + shape checks.
// Bit positions are hardware facts (see header provenance); logic is an
// independent implementation operating on caller-provided dwords only.

#include "sb/texdesc.h"

namespace sb::texdesc {

const char* to_string(ImageType type) {
  switch (type) {
    case ImageType::D1:
      return "1D";
    case ImageType::D2:
      return "2D";
    case ImageType::D3:
      return "3D";
    case ImageType::Cube:
      return "Cube";
    case ImageType::D1Array:
      return "1DArray";
    case ImageType::D2Array:
      return "2DArray";
    case ImageType::D2Msaa:
      return "2DMsaa";
    case ImageType::D2MsaaArray:
      return "2DMsaaArray";
  }
  return "unknown";
}

const char* to_string(FormatClass fc) {
  switch (fc) {
    case FormatClass::Unknown:
      return "unknown";
    case FormatClass::Unorm8:
      return "unorm8";
    case FormatClass::Snorm8:
      return "snorm8";
    case FormatClass::Uint8:
      return "uint8";
    case FormatClass::Sint8:
      return "sint8";
    case FormatClass::Unorm16:
      return "unorm16";
    case FormatClass::Snorm16:
      return "snorm16";
    case FormatClass::Uint16:
      return "uint16";
    case FormatClass::Sint16:
      return "sint16";
    case FormatClass::Float16:
      return "float16";
    case FormatClass::UnormShort2:
      return "unorm-short2";
    case FormatClass::FloatShort2:
      return "float-short2";
    case FormatClass::Packed10:
      return "packed10";
    case FormatClass::UnormRGBA8:
      return "unorm-rgba8";
    case FormatClass::FloatRGBA32:
      return "float-rgba32";
    case FormatClass::Srgb:
      return "srgb";
    case FormatClass::SharedExp:
      return "shared-exp";
    case FormatClass::Packed555:
      return "packed555";
    case FormatClass::BC:
      return "bc";
  }
  return "unknown";
}

ValueOr<ImageDesc> decode_tsharp(const std::uint32_t* words, std::size_t count) {
  if (words == nullptr && count != 0) {
    return ValueOr<ImageDesc>::Err("null descriptor");
  }
  if (count < 8) {
    return ValueOr<ImageDesc>::Err("T# needs 8 dwords");
  }
  const std::uint32_t w0 = words[0], w1 = words[1], w2 = words[2], w3 = words[3];
  const std::uint32_t w4 = words[4], w5 = words[5];
  ImageDesc img;
  switch (w3 >> 28u) {
    case 8:
      img.type = ImageType::D1;
      break;
    case 9:
      img.type = ImageType::D2;
      break;
    case 10:
      img.type = ImageType::D3;
      break;
    case 11:
      img.type = ImageType::Cube;
      break;
    case 12:
      img.type = ImageType::D1Array;
      break;
    case 13:
      img.type = ImageType::D2Array;
      break;
    case 14:
      img.type = ImageType::D2Msaa;
      break;
    case 15:
      img.type = ImageType::D2MsaaArray;
      break;
    default:
      return ValueOr<ImageDesc>::Err("unknown image type nibble");
  }
  img.address = ((static_cast<std::uint64_t>(w0) | ((static_cast<std::uint64_t>(w1 & 0xFFu)) << 32u))
                 << 8u);
  img.format = (w1 >> 20u) & 0x1FFu;
  img.width = (((w1 >> 30u) & 3u) | ((w2 & 0xFFFu) << 2u)) + 1u;
  img.height = ((w2 >> 14u) & 0x3FFFu) + 1u;
  img.depth = (w4 & 0x1FFFu) + 1u;
  img.base_level = (w3 >> 12u) & 0xFu;
  img.last_level = (w3 >> 16u) & 0xFu;
  img.max_mip = (w5 >> 4u) & 0xFu;
  img.base_array = (w4 >> 16u) & 0x1FFFu;
  img.dst_sel = {w3 & 7u, (w3 >> 3u) & 7u, (w3 >> 6u) & 7u, (w3 >> 9u) & 7u};
  img.swizzle_mode = (w3 >> 20u) & 0x1Fu;
  img.min_lod = static_cast<float>((w1 >> 8u) & 0xFFFu) / 256.0f;
  return ValueOr<ImageDesc>::Of(img);
}

FormatClass classify_format(std::uint32_t f) {
  switch (f) {
    case 14:
    case 56:
      return FormatClass::UnormRGBA8;
    case 1:
    case 7:
      return FormatClass::Unorm8;
    case 2:
    case 8:
      return FormatClass::Snorm8;
    case 5:
      return FormatClass::Uint8;
    case 6:
      return FormatClass::Sint8;
    case 11:
      return FormatClass::Uint16;
    case 12:
      return FormatClass::Sint16;
    case 13:
      return FormatClass::Float16;
    case 23:
      return FormatClass::UnormShort2;
    case 29:
      return FormatClass::FloatShort2;
    case 36:
    case 50:
    case 54:
      return FormatClass::Packed10;
    case 20:
    case 21:
    case 27:
    case 28:
    case 62:
    case 63:
    case 64:
    case 65:
    case 66:
    case 69:
    case 70:
    case 71:
    case 72:
    case 73:
    case 74:
    case 75:
    case 76:
    case 77:
      // Integer/float multi-channel (exact DXGI mapping in XCL desc.rs).
      return f >= 62 ? FormatClass::FloatRGBA32 : FormatClass::UnormRGBA8;
    case 130:
    case 170:
    case 172:
    case 174:
    case 182:
      return FormatClass::Srgb;
    case 132:
      return FormatClass::SharedExp;
    case 133:
    case 134:
    case 136:
      return FormatClass::Packed555;
    case 169:
    case 171:
    case 173:
    case 175:
    case 176:
    case 177:
    case 178:
    case 179:
    case 180:
    case 181:
      return FormatClass::BC;
    default:
      break;
  }
  // Remaining attested values from XCL's table map to the generic classes
  // above; anything else is unknown here (not a claim about the hardware).
  if (f == 15 || f == 18 || f == 19 || f == 22 || f == 24 || f == 57 || f == 60 || f == 61) {
    return FormatClass::UnormRGBA8;
  }
  return FormatClass::Unknown;
}

bool valid_dst_sel(std::uint32_t sel) {
  return sel <= 1u || (sel >= 4u && sel <= 7u);
}

std::uint32_t component_mapping(const std::array<std::uint32_t, 4>& dst_sel, bool bgra_order) {
  const std::uint32_t order[4] = {bgra_order ? 2u : 0u, 1u, bgra_order ? 0u : 2u, 3u};
  auto src = [&](std::uint32_t sel) -> std::uint32_t {
    switch (sel) {
      case 0:
        return 0u;  // FORCE_VALUE_0
      case 1:
        return 1u;  // FORCE_VALUE_1
      case 4:
      case 5:
      case 6:
      case 7:
        return order[sel - 4u] + 2u;  // room for the two forced values
      default:
        return 0u;
    }
  };
  return src(dst_sel[0]) | (src(dst_sel[1]) << 3u) | (src(dst_sel[2]) << 6u) |
         (src(dst_sel[3]) << 9u) | (1u << 12u);
}

Status valid_image_shape(const ImageDesc& img) {
  constexpr std::uint32_t kCap = 16384;
  if (img.width == 0 || img.width > kCap) {
    return Status::Fail("width out of range");
  }
  const bool is_1d =
      img.type == ImageType::D1 || img.type == ImageType::D1Array;
  if (!is_1d && (img.height == 0 || img.height > kCap)) {
    return Status::Fail("height out of range");
  }
  const bool is_array = img.type == ImageType::D1Array || img.type == ImageType::D2Array ||
                        img.type == ImageType::D2MsaaArray || img.type == ImageType::Cube;
  if (is_array && (img.depth == 0 || img.base_array >= img.depth)) {
    return Status::Fail("bad array range");
  }
  if (img.type == ImageType::D3 && img.depth == 0) {
    return Status::Fail("bad 3D depth");
  }
  if (img.type == ImageType::Cube) {
    const std::uint32_t faces =
        img.depth >= img.base_array ? img.depth - img.base_array : 0;
    if (faces == 0 || faces % 6u != 0) {
      return Status::Fail("cube faces must be a non-zero multiple of 6");
    }
  }
  if (!(img.base_level <= img.last_level && img.last_level <= img.max_mip)) {
    return Status::Fail("bad mip chain");
  }
  std::uint32_t largest = img.width;
  if (!is_1d) {
    largest = largest > img.height ? largest : img.height;
  }
  if (img.type == ImageType::D3 && img.depth > largest) {
    largest = img.depth;
  }
  unsigned highest = 0;
  for (std::uint32_t v = largest; v > 1; v >>= 1u) {
    ++highest;
  }
  if (img.max_mip > highest) {
    return Status::Fail("max mip exceeds largest extent");
  }
  return Status::Ok();
}

}  // namespace sb::texdesc
