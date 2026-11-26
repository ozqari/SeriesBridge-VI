// Unit tests: SGPR-set math (synthetic registers).

#include <cstdio>

#include "sb/regs.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  // range(): [first, first+n), saturated at s127.
  CHECK(sb::regs::range(0, 1) == (sb::regs::Regs{1, 0}));
  CHECK(sb::regs::range(0, 64) == (sb::regs::Regs{~0ull, 0}));
  CHECK(sb::regs::range(64, 2) == (sb::regs::Regs{0, 3}));
  CHECK(sb::regs::range(127, 4) == (sb::regs::Regs{0, 1ull << 63}));
  CHECK(sb::regs::range(128, 1) == (sb::regs::Regs{0, 0}));
  CHECK(sb::regs::range(5, 0) == (sb::regs::Regs{0, 0}));
  // Named registers: VCC 106/107, M0 124, EXEC 126/127.
  CHECK(sb::regs::kVcc() == sb::regs::range(106, 2));
  CHECK(sb::regs::kM0() == sb::regs::range(124, 1));
  CHECK(sb::regs::kExec() == sb::regs::range(126, 2));
  // scalar_code(): 251 VCC, 252 EXEC, 125 none, <=127 range, else none.
  CHECK(sb::regs::scalar_code(251, 1) == sb::regs::kVcc());
  CHECK(sb::regs::scalar_code(252, 2) == sb::regs::kExec());
  CHECK(sb::regs::scalar_code(125, 4) == (sb::regs::Regs{0, 0}));
  CHECK(sb::regs::scalar_code(10, 2) == sb::regs::range(10, 2));
  CHECK(sb::regs::scalar_code(200, 1) == (sb::regs::Regs{0, 0}));
  CHECK(sb::regs::scalar_code(240, 1) == (sb::regs::Regs{0, 0}));
  // Mask-lane reads: selector/carry-in only.
  CHECK(sb::regs::reads_mask_per_lane("V_CNDMASK_B32"));
  CHECK(sb::regs::reads_mask_per_lane("V_ADD_CO_CI_U32"));
  CHECK(sb::regs::reads_mask_per_lane("V_SUB_CO_CI_U32"));
  CHECK(sb::regs::reads_mask_per_lane("V_SUBREV_CO_CI_U32"));
  CHECK(!sb::regs::reads_mask_per_lane("V_CMP_EQ_F32"));
  // keeps_destination: conditional adds/muls/bitsets + S_CMOV*.
  CHECK(sb::regs::keeps_destination("S_CMOV_B32"));
  CHECK(sb::regs::keeps_destination("S_CMOV_B64"));
  CHECK(sb::regs::keeps_destination("S_ADDK_I32"));
  CHECK(sb::regs::keeps_destination("S_BITSET1_B64"));
  CHECK(!sb::regs::keeps_destination("S_ADD_U32"));
  CHECK(!sb::regs::keeps_destination("S_MOV_B32"));
  std::printf("test_regs: PASS\n");
  return 0;
}
