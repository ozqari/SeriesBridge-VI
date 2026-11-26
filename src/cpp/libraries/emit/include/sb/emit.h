#pragma once
// RDNA2 -> HLSL instruction-semantics subset (portable consteval-style facts).
//
// Semantic facts from the fetched XCL code
// (scratch/code/xcl/crates/xcl/src/gpu/recomp/emit.rs + gpu/rdna2.rs,
// GPL-2.0-only — independent implementation of the observed mappings,
// no code copied):
//   NOOPS: 26 instructions without effect in the execution model (s_nop,
//     s_waitcnt family, s_inst_prefetch, s_clause, s_code_end, s_setprio,
//     s_sleep, s_icache_inv, s_dcache_inv, s_gl1_inv, s_ttracedata(_imm),
//     v_nop, s_denorm_mode, s_sendmsg(_halt), s_set_gpr_idx_off, s_version,
//     buffer_gl0/gl1_inv, ds_nop).
//   sname(code): 0..105 s{code}; 106 vcc_lo; 107 vcc_hi; 108..123 ttmp{N};
//     124 m0; 126 exec_lo; 127 exec_hi (125 has no name).
//   scalar_text(code,size,literal) (rdna2.rs scalar_operand): sized
//     s/ttmp ranges via reg_range, wide vcc/exec, 125 null, 128 zero,
//     129..192 small ints, 193..208 neg ints, 235..239 shared bases,
//     240..248 float consts, 251..254 vccz/execz/scc/lds-direct, 255
//     literal hex, else "?<code>".
//   scalar_int(code,literal) (rdna2.rs scalar_int): 128..192 code-128,
//     193..208 -(code-192) as u32, 255 literal, else null.
//   register_scale(field) (rdna2.rs): SBASE 2, SRSRC/SSAMP 4, else 1.
//   branch_target(pc,simm16) (rdna2.rs): pc+4+simm16*4 with i16 sign
//     extension and u64 wrap (direct s_branch/cbranch target math).
//   can_select_literal(ty) (rdna2.rs is_src_type): scalar/vector source
//     types that can select the 32-bit literal (code 255).
//   sdwa_source/dpp_source (rdna2.rs SDWA/DPP source spellings): S-bit
//     scalar vs VGPR + ABS/NEG/SEXT wrapping, LLVM-worded.
//   sdwa_modifiers_text (rdna2.rs clamp/mul/div/dst_sel/dst_unused/
//     src0_sel/src1_sel suffix); sdwa_compare_code (SDST when SD set on
//     SDWA VOPC); dpp_ctrl_text/dpp_suffix_text (rdna2.rs quad_perm/row_*/
//     controls + masks + bound_ctrl/fi, dpp8 lane list + fi on 0xEA).
//   hex_text/label_text (OPR_SIMM16 hex, OPR_LABEL = hex(branch_target));
//     smem_offset_omitted (code 125: immediate offset stands alone).
//   Variant classification + VALU families (rdna2.rs decode): variant_for_src0
//     (VALU32 + SRC0 0xF9/0xFA/0xE9/0xEA), is_valu32_enc/is_valu_enc.
//   operand_vgpr_index/operand_text_9bit (rdna2.rs operand_text 9-bit arms):
//     VGPR-or-scalar split (v>=256 -> VGPR), OPR_SRC_SIMPLE always VGPR.
//   needs_literal (rdna2.rs decode has_literal): always_literal, explicit
//     src operand == 255, or VALU-hidden SRC0/1/2 == 255 (v_nop hash rule).
//   mnemonic_with_variant (rdna2.rs mnemonic): _sdwa/_dpp/_dpp8 suffix.
//   mimg_address_dwords/mimg_data_count (rdna2.rs mimg_address_dwords +
//     mimg_text data rule): VADDR width and VDATA width for an image op
//     (data count is the VDATA operand width; stores included).
//   smem_suffix_text (rdna2.rs ENC_SMEM arm): ", imm" / ", null" when
//     SOFFSET is null, else " offset:hex" + glc/dlc.
//   mem_offset_suffix_text (MUBUF/MTBUF/FLAT/DS arm): decimal
//     " offset:N ..." for nonzero OFFSET/OFFSET0/OFFSET1 only.
//   literal_operand_text/variant_src0_text/vsrc1_variant_text/is_imm_hex/
//     operand_omitted (rdna2.rs operand_text arms): LITERAL hex, SRC0/VSRC1
//     extension spellings, imm-hex type set, SMEM null omission.
//   hex_text_padded32/unknown_dword_text (rdna2.rs disassemble Err arm):
//     ".long 0x........" fallback.
//   far_half_constant/far_jump_target/far_sequence_valid (rdna2.rs
//     resolve_far_jumps): s_getpc/add-or-sub/s_setpc pattern, either-source
//     ADD vs (reg,const)-only SUB halves, wrapping base +/- offset.
//   f32_const(code): 240..248 -> 0.5,-0.5,1,-1,2,-2,4,-4,0.15915494.
//   f16_const(code): 240..248 -> 0x3800,0xB800,0x3C00,0xBC00,0x4000,0xC000,
//     0x4400,0xC400,0x3118.
//   float_compare(op,a,b,isnan): NaN-tested compares; ordered lt/eq/le/gt/
//     ge/lg/o false on NaN, unordered n*/u true; "f"->false, "t"/"tru"->
//     true; "o"->!nan; "u"->nan; "n"+rel->or(nan,!(rel)); else and(!nan,rel)
//     with and/or (branchless); lg is or(a<b, a>b).
//   image_write_srsrcs: SRSRC (scaled) of MIMG image_store*/image_atomic*,
//     sorted, deduped, at most 16.
// Full HLSL emission (wave64 split, DPP, LDS, MIMG samplers) stays in the
// future recompiler; this library pins the portable semantic facts.

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace sb::emit {

[[nodiscard]] bool is_noop(const std::string& mnemonic);
[[nodiscard]] std::optional<std::string> scalar_name(std::uint64_t code);
// Sized register range: "v5" or "v[5:6]" for wide operands.
[[nodiscard]] std::string reg_range(const std::string& prefix, std::uint64_t n,
                                    std::uint16_t size);
// Full scalar-operand text for a source code (always defined; unknown codes
// render as "?<code>"). literal is the instruction's literal dword (255).
[[nodiscard]] std::string scalar_text(std::uint64_t code, std::uint16_t size,
                                      std::optional<std::uint32_t> literal);
// Integer constant value of a scalar source, when it is one.
[[nodiscard]] std::optional<std::uint32_t> scalar_int(
    std::uint64_t code, std::optional<std::uint32_t> literal);
// SGPR units of a register-number field (SMEM SBASE pairs, SRSRC quads).
[[nodiscard]] std::uint64_t register_scale(const std::string& field);
// Direct-branch target for a 16-bit signed word offset field.
[[nodiscard]] std::uint64_t branch_target(std::uint64_t pc,
                                          std::uint16_t simm16);
// Whether an operand type can select the 32-bit literal.
[[nodiscard]] bool can_select_literal(const std::string& ty);
[[nodiscard]] std::optional<float> f32_const(std::uint64_t code);
[[nodiscard]] std::optional<std::uint32_t> f16_const(std::uint64_t code);

// NaN-aware HLSL boolean expression for VOPC `op` over `a`,`b`.
[[nodiscard]] std::optional<std::string> float_compare(
    const std::string& op, const std::string& a, const std::string& b,
    const std::string& isnan);

enum class FlowKind { Next, Jump, JumpExpr, Cond, End };

struct Flow {
  FlowKind kind = FlowKind::Next;
  std::uint64_t target = 0;
  std::string expr;
};

struct ImageOp {
  bool is_mimg = false;
  bool is_store_or_atomic = false;
  std::uint64_t srsrc = 0;  // already scaled (SRSRC field * register scale)
};

[[nodiscard]] std::vector<std::uint64_t> image_write_srsrcs(
    const std::vector<ImageOp>& ops);
// SGPR registers an instruction operand touches (rdna2.rs sgpr_uses range
// rule): base is the already-scaled register number, size_bits the operand
// width. Empty when base > 127 or base == 125 (NULL); otherwise base ..
// min(base + ceil(size/32), 128), at least one register.
[[nodiscard]] std::vector<std::uint64_t> sgpr_range(std::uint64_t base_scaled,
                                                    std::uint32_t size_bits);
// VGPR data registers an MIMG image load/sample/gather writes
// (upper_lanes.rs vgpr_writes DMASK rule): nullopt for stores/unknown ops;
// otherwise max(1, popcount(dmask)) (gather4 always 4), halved rounding up
// under D16, plus (tfe_lwe & 1) for the overflow word.
[[nodiscard]] std::optional<std::uint64_t> image_dmask_count(
    const std::string& mnemonic, std::uint32_t dmask, bool d16,
    std::uint32_t tfe_lwe);
// SDWA/DPP source + modifier text (rdna2.rs sdwa_source/dpp_source/
// sdwa_modifiers/dpp_modifiers, LLVM-worded disassembly spellings).
// sdwa_source: VGPR, or scalar_text when the S bit (7) is set; ABS bit 5,
// NEG bit 4, SEXT bit 3 applied outside-in as upstream.
[[nodiscard]] std::string sdwa_source(std::uint64_t v, std::uint16_t size,
                                      std::uint32_t m);
// dpp_source: VGPR with ABS bit 1 and NEG bit 0.
[[nodiscard]] std::string dpp_source(std::uint64_t v, std::uint16_t size,
                                    std::uint32_t m);
// SDWA part-selector names (BYTE_0..DWORD); unknown selectors stay numeric.
[[nodiscard]] std::string sdwa_sel_name(std::uint32_t sel);
[[nodiscard]] std::string sdwa_unused_name(std::uint32_t u);
// Suffix upstream appends after the operands (leading spaces included):
// clamp + mul/div + dst_sel/dst_unused (non-VOPC only), src0_sel, src1_sel
// (non-VOP1 only).
[[nodiscard]] std::string sdwa_modifiers_text(bool is_vopc, bool is_vop1,
                                              std::uint32_t ext);
// Scalar code the SDWA compare writes instead of VCC (SDST bits 8-14);
// set only for an SDWA-variant VOPC with SD (bit 15); else nullopt.
[[nodiscard]] std::optional<std::uint64_t> sdwa_compare_code(
    bool is_sdwa, bool is_vopc, std::uint32_t ext);
// DPP16 control word text (quad_perm/row_shl/row_shr/row_ror/row_mirror/
// row_half_mirror/row_share/row_xmask; unnamed controls stay dpp_ctrl:hex).
[[nodiscard]] std::string dpp_ctrl_text(std::uint32_t ctrl);
// Full DPP suffix: dpp8 lane list + fi (SRC0 0xEA encoding) or the DPP16
// control + row_mask/bank_mask + bound_ctrl/fi flags.
[[nodiscard]] std::string dpp_suffix_text(bool is_dpp8, std::uint32_t ext,
                                          std::uint32_t word0);
// Operand immediates: lowercase hex of an arbitrary field; label_text is
// the hex of branch_target(pc, v) (rdna2.rs OPR_LABEL rule).
[[nodiscard]] std::string hex_text(std::uint64_t v);
[[nodiscard]] std::string label_text(std::uint64_t pc, std::uint16_t v);
// SMEM offset null (code 125): no source text, the immediate offset that
// follows stands alone (rdna2.rs OPR_SMEM_OFFSET rule).
[[nodiscard]] constexpr bool smem_offset_omitted(std::uint64_t code) {
  return code == 125;
}

// VALU instruction variant from the extension encoding (rdna2.rs decode):
// on ENC_VOP1/VOP2/VOPC encodings only, an SRC0 field of 0xF9 selects SDWA,
// 0xFA DPP16, and 0xE9/0xEA DPP8; anything else is a plain instruction.
enum class Variant { Plain, Sdwa, Dpp16, Dpp8 };

[[nodiscard]] constexpr Variant variant_for_src0(bool is_valu32,
                                                 std::uint64_t src0) {
  if (!is_valu32) return Variant::Plain;
  if (src0 == 0xF9) return Variant::Sdwa;
  if (src0 == 0xFA) return Variant::Dpp16;
  if (src0 == 0xE9 || src0 == 0xEA) return Variant::Dpp8;
  return Variant::Plain;
}

// VALU encoding families (rdna2.rs is_valu32/is_valu): the 32-bit encodings
// that admit SDWA/DPP variants, and the full VALU set (adds VOP3/VOP3P)
// whose hidden SRC0/1/2 == 255 forces a literal dword.
[[nodiscard]] inline bool is_valu32_enc(const std::string& enc) {
  return enc == "ENC_VOP1" || enc == "ENC_VOP2" || enc == "ENC_VOPC";
}
[[nodiscard]] inline bool is_valu_enc(const std::string& enc) {
  return is_valu32_enc(enc) || enc == "ENC_VOP3" || enc == "ENC_VOP3P";
}

// VGPR number for a 9-bit-capable source field (rdna2.rs operand_text +
// vgpr_uses classification), or nullopt when the value takes the scalar
// path: narrow (<=8-bit) OPR_VGPR* fields are always VGPRs; wide (>=9-bit)
// OPR_SRC*/OPR_VGPR* fields with v >= 256 name VGPR (v - 256).
[[nodiscard]] std::optional<std::uint64_t> operand_vgpr_index(
    const std::string& ty, std::uint32_t width, std::uint64_t v);
// Full text of a wide source operand: the VGPR range when
// operand_vgpr_index hits, the VGPR range for OPR_SRC_SIMPLE, else the
// scalar-operand spelling (literal dword for code 255).
[[nodiscard]] std::string operand_text_9bit(const std::string& ty,
                                            std::uint32_t width,
                                            std::uint64_t v, std::uint16_t size,
                                            std::optional<std::uint32_t> literal);

// One explicit instruction operand for the literal-dword rule.
struct SrcOperand {
  std::string ty;   // operand type, e.g. "OPR_SRC"
  std::uint64_t value = 0;  // already-scaled field value
  bool implicit = false;    // implicit operands never fetch a literal
  bool is_src012 = false;   // field is SRC0/SRC1/SRC2 (VALU hidden rule)
};

// Whether decoding appends a 32-bit literal dword (rdna2.rs decode
// has_literal): the instruction always takes one, an explicit scalar/vector
// source operand selects code 255, or — on VALU encodings — any SRC0/1/2
// field is 255 even when the opcode does not read it (console compilers
// hide the shader hash in v_nop literals; shown as "; lit 0x...").
[[nodiscard]] bool needs_literal(
    bool always_literal, bool is_valu,
    const std::vector<SrcOperand>& operands,
    const std::vector<std::uint64_t>& src012_values);

// Disassembly mnemonic for a lowercase base name plus its variant suffix
// (rdna2.rs mnemonic): plain keeps the name, SDWA/DPP16/DPP8 append
// _sdwa/_dpp/_dpp8.
[[nodiscard]] std::string mnemonic_with_variant(const std::string& base_lower,
                                                Variant variant);

// Address dwords an image instruction reads (rdna2.rs mimg_address_dwords,
// as LLVM counts them): one each for offset/bias/compare, the dimension's
// coordinates plus a LOD/clamp/mip level (two to a dword with A16), and the
// gradients (paired in _g16 forms, rounded up to an even count). Ray queries
// take a fixed 11/12 (8/9 with A16); IMAGE_GET_RESINFO takes 1.
// dim is the 0..7 SQ_RSRC_IMG_* dimension index.
[[nodiscard]] std::uint64_t mimg_address_dwords(const std::string& mnemonic,
                                                std::uint64_t dim, bool a16);
// VDATA registers an image instruction moves (rdna2.rs mimg_text data
// rule): 4 for ray queries, at least 2 for compare-and-swap, 4 for gather,
// otherwise max(1, popcount(dmask)), halved rounding up under D16, plus the
// TFE overflow word. NOTE: this is the VDATA operand width (image stores
// included); the VGPR *write* count is image_dmask_count, which excludes
// stores and unknown ops.
[[nodiscard]] std::uint64_t mimg_data_count(const std::string& mnemonic,
                                            std::uint32_t dmask, bool d16,
                                            std::uint32_t tfe);

// SMEM offset/flag suffix to append after the operands (rdna2.rs ENC_SMEM
// arm): with a null SOFFSET (125) the immediate is the offset
// (", 0x.." or ", null" when it is 0 too); otherwise a nonzero immediate
// prints as " offset:0x..", then " glc"/" dlc" for set flags.
[[nodiscard]] std::string smem_suffix_text(std::uint64_t soffset,
                                           std::uint64_t offset,
                                           std::uint32_t glc,
                                           std::uint32_t dlc);
// MUBUF/MTBUF/FLAT/DS offset suffix (rdna2.rs ENC_MUBUF arm): decimal
// " offset:N ..." naming only the nonzero OFFSET/OFFSET0/OFFSET1 fields.
[[nodiscard]] std::string mem_offset_suffix_text(std::uint64_t offset,
                                                 std::uint64_t offset0,
                                                 std::uint64_t offset1);

// ---- Operand-dispatch remainder (rdna2.rs operand_text arms) ----
// LITERAL field text (rdna2.rs OPR LITERAL arm): the literal dword as
// lowercase hex (0 when the instruction carries none).
[[nodiscard]] std::string literal_operand_text(
    std::optional<std::uint32_t> literal);
// SRC0 text under an SDWA/DPP variant (rdna2.rs SRC0 extension arm):
// SDWA wraps sdwa_source with m = ext >> 16, DPP16 wraps dpp_source with
// m = ext >> 20, anything else is the plain VGPR range.
[[nodiscard]] std::string variant_src0_text(Variant variant, std::uint64_t v,
                                            std::uint16_t size,
                                            std::uint32_t ext);
// VSRC1 text under an SDWA/DPP16 variant (rdna2.rs VSRC1 arms):
// SDWA wraps sdwa_source with m = ext >> 24, DPP16 wraps dpp_source with
// m = ext >> 22; other variants have no extension spelling (nullopt, so
// the caller falls back to the normal operand arms).
[[nodiscard]] std::optional<std::string> vsrc1_variant_text(
    Variant variant, std::uint64_t v, std::uint16_t size, std::uint32_t ext);
// Immediate-hex operand types (rdna2.rs OPR_SIMM16/WAITCNT/HWREG/SENDMSG/
// CLAUSE/VERSION/WAITCNT_DEPCTR/TGT arm): printed with hex_text.
[[nodiscard]] bool is_imm_hex(const std::string& ty);
// Omitted operand (rdna2.rs OPR_SMEM_OFFSET arm): SOFFSET == 125 prints no
// source text; the immediate offset stands alone (see smem_suffix_text).
[[nodiscard]] inline bool operand_omitted(const std::string& ty,
                                          std::uint64_t code) {
  return ty == "OPR_SMEM_OFFSET" && code == 125;
}
// Lowercase 0-padded 32-bit hex (rdna2.rs disassemble ".long" fallback:
// format!("{w:#010x}"), e.g. 1 -> "0x00000001").
[[nodiscard]] std::string hex_text_padded32(std::uint32_t v);
// Unknown-dword disassembly line (rdna2.rs disassemble Err arm).
[[nodiscard]] std::string unknown_dword_text(std::uint32_t v);

// ---- Far jumps (rdna2.rs resolve_far_jumps) ----
// One half of the 64-bit constant (rdna2.rs half closure): the SDST must be
// the address register; for an ADD either source may hold the constant,
// for a SUB only the (reg, const) order counts. Constant codes go through
// scalar_int (128..192 small ints, 193..208 negatives, 255 literal).
[[nodiscard]] std::optional<std::uint32_t> far_half_constant(
    std::uint64_t sdst, std::uint64_t reg, std::uint64_t ssrc0,
    std::uint64_t ssrc1, bool is_sub,
    std::optional<std::uint32_t> lit0, std::optional<std::uint32_t> lit1);
// Far-jump target (rdna2.rs resolve_far_jumps): base is the address just
// past the s_getpc_b64, offset the 64-bit hi:lo constant; SUB wraps down,
// ADD wraps up (u64 wrap, saturating-free unsigned arithmetic).
[[nodiscard]] constexpr std::uint64_t far_jump_target(
    std::uint64_t base_after_getpc, std::uint64_t offset, bool is_sub) {
  return is_sub ? base_after_getpc - offset : base_after_getpc + offset;
}
// Far-jump 4-instruction name pattern (rdna2.rs resolve_far_jumps):
// s_getpc_b64, then s_add_u32/s_addc_u32 (or s_sub_u32/s_subb_u32 for a
// negative offset), then s_setpc_b64.
[[nodiscard]] bool far_sequence_valid(const std::string& get_name,
                                      const std::string& lo_name,
                                      const std::string& hi_name,
                                      const std::string& set_name,
                                      bool is_sub);

}  // namespace sb::emit
