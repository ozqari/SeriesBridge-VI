// Unit tests: RDNA program splitting, literal rule, console opcodes,
// stage names, wave32 flag (facts from XCL rdna2/rdna2_xbox/xbox).

#include <cstdio>
#include <string>

#include "sb/rdna.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  using sb::rdna::kCodeEnd;
  using sb::rdna::kEndPgm;

  // Two programs separated by padding.
  {
    const std::uint32_t words[] = {0x12345678u, kEndPgm, kCodeEnd, 0x1u, 0x2u, kEndPgm};
    auto ps = sb::rdna::split_programs(words, 6);
    CHECK(ps.ok() && ps.value().size() == 2);
    CHECK(ps.value()[0].size() == 2 && ps.value()[0][1] == kEndPgm);
    CHECK(ps.value()[1].size() == 3 && ps.value()[1][2] == kEndPgm);
  }
  // Missing terminator / empty stream fail.
  {
    const std::uint32_t w[] = {0x1u, 0x2u};
    CHECK(!sb::rdna::split_programs(w, 2).ok());
    CHECK(!sb::rdna::split_programs(nullptr, 0).ok());
  }
  // VALU literal rule: any src == 255.
  CHECK(sb::rdna::has_literal(255, 10, 20));
  CHECK(sb::rdna::has_literal(1, 255, 3));
  CHECK(sb::rdna::has_literal(1, 2, 255));
  CHECK(!sb::rdna::has_literal(1, 2, 3));

  // Console family occupies spec-free opcodes.
  {
    const auto* mac2 = sb::rdna::find_console_op(2, 0x1Fu);
    const auto* mac3 = sb::rdna::find_console_op(3, 0x11Fu);
    const auto* madmk = sb::rdna::find_console_op(2, 0x20u);
    const auto* madak = sb::rdna::find_console_op(2, 0x21u);
    const auto* mad = sb::rdna::find_console_op(3, 0x141u);
    CHECK(mac2 && std::string(mac2->name) == "v_mac_f32" && !mac2->always_literal);
    CHECK(mac3 && madmk && madmk->always_literal);
    CHECK(madak && madak->always_literal && mad && !mad->always_literal);
    CHECK(sb::rdna::find_console_op(2, 0x06u) == nullptr);  // legacy/fused: spec wins
  }
  // Stage names + wave flag.
  CHECK(std::string(sb::rdna::hw_stage_name(4)) == "VS");
  CHECK(std::string(sb::rdna::hw_stage_name(5)) == "PS");
  CHECK(std::string(sb::rdna::hw_stage_name(7)) == "NGG");
  CHECK(std::string(sb::rdna::api_stage_name(6)) == "MS");
  CHECK(sb::rdna::is_wave32(1u << 5u) && !sb::rdna::is_wave32(0));
  CHECK(sb::rdna::branch_target(0x89ABCDEFu, 0x12345678u) == 0x1234567889ABCDEFull);

  // Round 27: plausible-program rule (rdna2.rs find_programs 9/10 gate).
  CHECK(sb::rdna::is_plausible_program(9, 10));
  CHECK(sb::rdna::is_plausible_program(10, 10));
  CHECK(sb::rdna::is_plausible_program(9, 9));
  CHECK(!sb::rdna::is_plausible_program(8, 10));
  CHECK(!sb::rdna::is_plausible_program(0, 0));
  CHECK(!sb::rdna::is_plausible_program(0, 5));

  std::printf("test_rdna: PASS\n");
  return 0;
}
