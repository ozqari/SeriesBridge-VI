// Unit tests: SpanReader bounds checking + overflow helpers.
// No external framework: CHECK aborts with file/line on failure.

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "sb/span_reader.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  // checked_add / checked_mul
  {
    std::size_t out = 0;
    CHECK(sb::checked_add(10, 20, out) && out == 30);
    CHECK(!sb::checked_add(SIZE_MAX, 1, out));
    CHECK(sb::checked_mul(100, 200, out) && out == 20000);
    CHECK(!sb::checked_mul(SIZE_MAX, 2, out));
    CHECK(sb::checked_mul(0, SIZE_MAX, out) && out == 0);
  }
  const std::vector<std::uint8_t> buf = {0x01, 0x02, 0x03, 0x04, 'A', 'B', 0x00, 'C'};
  sb::SpanReader r(std::span<const std::uint8_t>(buf.data(), buf.size()));
  CHECK(r.size() == 8);

  std::uint16_t u16 = 0;
  CHECK(r.read_le<std::uint16_t>(0, u16) && u16 == 0x0201);
  CHECK(!r.read_le<std::uint16_t>(8, u16));  // starts at end
  CHECK(!r.read_le<std::uint16_t>(7, u16));  // overruns end

  std::uint32_t u32 = 0;
  CHECK(r.read_le<std::uint32_t>(0, u32) && u32 == 0x04030201u);
  CHECK(!r.read_le<std::uint32_t>(5, u32));

  std::uint64_t u64 = 0;
  CHECK(r.read_le<std::uint64_t>(0, u64) && u64 == 0x4300424104030201ull);
  CHECK(!r.read_le<std::uint64_t>(1, u64));

  // read_bytes: exact fit ok, overflow arithmetic rejected
  std::span<const std::uint8_t> view;
  CHECK(r.read_bytes(0, 8, view) && view.size() == 8);
  CHECK(!r.read_bytes(4, 5, view));
  CHECK(!r.read_bytes(SIZE_MAX - 2, 8, view));

  // read_cstr
  std::string s;
  CHECK(r.read_cstr(4, 8, s) && s == "AB");
  CHECK(!r.read_cstr(7, 8, s));  // 'C' unterminated within buffer
  CHECK(!r.read_cstr(0, 2, s));  // no NUL in first 2 bytes
  CHECK(!r.read_cstr(100, 8, s));

  std::printf("test_span_reader: PASS\n");
  return 0;
}
