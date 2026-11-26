// Tiling geometry: block sizes, linear pitch/offsets, base_xor, pipe group.

#include "sb/tiling.h"

namespace sb::tiling {

std::optional<std::uint32_t> block_log2(std::uint32_t mode) {
  switch (mode) {
    case 1:
    case 2:
      return 8;
    case 5:
    case 6:
    case 21:
    case 22:
      return 12;
    case 9:
    case 10:
    case 17:
    case 18:
    case 24:
    case 25:
    case 26:
    case 27:
      return 16;
    default:
      return std::nullopt;
  }
}

std::optional<std::pair<unsigned, unsigned>> block_extent_log2(std::uint32_t mode,
                                                               unsigned elem_log2) {
  if (elem_log2 > 4) {
    return std::nullopt;
  }
  const auto blk = block_log2(mode);
  if (!blk.has_value()) {
    return std::nullopt;
  }
  constexpr unsigned kW[5] = {4, 4, 3, 3, 2};
  constexpr unsigned kH[5] = {4, 3, 3, 2, 2};
  const unsigned amp = *blk - 8;
  return std::pair<unsigned, unsigned>{kW[elem_log2] + amp / 2, kH[elem_log2] + amp - amp / 2};
}

ValueOr<std::size_t> linear_pitch_elements(unsigned elem_log2) {
  if (elem_log2 > 4) {
    return ValueOr<std::size_t>::Err("element size over 16 B");
  }
  return ValueOr<std::size_t>::Of(std::size_t{256} >> elem_log2);
}

ValueOr<std::size_t> linear_offset(std::size_t x, std::size_t y, unsigned elem_log2) {
  auto pitch = linear_pitch_elements(elem_log2);
  if (!pitch.ok()) {
    return pitch;
  }
  if (x >= pitch.value() * 1024 || y >= 16384) {
    return ValueOr<std::size_t>::Err("coordinate out of range");
  }
  const std::size_t elem_bytes = std::size_t{1} << elem_log2;
  if (x > (~std::size_t{0} - y * pitch.value() * elem_bytes) / elem_bytes) {
    return ValueOr<std::size_t>::Err("offset overflows");
  }
  return ValueOr<std::size_t>::Of((y * pitch.value() + x) * elem_bytes);
}

std::size_t base_xor(std::uint64_t address, std::size_t block_bytes_val, bool linear) {
  if (linear || block_bytes_val == 0) {
    return 0;
  }
  return static_cast<std::size_t>(address & (block_bytes_val - 1));
}

unsigned pipe_group(PipeConfig cfg) {
  return cfg.pipes_log2 + (cfg.pkrs_log2 >= 2 ? 2 * cfg.pkrs_log2 - 2 : 0);
}

std::optional<std::tuple<unsigned, unsigned, unsigned>> thick_extent_log2(
    std::uint32_t mode, unsigned elem_log2) {
  if (elem_log2 > 4 || !is_thick_3d(mode)) {
    return std::nullopt;
  }
  const auto blk = block_log2(mode);
  if (!blk.has_value()) {
    return std::nullopt;
  }
  constexpr unsigned kW[5] = {4, 3, 3, 3, 2};
  constexpr unsigned kH[5] = {3, 3, 3, 2, 2};
  constexpr unsigned kD[5] = {3, 3, 2, 2, 2};
  const unsigned avg = (*blk - 10) / 3;
  const unsigned rest = (*blk - 10) % 3;
  return std::tuple<unsigned, unsigned, unsigned>{
      kW[elem_log2] + avg, kH[elem_log2] + avg + rest / 2,
      kD[elem_log2] + avg + (rest != 0 ? 1u : 0u)};
}

std::optional<std::pair<unsigned, unsigned>> element(std::uint32_t format) {
  if (format >= 1 && format <= 6) return std::pair<unsigned, unsigned>{0, 1};
  if ((format >= 7 && format <= 19) || (format >= 133 && format <= 136))
    return std::pair<unsigned, unsigned>{1, 1};
  if ((format >= 20 && format <= 61) || format == 130 || format == 132)
    return std::pair<unsigned, unsigned>{2, 1};
  if (format >= 62 && format <= 71)
    return std::pair<unsigned, unsigned>{3, 1};
  if (format >= 75 && format <= 77)
    return std::pair<unsigned, unsigned>{4, 1};
  if (format == 169 || format == 170 || format == 175 || format == 176)
    return std::pair<unsigned, unsigned>{3, 4};
  if ((format >= 171 && format <= 174) || (format >= 177 && format <= 182))
    return std::pair<unsigned, unsigned>{4, 4};
  return std::nullopt;
}

}  // namespace sb::tiling
