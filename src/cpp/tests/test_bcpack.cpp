// Unit tests: BCPack front door (mode table + request validation).

#include <cstdio>

#include "sb/bcpack.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  // block_size: 1|4 -> 8, 3|5|6|7 -> 16, else unsupported (BC2 included).
  CHECK(sb::bcpack::block_size(1).value_or(0) == 8);
  CHECK(sb::bcpack::block_size(4).value_or(0) == 8);
  CHECK(sb::bcpack::block_size(3).value_or(0) == 16);
  CHECK(sb::bcpack::block_size(7).value_or(0) == 16);
  CHECK(!sb::bcpack::block_size(0).has_value());
  CHECK(!sb::bcpack::block_size(2).has_value());
  CHECK(sb::bcpack::can_decode(6) && !sb::bcpack::can_decode(2));
  // validate_decode: mode first, then whole-blocks rule.
  CHECK(sb::bcpack::validate_decode(7, 32).ok());
  CHECK(!sb::bcpack::validate_decode(2, 32).ok());
  CHECK(!sb::bcpack::validate_decode(7, 0).ok());
  CHECK(!sb::bcpack::validate_decode(7, 20).ok());
  CHECK(!sb::bcpack::validate_decode(1, 7).ok());
  CHECK(sb::bcpack::validate_decode(1, 8).ok());
  // kind strings.
  CHECK(std::string(sb::bcpack::kind_string(
            sb::bcpack::ErrorKind::Unsupported)) == "unsupported");
  CHECK(std::string(sb::bcpack::kind_string(
            sb::bcpack::ErrorKind::OutputSize)) == "output size");
  CHECK(std::string(sb::bcpack::kind_string(
            sb::bcpack::ErrorKind::Decode)) == "decode");
  std::printf("test_bcpack: PASS\n");
  return 0;
}
