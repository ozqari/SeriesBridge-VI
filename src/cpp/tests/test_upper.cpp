// Unit tests: upper-lane value algebra (synthetic registers).

#include <cstdio>

#include "sb/upper.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

using sb::upper::Hi;
using sb::upper::HiKind;
using sb::upper::Word;

int main() {
  // Word algebra.
  CHECK(sb::upper::word_of(0) == Word::Zero);
  CHECK(sb::upper::word_of(0xFFFFFFFFu) == Word::Ones);
  CHECK(sb::upper::word_of(7) == Word::Any);
  CHECK(sb::upper::word_join(Word::Zero, Word::Zero) == Word::Zero);
  CHECK(sb::upper::word_join(Word::Zero, Word::Ones) == Word::Any);
  CHECK(sb::upper::word_not(Word::Zero) == Word::Ones);
  CHECK(sb::upper::word_and(Word::Zero, Word::Any) == Word::Zero);
  CHECK(sb::upper::word_and(Word::Ones, Word::Ones) == Word::Ones);
  CHECK(sb::upper::word_or(Word::Zero, Word::Any) == Word::Any);
  CHECK(sb::upper::word_xor(Word::Ones, Word::Ones) == Word::Zero);
  CHECK(sb::upper::word_xor(Word::Ones, Word::Zero) == Word::Ones);
  CHECK(sb::upper::word_value(Word::Ones).value_or(0) == 0xFFFFFFFFu);
  CHECK(!sb::upper::word_value(Word::Any).has_value());
  CHECK(sb::upper::bitop("ANDN2", Word::Ones, Word::Zero) == Word::Ones);
  CHECK(sb::upper::bitop("NAND", Word::Ones, Word::Ones) == Word::Zero);
  CHECK(!sb::upper::bitop("ADD", Word::Zero, Word::Zero).has_value());
  // Hi join: Unwritten absorbs, equal folds, else Unknown.
  CHECK(sb::upper::hi_join({HiKind::Unwritten, 0}, {HiKind::Const, 9}).kind ==
        HiKind::Const);
  CHECK(sb::upper::hi_join({HiKind::Const, 9}, {HiKind::Const, 9}).value ==
        9);
  CHECK(sb::upper::hi_join({HiKind::Const, 9}, {HiKind::Const, 10}).kind ==
        HiKind::Unknown);
  // src32/src64 code maps.
  CHECK(sb::upper::src32_kind(10) == sb::upper::SrcKind::State);
  CHECK(sb::upper::src32_kind(127) == sb::upper::SrcKind::State);
  CHECK(sb::upper::src32_kind(125) == sb::upper::SrcKind::Zero);
  CHECK(sb::upper::src32_kind(128) == sb::upper::SrcKind::Zero);
  CHECK(sb::upper::src32_kind(193) == sb::upper::SrcKind::Ones);
  CHECK(sb::upper::src32_kind(255) == sb::upper::SrcKind::Literal);
  CHECK(sb::upper::src32_kind(250) == sb::upper::SrcKind::Other);
  {
    auto s = sb::upper::src64_kind(100);
    CHECK(s.lo == sb::upper::SrcKind::State &&
          s.hi == sb::upper::SrcKind::State);
    auto z = sb::upper::src64_kind(128);
    CHECK(z.lo == sb::upper::SrcKind::Zero &&
          z.hi == sb::upper::SrcKind::Zero);
    auto a = sb::upper::src64_kind(150);
    CHECK(a.lo == sb::upper::SrcKind::Other &&
          a.hi == sb::upper::SrcKind::Zero);
    auto o = sb::upper::src64_kind(200);
    CHECK(o.hi == sb::upper::SrcKind::Ones);
  }
  // lane_operand: inline constants and SGPR/literal rules.
  {
    auto c = sb::upper::lane_operand(130, std::nullopt);
    CHECK(c.is_const && c.lane == 2);
    auto neg = sb::upper::lane_operand(193, std::nullopt);
    CHECK(neg.is_const && neg.lane == 63);  // (-1) & 63
    auto lit = sb::upper::lane_operand(255, std::uint32_t{70});
    CHECK(lit.is_const && lit.lane == 6);
    CHECK(!sb::upper::lane_operand(255, std::nullopt).is_const);
    CHECK(!sb::upper::lane_operand(10, std::nullopt).is_const);
    CHECK(sb::upper::lane_operand(125, std::nullopt).lane == 0);
    CHECK(sb::upper::f32_bits(242).value_or(0) == 0x3F800000u);
    CHECK(!sb::upper::f32_bits(239).has_value());
  }
  // lane_value_operand: upper VGPRs win; inline codes fold; else state/unknown.
  {
    Hi up{HiKind::Const, 5};
    CHECK(sb::upper::lane_value_operand(300, up, std::nullopt, std::nullopt)
              .value == 5);
    auto c = sb::upper::lane_value_operand(130, up, std::nullopt, std::nullopt);
    CHECK(c.kind == HiKind::Const && c.value == 2);
    auto neg = sb::upper::lane_value_operand(193, up, std::nullopt,
                                             std::nullopt);
    CHECK(neg.kind == HiKind::Const && neg.value == 0xFFFFFFFFu);
    auto st = sb::upper::lane_value_operand(10, up, Word::Ones, std::nullopt);
    CHECK(st.kind == HiKind::Const && st.value == 0xFFFFFFFFu);
    auto st_any = sb::upper::lane_value_operand(10, up, Word::Any,
                                                std::nullopt);
    CHECK(st_any.kind == HiKind::Unknown);
    auto lit = sb::upper::lane_value_operand(255, up, std::nullopt,
                                            std::uint32_t{11});
    CHECK(lit.value == 11);
    CHECK(sb::upper::lane_value_operand(255, up, std::nullopt, std::nullopt)
              .kind == HiKind::Unknown);
  }
  // binary(): fold, absorb, poison, and the XOR rule.
  {
    auto f = sb::upper::binary_hi("V_ADD_NC_U32", {HiKind::Const, 2},
                                  {HiKind::Const, 3});
    CHECK(f.has_value() && f->value == 5);
    auto ab = sb::upper::binary_hi("V_AND_B32", {HiKind::Const, 0},
                                   {HiKind::Unwritten, 0});
    CHECK(ab.has_value() && ab->value == 0);
    auto no = sb::upper::binary_hi("V_ADD_NC_U32", {HiKind::Const, 2},
                                   {HiKind::Unwritten, 0});
    CHECK(no.has_value() && no->kind == HiKind::Unwritten);
    auto p = sb::upper::binary_hi("V_OR_B32", {HiKind::Shadow, 0},
                                  {HiKind::Const, 1});
    CHECK(p.has_value() && p->kind == HiKind::Unknown);
    auto x = sb::upper::binary_hi("V_XOR_B32", {HiKind::Unwritten, 0},
                                  {HiKind::Unwritten, 0});
    CHECK(x.has_value() && x->kind == HiKind::Unknown);
    CHECK(!sb::upper::binary_hi("V_MUL_F32", {HiKind::Const, 1},
                                {HiKind::Const, 2})
               .has_value());
  }
  // dpp16_lane: quad permute, shifts, mirror, broadcast, xor, gaps.
  {
    auto q = sb::upper::dpp16_lane(0x1B, 33);  // quad permute
    CHECK(q.supported && q.has_source);
    auto up = sb::upper::dpp16_lane(0x101, 32);
    CHECK(up.supported && up.has_source && up.lane == 33);
    CHECK(!sb::upper::dpp16_lane(0x10F, 39).has_source);  // i+n >= 16
    auto dn = sb::upper::dpp16_lane(0x111, 34);
    CHECK(dn.has_source && dn.lane == 33);
    auto bc = sb::upper::dpp16_lane(0x155, 32);
    CHECK(bc.has_source && bc.lane == 32 + 5);
    auto xr = sb::upper::dpp16_lane(0x161, 32);
    CHECK(xr.has_source && xr.lane == (32 ^ 1));
    CHECK(!sb::upper::dpp16_lane(0x100, 32).supported);
    CHECK(!sb::upper::dpp16_lane(0x200, 32).supported);
  }
  // Entry/set rules + read/hazard labels.
  CHECK(sb::upper::entry_word(125) == Word::Zero);
  CHECK(sb::upper::entry_word(127) == Word::Zero);
  CHECK(sb::upper::entry_word(10) == Word::Any);
  CHECK(sb::upper::set_writes_reg(0) && !sb::upper::set_writes_reg(125) &&
        !sb::upper::set_writes_reg(200));
  CHECK(std::string(sb::upper::read_label(sb::upper::ReadKind::Shadow))
            .find("spill") != std::string::npos);
  CHECK(std::string(sb::upper::hazard_label("V_READLANE_B32", true))
            .find(">= 32") != std::string::npos);
  CHECK(std::string(sb::upper::hazard_label("V_READLANE_B32", false))
            .find("SGPR") != std::string::npos);
  std::printf("test_upper: PASS\n");
  return 0;
}
