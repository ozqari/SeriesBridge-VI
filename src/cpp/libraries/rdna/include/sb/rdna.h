#pragma once
// RDNA program-scan foundation (portable, no GPU).
//
// Facts learned from the fetched XCL code (scratch/code/xcl/):
//   gpu/rdna2.rs       -> decoder tables come from AMD's machine-readable ISA
//                          (MIT); this file implements length/literal/branch
//                          rules on top. VALU literal dword follows when ANY
//                          of SRC0/SRC1/SRC2 == 255, even if the opcode does
//                          not use that source (console shaders hide a hash
//                          in `v_nop` this way). SDWA/DPP take src0 from the
//                          extension dword.
//   gpu/rdna2_xbox.rs  -> console-kept gfx10.1 non-fused family, occupying
//                          opcodes free in gfx10.3 (spec always wins):
//                          V_MAC_F32  VOP2 0x1F / VOP3 0x11F (D=S0*S1+D)
//                          V_MADMK_F32 VOP2 0x20 (D=S0*K+S1, always literal)
//                          V_MADAK_F32 VOP2 0x21 (D=S0*S1+K, always literal)
//                          V_MAD_F32  VOP3 0x141 (D=S0*S1+S2).
//                          VOP2 0x06/VOP3 0x140 are legacy on 10.1 but fused
//                          on 10.3 (rounding differs; recompiler decides).
//   gpu/xbox.rs        -> FSSM code split: segments up to S_ENDPGM, appended
//                          when joined by a jump (shared discard exit, trampolines);
//                          constant blocks `s_endpgm | N | N dwords | s_endpgm`
//                          live separately. S_ENDPGM = 0xBF810000 (sopp 0x01),
//                          S_CODE_END padding = 0xBF9F0000. FSSM +0xD4 bit 5 =
//                          wave32. PAL HW stages 0 LS,1 HS,2 ES,3 GS,4 VS,5 PS,
//                          6 CS,7 NGG(mesh); API byte 0 VS,1 PS,2 GS,3 CS,6 MS.
//   gpu/rdna2.rs find_programs -> plausible-program rule: non-empty with
//                          >= 9/10 good decoded lines.
//
// Opcodes/flag bits are hardware facts; the scan logic below is an
// independent implementation with provenance notes, not a code copy.

#include <cstdint>
#include <string>
#include <vector>

#include "sb/result.h"

namespace sb::rdna {

inline constexpr std::uint32_t kEndPgm = 0xBF810000u;
inline constexpr std::uint32_t kCodeEnd = 0xBF9F0000u;
inline constexpr std::uint32_t kLiteralSrc = 255u;

struct ConsoleOp {
  const char* name;
  unsigned encoding;  // 2 = VOP2, 3 = VOP3
  std::uint32_t opcode;
  bool always_literal;
};

// gfx10.1-kept console family (spec-free opcodes only).
[[nodiscard]] const ConsoleOp* find_console_op(unsigned encoding, std::uint32_t opcode);
[[nodiscard]] const char* hw_stage_name(unsigned hw);   // 0..7, else "hw#N"
[[nodiscard]] const char* api_stage_name(unsigned api);  // 0,1,2,3,6 named

// VALU literal rule: ANY src field == 255 implies a trailing literal dword.
[[nodiscard]] constexpr bool has_literal(std::uint32_t src0, std::uint32_t src1,
                                        std::uint32_t src2) {
  return src0 == kLiteralSrc || src1 == kLiteralSrc || src2 == kLiteralSrc;
}

// FSSM flags word (+0xD4): bit 5 selects 32-lane waves.
[[nodiscard]] constexpr bool is_wave32(std::uint32_t fssm_flags) {
  return (fssm_flags & (1u << 5u)) != 0;
}

// Plausible-program rule (rdna2.rs find_programs): a segment ending at
// S_ENDPGM counts when it is non-empty and at least 9/10 of its decoded
// lines are good (good * 10 >= total * 9, 64-bit to avoid overflow).
[[nodiscard]] constexpr bool is_plausible_program(std::uint64_t ok_lines,
                                                 std::uint64_t total_lines) {
  if (total_lines == 0) return false;
  return ok_lines * 10u >= total_lines * 9u;
}

// Cut a dword stream into programs at each S_ENDPGM (inclusive). Trailing
// S_CODE_END padding is dropped. Empty stream / missing terminator is an
// error; the caller decides fallback scanning.
[[nodiscard]] ValueOr<std::vector<std::vector<std::uint32_t>>> split_programs(
    const std::uint32_t* words, std::size_t count);

// s_setpc_b64-style far-jump target helper: (high << 32) | low.
[[nodiscard]] constexpr std::uint64_t branch_target(std::uint32_t lo, std::uint32_t hi) {
  return (static_cast<std::uint64_t>(hi) << 32u) | lo;
}

}  // namespace sb::rdna
