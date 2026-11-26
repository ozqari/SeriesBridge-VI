// Unit tests: XMA descriptor facts (synthetic edges; no copied tables).

#include <cstdio>

#include "sb/xma.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  // Descriptor counts / budgets (structural facts of tables.rs).
  CHECK(sb::xma::kBandEdges == 28);
  CHECK(sb::xma::kScaleCount == 121 && sb::xma::kScaleMaxBits == 19);
  CHECK(sb::xma::kScaleRlCount == 120 && sb::xma::kScaleRlMaxBits == 21);
  CHECK(sb::xma::kCoef0Count == 272 && sb::xma::kCoef0MaxBits == 21);
  CHECK(sb::xma::kCoef1Count == 244 && sb::xma::kCoef1MaxBits == 22);
  CHECK(sb::xma::kScaleOffset == -60);
  // Scale rule: decoded = symbol - 60.
  CHECK(sb::xma::scale_value(60) == 0);
  CHECK(sb::xma::scale_value(0) == -60);
  CHECK(sb::xma::scale_value(120) == 60);
  // Entry validation against MAXBITS.
  CHECK(sb::xma::validate_entry(58, 5, 19, 121).ok());
  CHECK(!sb::xma::validate_entry(58, 20, 19, 121).ok());
  CHECK(!sb::xma::validate_entry(58, 0, 19, 121).ok());
  CHECK(!sb::xma::validate_entry(121, 5, 19, 121).ok());
  CHECK(sb::xma::validate_parallel(120, 120).ok());
  CHECK(!sb::xma::validate_parallel(120, 119).ok());
  // Band mapping over synthetic ascending edges.
  {
    std::uint16_t edges[28];
    for (int i = 0; i < 28; ++i) edges[i] = static_cast<std::uint16_t>(100 * (i + 1));
    auto b0 = sb::xma::band_index(edges, 28, 50);
    auto b1 = sb::xma::band_index(edges, 28, 100);
    auto b27 = sb::xma::band_index(edges, 28, 60000);
    CHECK(b0.ok() && b0.value() == 0);
    CHECK(b1.ok() && b1.value() == 1);
    CHECK(b27.ok() && b27.value() == 27);
    CHECK(!sb::xma::band_index(edges, 27, 50).ok());
    std::uint16_t bad[28];
    for (int i = 0; i < 28; ++i) bad[i] = static_cast<std::uint16_t>(2800 - 100 * i);
    CHECK(!sb::xma::band_index(bad, 28, 50).ok());
  }
  std::printf("test_xma: PASS\n");
  return 0;
}
