// SGPR-set math: range/code maps + mask-lane/keep-destination rules.

#include "sb/regs.h"

namespace sb::regs {

bool operator==(Regs a, Regs b) { return a.lo == b.lo && a.hi == b.hi; }

Regs regs_or(Regs a, Regs b) { return {a.lo | b.lo, a.hi | b.hi}; }

namespace {

Regs shl(Regs r, std::uint64_t s) {
  if (s >= 128) return {0, 0};
  if (s == 0) return r;
  if (s >= 64) return {0, r.lo << (s - 64)};
  return {r.lo << s, (r.hi << s) | (s == 0 ? 0 : r.lo >> (64 - s))};
}

}  // namespace

Regs range(std::uint64_t first, std::uint64_t n) {
  if (first >= 128 || n == 0) return {0, 0};
  std::uint64_t count = n < 128 - first ? n : 128 - first;
  Regs mask;
  if (count >= 128) {
    mask = {~0ull, ~0ull};
  } else if (count == 64) {
    mask = {~0ull, 0};
  } else if (count > 64) {
    mask = {~0ull, (count == 128)
                         ? ~0ull
                         : static_cast<std::uint64_t>((1ull << (count - 64)) -
                                                      1)};
  } else {
    mask = {count == 64 ? ~0ull
                        : static_cast<std::uint64_t>((1ull << count) - 1),
            0};
  }
  return shl(mask, first);
}

Regs scalar_code(std::uint64_t v, std::uint64_t n) {
  if (v == 251) return kVcc();
  if (v == 252) return kExec();
  if (v == 125) return {0, 0};
  if (v <= 127) return range(v, n);
  return {0, 0};
}

Regs kVcc() { return {0, 3ull << 42}; }    // bits 106,107
Regs kM0() { return {0, 1ull << 60}; }     // bit 124
Regs kExec() { return {0, 3ull << 62}; }  // bits 126,127

bool reads_mask_per_lane(const std::string& mnemonic) {
  return mnemonic == "V_CNDMASK_B32" || mnemonic == "V_ADD_CO_CI_U32" ||
         mnemonic == "V_SUB_CO_CI_U32" || mnemonic == "V_SUBREV_CO_CI_U32";
}

bool keeps_destination(const std::string& mnemonic) {
  if (mnemonic.rfind("S_CMOV", 0) == 0) return true;
  return mnemonic == "S_ADDK_I32" || mnemonic == "S_MULK_I32" ||
         mnemonic == "S_BITSET0_B32" || mnemonic == "S_BITSET1_B32" ||
         mnemonic == "S_BITSET0_B64" || mnemonic == "S_BITSET1_B64";
}

}  // namespace sb::regs
