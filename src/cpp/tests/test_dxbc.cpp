// Unit tests: DXBC parsing + classification (facts from XCL shader.rs).

#include <cstdio>
#include <vector>

#include "sb/dxbc.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

namespace {
// Minimal DXBC container with one part (fourcc + payload).
std::vector<std::uint8_t> make_dxbc(const char fourcc[4], const std::vector<std::uint8_t>& payload) {
  std::vector<std::uint8_t> b(32 + 4, 0);
  b[0] = 'D';
  b[1] = 'X';
  b[2] = 'B';
  b[3] = 'C';
  b[28] = 1;  // 1 part
  const std::size_t off = 32 + 4;
  b[32] = static_cast<std::uint8_t>(off);
  b[33] = static_cast<std::uint8_t>(off >> 8);
  b.resize(off + 8 + payload.size());
  for (int i = 0; i < 4; ++i) {
    b[off + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(fourcc[i]);
  }
  const std::size_t sz = payload.size();
  b[off + 4] = static_cast<std::uint8_t>(sz);
  b[off + 5] = static_cast<std::uint8_t>(sz >> 8);
  for (std::size_t i = 0; i < payload.size(); ++i) {
    b[off + 8 + i] = payload[i];
  }
  return b;
}
}  // namespace

int main() {
  // DXIL part without console markers -> Dxil.
  {
    auto b = make_dxbc("DXIL", {'D', 'X', 'I', 'L'});
    auto c = sb::dxbc::parse_container(b.data(), b.size());
    CHECK(c.ok() && c.value().size() == 1 && c.value()[0].fourcc == "DXIL");
    CHECK(sb::dxbc::classify(b.data(), b.size()) == sb::dxbc::Kind::Dxil);
  }
  // DXIL part with XDAT + NOBC -> XboxNative (full validation in sb_console).
  {
    std::vector<std::uint8_t> p = {'X', 'D', 'A', 'T', 'N', 'O', 'B', 'C'};
    auto b = make_dxbc("DXIL", p);
    CHECK(sb::dxbc::classify(b.data(), b.size()) == sb::dxbc::Kind::XboxNative);
  }
  // SHEX -> Dxbc; unknown part -> ContainerUnknown.
  {
    auto s = make_dxbc("SHEX", {1, 2, 3});
    CHECK(sb::dxbc::classify(s.data(), s.size()) == sb::dxbc::Kind::Dxbc);
    auto u = make_dxbc("ZZZ9", {1});
    CHECK(sb::dxbc::classify(u.data(), u.size()) == sb::dxbc::Kind::ContainerUnknown);
  }
  // ELF magic, RDNA2-raw (s_endpgm), empty, truncated.
  {
    const std::uint8_t elf[] = {0x7Fu, 'E', 'L', 'F', 0, 0};
    CHECK(sb::dxbc::classify(elf, sizeof(elf)) == sb::dxbc::Kind::Elf);
    const std::uint8_t raw2[] = {0x11, 0x22, 0x00, 0x00, 0x81, 0xBF, 0x44};
    CHECK(sb::dxbc::classify(raw2, sizeof(raw2)) == sb::dxbc::Kind::Rdna2Raw);
    CHECK(sb::dxbc::classify(nullptr, 0) == sb::dxbc::Kind::Unknown);
    const std::uint8_t trunc[] = {'D', 'X', 'B', 'C'};
    CHECK(!sb::dxbc::parse_container(trunc, sizeof(trunc)).ok());
  }
  CHECK(sb::dxbc::is_known_part("DXIL") && !sb::dxbc::is_known_part("ZZZ9"));

  std::printf("test_dxbc: PASS\n");
  return 0;
}
