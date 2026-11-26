// Unit tests: title physical pages (XCL kernelx behavior) — numbers,
// contiguity, UMA mapping address.

#include <cstdio>
#include <vector>

#include "sb/phys.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  CHECK(sb::phys::page_number(0).value_or(99) == 0);
  CHECK(sb::phys::page_number(0x10000).value_or(99) == 1);
  CHECK(!sb::phys::page_number(1).ok());
  CHECK(sb::phys::page_offset(3).value_or(0) == 3 * 0x10000ull);

  // Consecutive runs map; scattered runs are refused.
  {
    CHECK(sb::phys::validate_consecutive({4, 5, 6}).ok());
    CHECK(!sb::phys::validate_consecutive({}).ok());
    CHECK(!sb::phys::validate_consecutive({4, 6}).ok());
    CHECK(!sb::phys::validate_consecutive({4, 4}).ok());
  }
  {
    const std::uint64_t uma = 0x100000000ull;
    auto a = sb::phys::map_address(uma, {2, 3, 4});
    CHECK(a.ok() && a.value() == uma + 2 * 0x10000ull);
    CHECK(!sb::phys::map_address(uma, {2, 4}).ok());
  }

  std::printf("test_phys: PASS\n");
  return 0;
}
