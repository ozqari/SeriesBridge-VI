#pragma once
// SGPR-set math for mask liveness (portable; no ISA tables).
//
// Set facts from the fetched XCL code
// (scratch/code/xcl/crates/xcl/src/gpu/recomp/x64_masks.rs, GPL-2.0-only —
// independent implementation of the observed rules, no code copied):
//   Regs: bit n = s<n> (106/107 VCC, 124 M0, 126/127 EXEC); VCC = bits
//     106-107, M0 = bit 124, EXEC = bits 126-127.
//   range(first, n): empty when first >= 128 or n == 0; saturates at s127.
//   scalar_code(v, n): 251 -> VCC, 252 -> EXEC, 125 (NULL-ish) -> none,
//     v <= 127 -> range(v, n), literals/constants -> none.
//   reads_mask_per_lane: V_CNDMASK_B32, V_ADD_CO_CI_U32, V_SUB_CO_CI_U32,
//     V_SUBREV_CO_CI_U32 (selector/carry-in need only the lane's own bit).
//   keeps_destination (not an overwrite): S_CMOV*, S_ADDK_I32, S_MULK_I32,
//     S_BITSET0/1_B32/B64 (read the old value; conditional/movrel forms
//     and SDWA-to-SDST compares likewise keep it).
// u128 is avoided (MSVC): sets are {lo, hi} pairs.

#include <cstdint>
#include <string>

namespace sb::regs {

struct Regs {
  std::uint64_t lo = 0;  // s0..s63
  std::uint64_t hi = 0;  // s64..s127
};

[[nodiscard]] bool operator==(Regs a, Regs b);
[[nodiscard]] Regs regs_or(Regs a, Regs b);

// Bits [first, first+n) as a set, saturated to s127.
[[nodiscard]] Regs range(std::uint64_t first, std::uint64_t n);
// SGPRs a scalar source code names (n dwords from it).
[[nodiscard]] Regs scalar_code(std::uint64_t v, std::uint64_t n);

[[nodiscard]] Regs kVcc();   // bits 106,107
[[nodiscard]] Regs kM0();    // bit 124
[[nodiscard]] Regs kExec();  // bits 126,127

[[nodiscard]] bool reads_mask_per_lane(const std::string& mnemonic);
[[nodiscard]] bool keeps_destination(const std::string& mnemonic);

}  // namespace sb::regs
