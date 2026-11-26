// XMA descriptor validation + band mapping (no coefficient data).

#include "sb/xma.h"

namespace sb::xma {

ValueOr<std::size_t> band_index(const std::uint16_t* edges,
                                std::size_t edge_count,
                                std::uint16_t freq_hz) {
  if (edges == nullptr || edge_count != kBandEdges) {
    return ValueOr<std::size_t>::Err("need 28 band edges");
  }
  for (std::size_t i = 1; i < edge_count; ++i) {
    if (edges[i] < edges[i - 1]) {
      return ValueOr<std::size_t>::Err("edges must ascend");
    }
  }
  std::size_t band = 0;
  while (band + 1 < edge_count && freq_hz >= edges[band]) ++band;
  if (band >= edge_count) band = edge_count - 1;
  return ValueOr<std::size_t>::Of(band);
}

int scale_value(std::uint8_t symbol) {
  return static_cast<int>(symbol) + kScaleOffset;
}

Status validate_entry(std::uint64_t symbol, unsigned bit_length,
                      unsigned max_bits, std::uint64_t symbol_count) {
  if (bit_length == 0 || bit_length > max_bits) {
    return Status::Fail("bit length outside table MAXBITS");
  }
  if (symbol >= symbol_count) {
    return Status::Fail("symbol outside table");
  }
  return Status::Ok();
}

Status validate_parallel(std::size_t table_len, std::size_t aux_len) {
  if (table_len != aux_len) {
    return Status::Fail("run/level arrays must match the table length");
  }
  return Status::Ok();
}

}  // namespace sb::xma
