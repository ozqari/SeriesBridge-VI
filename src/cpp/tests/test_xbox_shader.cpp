// Unit tests: structural Xbox container walk against synthetic fixtures
// built here from the documented layout. No real title data.

#include <cstdint>
#include <cstdio>
#include <vector>

#include "sb/xbox_shader.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

namespace {

void put32(std::vector<std::uint8_t>& b, std::size_t o, std::uint32_t v) {
  for (int i = 0; i < 4; ++i) {
    b[o + i] = static_cast<std::uint8_t>((v >> (8 * i)) & 0xFF);
  }
}

void put64(std::vector<std::uint8_t>& b, std::size_t o, std::uint64_t v) {
  for (int i = 0; i < 8; ++i) {
    b[o + i] = static_cast<std::uint8_t>((v >> (8 * i)) & 0xFF);
  }
}

std::span<const std::uint8_t> span_of(const std::vector<std::uint8_t>& v) {
  return std::span<const std::uint8_t>(v.data(), v.size());
}

// Minimal FSSM v0x101: magic, version, code header, two live stage slots
// (VS=4, PS=5) then a dead slot, code bytes after +0x10-relative offset.
std::vector<std::uint8_t> build_fssm() {
  std::vector<std::uint8_t> b(0x300, 0);
  b[0] = 'F';
  b[1] = 'S';
  b[2] = 'S';
  b[3] = 'M';
  put32(b, 4, 0x101);
  put64(b, 0xC0, 0x1F0);  // code at file 0x10 + 0x1F0 = 0x200
  put64(b, 0xC8, 0x40);   // 64 code bytes
  for (std::size_t i = 0; i < 0x40; ++i) {
    b[0x200 + i] = static_cast<std::uint8_t>(i);
  }
  put64(b, 0x100, 0xC000020004ull);  // VS slot: HH=4
  put64(b, 0x188, 0xC000020005ull);  // PS slot: HH=5
  // slot 2 left zeroed -> scan stops, 2 stages inventoried
  return b;
}

}  // namespace

int main() {
  // FSSM happy path.
  {
    auto b = build_fssm();
    auto r = sb::xbox::parse_fssm(span_of(b));
    CHECK(r.ok());
    CHECK(r.value().version == 0x101);
    CHECK(r.value().code_offset == 0x200);
    CHECK(r.value().code_size == 0x40);
    CHECK(r.value().stages.size() == 2);
    CHECK(r.value().stages[0].pal_stage == 4);
    CHECK(r.value().stages[1].pal_stage == 5);
    CHECK(r.value().content_key.size() == 16);
    auto r2 = sb::xbox::parse_fssm(span_of(b));
    CHECK(r2.ok() && r2.value().content_key == r.value().content_key);
  }
  // FSSM rejections.
  {
    auto b = build_fssm();
    b[0] = 'X';
    CHECK(!sb::xbox::parse_fssm(span_of(b)).ok());
  }
  {
    auto b = build_fssm();
    put32(b, 4, 0x100);
    CHECK(!sb::xbox::parse_fssm(span_of(b)).ok());
  }
  {
    auto b = build_fssm();
    put64(b, 0xC8, 0x10000);  // code runs past EOF
    CHECK(!sb::xbox::parse_fssm(span_of(b)).ok());
  }
  {
    auto b = build_fssm();
    put64(b, 0x100, 0xDEADBEEF00000009ull);  // unknown PAL stage
    auto r = sb::xbox::parse_fssm(span_of(b));
    CHECK(r.ok() && r.value().stages.empty());  // scan stops, no stages
  }
  // XDAT happy path + rejections.
  {
    std::vector<std::uint8_t> b(0x100, 0);
    b[0] = 'X';
    b[1] = 'D';
    b[2] = 'A';
    b[3] = 'T';
    put32(b, 0x18, 0x40);
    put32(b, 0x1C, 0x40);
    auto r = sb::xbox::parse_xdat(span_of(b));
    CHECK(r.ok() && r.value().program_offset == 0x40 && r.value().program_size == 0x40);
    b[0] = 'Z';
    CHECK(!sb::xbox::parse_xdat(span_of(b)).ok());
    b[0] = 'X';
    put32(b, 0x1C, 0x1000);
    CHECK(!sb::xbox::parse_xdat(span_of(b)).ok());
  }
  // XBCH happy path + rejections (payload bounded, never inflated).
  {
    std::vector<std::uint8_t> b(0x40, 0x78);
    b[0] = 'X';
    b[1] = 'B';
    b[2] = 'C';
    b[3] = 'H';
    put32(b, 4, 3);
    auto r = sb::xbox::parse_xbch(span_of(b));
    CHECK(r.ok() && r.value().payload_offset == 0x18 &&
          r.value().payload_size == 0x40 - 0x18);
    put32(b, 4, 2);
    CHECK(!sb::xbox::parse_xbch(span_of(b)).ok());
    b.resize(0x10);
    put32(b, 4, 3);
    CHECK(!sb::xbox::parse_xbch(span_of(b)).ok());
  }

  std::printf("test_xbox_shader: PASS\n");
  return 0;
}
