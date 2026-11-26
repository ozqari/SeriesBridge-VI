// Unit tests: recomp emit semantics subset (synthetic facts).

#include <cmath>
#include <cstdio>

#include "sb/emit.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  // NOOPS: the 26 effect-free mnemonics.
  CHECK(sb::emit::is_noop("s_nop"));
  CHECK(sb::emit::is_noop("s_waitcnt_vmcnt"));
  CHECK(sb::emit::is_noop("ds_nop"));
  CHECK(sb::emit::is_noop("buffer_gl1_inv"));
  CHECK(!sb::emit::is_noop("s_add_u32"));
  CHECK(!sb::emit::is_noop("v_mov_b32"));
  // Scalar names.
  CHECK(sb::emit::scalar_name(0).value_or("") == "s0");
  CHECK(sb::emit::scalar_name(105).value_or("") == "s105");
  CHECK(sb::emit::scalar_name(106).value_or("") == "vcc_lo");
  CHECK(sb::emit::scalar_name(107).value_or("") == "vcc_hi");
  CHECK(sb::emit::scalar_name(110).value_or("") == "ttmp2");
  CHECK(sb::emit::scalar_name(124).value_or("") == "m0");
  CHECK(sb::emit::scalar_name(126).value_or("") == "exec_lo");
  CHECK(sb::emit::scalar_name(127).value_or("") == "exec_hi");
  CHECK(!sb::emit::scalar_name(125).has_value());
  CHECK(!sb::emit::scalar_name(200).has_value());
  // Literal constants.
  CHECK(std::fabs(sb::emit::f32_const(240).value_or(0) - 0.5f) < 1e-6f);
  CHECK(std::fabs(sb::emit::f32_const(243).value_or(0) + 1.0f) < 1e-6f);
  CHECK(std::fabs(sb::emit::f32_const(248).value_or(0) - 0.15915494f) < 1e-7f);
  CHECK(!sb::emit::f32_const(239).has_value());
  CHECK(sb::emit::f16_const(242).value_or(0) == 0x3C00u);
  CHECK(sb::emit::f16_const(248).value_or(0) == 0x3118u);
  CHECK(!sb::emit::f16_const(0).has_value());
  // NaN-aware compares.
  {
    const std::string nan = "or(isnan(x), isnan(y))";
    CHECK(sb::emit::float_compare("f", "x", "y", "isnan").value_or("") ==
          "false");
    CHECK(sb::emit::float_compare("tru", "x", "y", "isnan").value_or("") ==
          "true");
    CHECK(sb::emit::float_compare("o", "x", "y", "isnan").value_or("") ==
          "!" + nan);
    CHECK(sb::emit::float_compare("u", "x", "y", "isnan").value_or("") == nan);
    CHECK(sb::emit::float_compare("lt", "x", "y", "isnan").value_or("") ==
          "and(!" + nan + ", x < y)");
    CHECK(sb::emit::float_compare("nlt", "x", "y", "isnan").value_or("") ==
          "or(" + nan + ", !(x < y))");
    CHECK(sb::emit::float_compare("lg", "x", "y", "isnan").value_or("") ==
          "and(!" + nan + ", or(x < y, x > y))");
    CHECK(!sb::emit::float_compare("bogus", "x", "y", "isnan").has_value());
  }
  // image_write_srsrcs: MIMG stores only, sorted/deduped/capped at 16.
  {
    std::vector<sb::emit::ImageOp> ops = {
        {true, true, 9}, {true, false, 3}, {false, true, 7}, {true, true, 4},
        {true, true, 9},
    };
    auto v = sb::emit::image_write_srsrcs(ops);
    CHECK(v.size() == 2 && v[0] == 4 && v[1] == 9);
    std::vector<sb::emit::ImageOp> many;
    for (std::uint64_t k = 0; k < 20; ++k)
      many.push_back({true, true, 100 - k});
    CHECK(sb::emit::image_write_srsrcs(many).size() == 16);
  }
  // Round 18: rdna2 scalar/register/branch facts.
  {
    CHECK(sb::emit::reg_range("s", 5, 32) == "s5");
    CHECK(sb::emit::reg_range("s", 5, 64) == "s[5:6]");
    CHECK(sb::emit::reg_range("v", 10, 96) == "v[10:12]");
    CHECK(sb::emit::reg_range("ttmp", 2, 64) == "ttmp[2:3]");
    CHECK(sb::emit::scalar_text(0, 32, std::nullopt) == "s0");
    CHECK(sb::emit::scalar_text(106, 32, std::nullopt) == "vcc_lo");
    CHECK(sb::emit::scalar_text(106, 64, std::nullopt) == "vcc");
    CHECK(sb::emit::scalar_text(126, 32, std::nullopt) == "exec_lo");
    CHECK(sb::emit::scalar_text(126, 64, std::nullopt) == "exec");
    CHECK(sb::emit::scalar_text(125, 32, std::nullopt) == "null");
    CHECK(sb::emit::scalar_text(128, 32, std::nullopt) == "0");
    CHECK(sb::emit::scalar_text(129, 32, std::nullopt) == "1");
    CHECK(sb::emit::scalar_text(192, 32, std::nullopt) == "64");
    CHECK(sb::emit::scalar_text(193, 32, std::nullopt) == "-1");
    CHECK(sb::emit::scalar_text(208, 32, std::nullopt) == "-16");
    CHECK(sb::emit::scalar_text(235, 32, std::nullopt) == "src_shared_base");
    CHECK(sb::emit::scalar_text(239, 32, std::nullopt) ==
          "src_pops_exiting_wave_id");
    CHECK(sb::emit::scalar_text(240, 32, std::nullopt) == "0.5");
    CHECK(sb::emit::scalar_text(248, 32, std::nullopt) == "0.15915494");
    CHECK(sb::emit::scalar_text(251, 32, std::nullopt) == "src_vccz");
    CHECK(sb::emit::scalar_text(252, 32, std::nullopt) == "src_execz");
    CHECK(sb::emit::scalar_text(253, 32, std::nullopt) == "src_scc");
    CHECK(sb::emit::scalar_text(254, 32, std::nullopt) == "src_lds_direct");
    CHECK(sb::emit::scalar_text(255, 32, 0x1234u) == "0x1234");
    CHECK(sb::emit::scalar_text(255, 32, std::nullopt) == "0x0");
    CHECK(sb::emit::scalar_text(209, 32, std::nullopt) == "?209");
    CHECK(sb::emit::scalar_text(5, 64, std::nullopt) == "s[5:6]");
    CHECK(sb::emit::scalar_int(128, std::nullopt).value_or(99) == 0);
    CHECK(sb::emit::scalar_int(192, std::nullopt).value_or(99) == 64);
    CHECK(sb::emit::scalar_int(193, std::nullopt).value_or(0) ==
          static_cast<std::uint32_t>(-1));
    CHECK(sb::emit::scalar_int(208, std::nullopt).value_or(0) ==
          static_cast<std::uint32_t>(-16));
    CHECK(sb::emit::scalar_int(255, 42u).value_or(0) == 42);
    CHECK(!sb::emit::scalar_int(255, std::nullopt).has_value());
    CHECK(!sb::emit::scalar_int(100, std::nullopt).has_value());
    CHECK(sb::emit::register_scale("SBASE") == 2);
    CHECK(sb::emit::register_scale("SRSRC") == 4);
    CHECK(sb::emit::register_scale("SSAMP") == 4);
    CHECK(sb::emit::register_scale("VDST") == 1);
    CHECK(sb::emit::register_scale("") == 1);
    CHECK(sb::emit::branch_target(0x1000, 1) == 0x1008);
    CHECK(sb::emit::branch_target(0x1000, 0xFFFF) == 0x1000);  // -1 word
    CHECK(sb::emit::branch_target(0, 0) == 4);
    CHECK(sb::emit::can_select_literal("OPR_SRC"));
    CHECK(sb::emit::can_select_literal("OPR_SIMM32"));
    CHECK(!sb::emit::can_select_literal("OPR_VGPR"));
    CHECK(!sb::emit::can_select_literal("OPR_LABEL"));
  }
  // Round 23: SDWA/DPP/operand text facts (rdna2.rs formatting rules).
  {
    CHECK(sb::emit::sdwa_source(4, 32, 0) == "v4");
    CHECK(sb::emit::sdwa_source(4, 32, 0x80) == "s4");
    CHECK(sb::emit::sdwa_source(4, 32, 0x20) == "|v4|");
    CHECK(sb::emit::sdwa_source(4, 32, 0x10) == "-v4");
    CHECK(sb::emit::sdwa_source(4, 32, 0x08) == "sext(v4)");
    CHECK(sb::emit::sdwa_source(4, 32, 0xB8) == "sext(-|s4|)");
    CHECK(sb::emit::dpp_source(3, 32, 0) == "v3");
    CHECK(sb::emit::dpp_source(3, 32, 2) == "|v3|");
    CHECK(sb::emit::dpp_source(3, 32, 1) == "-v3");
    CHECK(sb::emit::dpp_source(3, 32, 3) == "-|v3|");
    CHECK(sb::emit::sdwa_sel_name(0) == "BYTE_0");
    CHECK(sb::emit::sdwa_sel_name(6) == "DWORD");
    CHECK(sb::emit::sdwa_sel_name(9) == "9");  // unnamed stays numeric
    CHECK(sb::emit::sdwa_unused_name(2) == "UNUSED_PRESERVE");
    CHECK(sb::emit::sdwa_unused_name(5) == "5");
    CHECK(sb::emit::sdwa_modifiers_text(false, false, 0) ==
          " dst_sel:BYTE_0 dst_unused:UNUSED_PAD src0_sel:BYTE_0 "
          "src1_sel:BYTE_0");
    CHECK(sb::emit::sdwa_modifiers_text(
              false, true, (1u << 13) | (2u << 14) | (3u << 8) | (1u << 11) |
                                (4u << 16) | (5u << 24)) ==
          " clamp mul:4 dst_sel:BYTE_3 dst_unused:UNUSED_SEXT src0_sel:WORD_0");
    CHECK(sb::emit::sdwa_modifiers_text(true, false, 6u << 16) ==
          " src0_sel:DWORD src1_sel:BYTE_0");
    CHECK(sb::emit::sdwa_compare_code(true, true, (1u << 15) | (0x2Au << 8))
              .value_or(99) == 0x2A);
    CHECK(!sb::emit::sdwa_compare_code(false, true, 1u << 15).has_value());
    CHECK(!sb::emit::sdwa_compare_code(true, false, 1u << 15).has_value());
    CHECK(!sb::emit::sdwa_compare_code(true, true, 0).has_value());
    CHECK(sb::emit::dpp_ctrl_text(0xE4) == " quad_perm:[0,1,2,3]");
    CHECK(sb::emit::dpp_ctrl_text(0x105) == " row_shl:5");
    CHECK(sb::emit::dpp_ctrl_text(0x11A) == " row_shr:10");
    CHECK(sb::emit::dpp_ctrl_text(0x12F) == " row_ror:15");
    CHECK(sb::emit::dpp_ctrl_text(0x140) == " row_mirror");
    CHECK(sb::emit::dpp_ctrl_text(0x141) == " row_half_mirror");
    CHECK(sb::emit::dpp_ctrl_text(0x155) == " row_share:5");
    CHECK(sb::emit::dpp_ctrl_text(0x16A) == " row_xmask:10");
    CHECK(sb::emit::dpp_ctrl_text(0x1FF) == " dpp_ctrl:0x1ff");
    CHECK(sb::emit::dpp_suffix_text(false, (0x105u << 8) | (1u << 19), 0) ==
          " row_shl:5 row_mask:0x0 bank_mask:0x0 bound_ctrl:1");
    CHECK(sb::emit::dpp_suffix_text(false,
                                     (0x140u << 8) | (0xFu << 28) |
                                         (0xAu << 24) | (1u << 18),
                                     0) ==
          " row_mirror row_mask:0xf bank_mask:0xa fi:1");
    CHECK(sb::emit::dpp_suffix_text(true, (2u << 8) | (3u << 11), 0xEA) ==
          " dpp8:[2,3,0,0,0,0,0,0] fi:1");
    CHECK(sb::emit::dpp_suffix_text(true, 2u << 8, 0) ==
          " dpp8:[2,0,0,0,0,0,0,0]");
    CHECK(sb::emit::hex_text(0x1234) == "0x1234");
    CHECK(sb::emit::label_text(0x1000, 1) == "0x1008");
    CHECK(sb::emit::smem_offset_omitted(125));
    CHECK(!sb::emit::smem_offset_omitted(0));
  }
  // Round 21: rdna2 sgpr_uses range rule + upper_lanes DMASK rule.
  {
    CHECK(sb::emit::sgpr_range(10, 64) == std::vector<std::uint64_t>({10, 11}));
    CHECK(sb::emit::sgpr_range(4, 96) ==
          std::vector<std::uint64_t>({4, 5, 6}));
    CHECK(sb::emit::sgpr_range(127, 64) == std::vector<std::uint64_t>({127}));
    CHECK(sb::emit::sgpr_range(125, 32).empty());
    CHECK(sb::emit::sgpr_range(200, 32).empty());
    CHECK(sb::emit::image_dmask_count("IMAGE_LOAD_V1", 0xF, false, 0)
              .value_or(0) == 4);
    CHECK(sb::emit::image_dmask_count("IMAGE_LOAD_V1", 0x3, true, 0)
              .value_or(0) == 1);
    CHECK(sb::emit::image_dmask_count("IMAGE_GATHER4_V1", 0xF, false, 1)
              .value_or(0) == 5);
    CHECK(sb::emit::image_dmask_count("IMAGE_GET_LOD", 0x1, false, 0)
              .value_or(0) == 1);
    CHECK(!sb::emit::image_dmask_count("IMAGE_STORE_V1", 0xF, false, 0)
               .has_value());
    CHECK(!sb::emit::image_dmask_count("V_ADD_F32", 0xF, false, 0).has_value());
  }
  // Round 25: variant/operand-literal/mnemonic/MIMG/offset facts (rdna2.rs
  // decode + operand_text + mimg_text + SMEM/MUBUF formatting rules).
  {
    using sb::emit::Variant;
    CHECK(sb::emit::variant_for_src0(true, 0xF9) == Variant::Sdwa);
    CHECK(sb::emit::variant_for_src0(true, 0xFA) == Variant::Dpp16);
    CHECK(sb::emit::variant_for_src0(true, 0xE9) == Variant::Dpp8);
    CHECK(sb::emit::variant_for_src0(true, 0xEA) == Variant::Dpp8);
    CHECK(sb::emit::variant_for_src0(true, 0x01) == Variant::Plain);
    CHECK(sb::emit::variant_for_src0(false, 0xF9) == Variant::Plain);
    CHECK(sb::emit::is_valu32_enc("ENC_VOP1"));
    CHECK(sb::emit::is_valu32_enc("ENC_VOPC"));
    CHECK(!sb::emit::is_valu32_enc("ENC_MIMG"));
    CHECK(sb::emit::is_valu_enc("ENC_VOP3"));
    CHECK(sb::emit::is_valu_enc("ENC_VOP3P"));
    CHECK(!sb::emit::is_valu_enc("ENC_SMEM"));
    // 9-bit VGPR-or-scalar split.
    CHECK(sb::emit::operand_vgpr_index("OPR_VGPR", 8, 7).value_or(99) == 7);
    CHECK(sb::emit::operand_vgpr_index("OPR_VGPR", 9, 300).value_or(99) == 44);
    CHECK(!sb::emit::operand_vgpr_index("OPR_SRC", 9, 255).has_value());
    CHECK(sb::emit::operand_vgpr_index("OPR_SRC_VGPR", 9, 256).value_or(99) ==
          0);
    CHECK(!sb::emit::operand_vgpr_index("OPR_LABEL", 9, 300).has_value());
    CHECK(sb::emit::operand_text_9bit("OPR_VGPR", 9, 300, 32, std::nullopt) ==
          "v44");
    CHECK(sb::emit::operand_text_9bit("OPR_SRC", 9, 128, 32, std::nullopt) ==
          "0");
    CHECK(sb::emit::operand_text_9bit("OPR_SRC", 9, 255, 32, 0xABu) == "0xab");
    CHECK(sb::emit::operand_text_9bit("OPR_SRC_SIMPLE", 8, 9, 32,
                                      std::nullopt) == "v9");
    // Literal-dword rule incl. the VALU hidden-source (v_nop hash) arm.
    using sb::emit::SrcOperand;
    CHECK(sb::emit::needs_literal(true, false, {}, {}));
    CHECK(sb::emit::needs_literal(
        false, false, {SrcOperand{"OPR_SRC", 255, false, false}}, {}));
    CHECK(!sb::emit::needs_literal(
        false, false, {SrcOperand{"OPR_VGPR", 255, false, false}}, {}));
    CHECK(!sb::emit::needs_literal(
        false, false, {SrcOperand{"OPR_SRC", 255, true, false}}, {}));
    CHECK(sb::emit::needs_literal(false, true, {}, {255}));
    CHECK(!sb::emit::needs_literal(false, true, {}, {1}));
    CHECK(!sb::emit::needs_literal(false, false, {}, {255}));
    // Mnemonic variant suffix.
    CHECK(sb::emit::mnemonic_with_variant("v_add_f32", Variant::Sdwa) ==
          "v_add_f32_sdwa");
    CHECK(sb::emit::mnemonic_with_variant("v_add_f32", Variant::Dpp16) ==
          "v_add_f32_dpp");
    CHECK(sb::emit::mnemonic_with_variant("v_add_f32", Variant::Dpp8) ==
          "v_add_f32_dpp8");
    CHECK(sb::emit::mnemonic_with_variant("s_barrier", Variant::Plain) ==
          "s_barrier");
    // MIMG address dwords (dimension + O/B/C + MIP/CL/L + gradients).
    CHECK(sb::emit::mimg_address_dwords("IMAGE_SAMPLE", 1, false) == 2);
    CHECK(sb::emit::mimg_address_dwords("IMAGE_SAMPLE", 2, false) == 3);
    CHECK(sb::emit::mimg_address_dwords("IMAGE_LOAD_MIP", 1, false) == 3);
    CHECK(sb::emit::mimg_address_dwords("IMAGE_SAMPLE_C", 1, false) == 3);
    CHECK(sb::emit::mimg_address_dwords("IMAGE_GET_RESINFO", 1, false) == 1);
    CHECK(sb::emit::mimg_address_dwords("IMAGE_BVH_INTERSECT_RAY", 1, false) ==
          11);
    CHECK(sb::emit::mimg_address_dwords("IMAGE_SAMPLE_D", 2, true) == 8);
    // VDATA width (stores included; write-count stays in image_dmask_count).
    CHECK(sb::emit::mimg_data_count("IMAGE_LOAD", 0xF, false, 0) == 4);
    CHECK(sb::emit::mimg_data_count("IMAGE_LOAD", 0x3, true, 0) == 1);
    CHECK(sb::emit::mimg_data_count("IMAGE_GATHER4", 0x1, false, 1) == 5);
    CHECK(sb::emit::mimg_data_count("IMAGE_STORE", 0xF, false, 0) == 4);
    CHECK(sb::emit::mimg_data_count("IMAGE_ATOMIC_CMPSWAP", 0x1, false, 0) ==
          2);
    // Offset suffixes.
    CHECK(sb::emit::smem_suffix_text(125, 0x64, 0, 0) == ", 0x64");
    CHECK(sb::emit::smem_suffix_text(125, 0, 0, 0) == ", null");
    CHECK(sb::emit::smem_suffix_text(5, 0x64, 1, 1) == " offset:0x64 glc dlc");
    CHECK(sb::emit::smem_suffix_text(5, 0, 0, 0).empty());
    CHECK(sb::emit::mem_offset_suffix_text(0, 0, 0).empty());
    CHECK(sb::emit::mem_offset_suffix_text(5, 0, 7) == " offset:5 offset1:7");
  }
  // Round 27: operand-dispatch remainder + far jumps (rdna2.rs operand_text
  // SRC0/VSRC1/LITERAL/imm-hex/SMEM arms + resolve_far_jumps + disassemble
  // unknown-dword fallback). Validated pre-write in JS (harness S-bit
  // expectation corrected: ext>>16 = 0x81 names the scalar path).
  {
    using sb::emit::Variant;
    CHECK(sb::emit::literal_operand_text(0xABu) == "0xab");
    CHECK(sb::emit::literal_operand_text(std::nullopt) == "0x0");
    CHECK(sb::emit::variant_src0_text(Variant::Sdwa, 3, 32, 0x00810000u) ==
          "s3");
    CHECK(sb::emit::variant_src0_text(Variant::Sdwa, 4, 32, 0u) == "v4");
    CHECK(sb::emit::variant_src0_text(Variant::Dpp16, 4, 32, 0x100000u) ==
          "-v4");
    CHECK(sb::emit::variant_src0_text(Variant::Plain, 5, 32, 0u) == "v5");
    CHECK(sb::emit::variant_src0_text(Variant::Dpp8, 6, 32, 0x12345678u) ==
          "v6");
    CHECK(sb::emit::vsrc1_variant_text(Variant::Sdwa, 2, 32, 0x01000000u)
              .value_or("?") == "v2");
    CHECK(sb::emit::vsrc1_variant_text(Variant::Dpp16, 4, 32, 0x00400000u)
              .value_or("?") == "-v4");
    CHECK(!sb::emit::vsrc1_variant_text(Variant::Plain, 4, 32, 0u).has_value());
    CHECK(!sb::emit::vsrc1_variant_text(Variant::Dpp8, 4, 32, 0u).has_value());
    CHECK(sb::emit::is_imm_hex("OPR_SIMM16"));
    CHECK(sb::emit::is_imm_hex("OPR_WAITCNT"));
    CHECK(sb::emit::is_imm_hex("OPR_TGT"));
    CHECK(!sb::emit::is_imm_hex("OPR_SRC"));
    CHECK(!sb::emit::is_imm_hex("OPR_VGPR"));
    CHECK(!sb::emit::is_imm_hex(""));
    CHECK(sb::emit::operand_omitted("OPR_SMEM_OFFSET", 125));
    CHECK(!sb::emit::operand_omitted("OPR_SMEM_OFFSET", 0));
    CHECK(!sb::emit::operand_omitted("OPR_SRC", 125));
    CHECK(sb::emit::hex_text_padded32(1u) == "0x00000001");
    CHECK(sb::emit::hex_text_padded32(0xABCDEFu) == "0x00abcdef");
    CHECK(sb::emit::hex_text_padded32(0xFFFFFFFFu) == "0xffffffff");
    CHECK(sb::emit::hex_text_padded32(0u) == "0x00000000");
    CHECK(sb::emit::unknown_dword_text(0xBF810000u) == ".long 0xbf810000");
    CHECK(sb::emit::far_half_constant(10, 10, 10, 130, false, std::nullopt,
                                       std::nullopt)
              .value_or(99) == 2);
    CHECK(sb::emit::far_half_constant(10, 10, 10, 255, false, std::nullopt,
                                       0x77u)
              .value_or(0) == 0x77);
    CHECK(sb::emit::far_half_constant(10, 10, 255, 10, false, 0x42u,
                                       std::nullopt)
              .value_or(0) == 0x42);
    CHECK(!sb::emit::far_half_constant(11, 10, 10, 130, false, std::nullopt,
                                        std::nullopt)
               .has_value());
    CHECK(sb::emit::far_half_constant(10, 10, 10, 130, true, std::nullopt,
                                       std::nullopt)
              .value_or(99) == 2);
    CHECK(!sb::emit::far_half_constant(10, 10, 130, 10, true, std::nullopt,
                                        std::nullopt)
               .has_value());
    CHECK(sb::emit::far_jump_target(16, 4, false) == 20);
    CHECK(sb::emit::far_jump_target(100, 100, true) == 0);
    CHECK(sb::emit::far_jump_target(0, 1, true) == 0xFFFFFFFFFFFFFFFFull);
    CHECK(sb::emit::far_sequence_valid("S_GETPC_B64", "S_ADD_U32",
                                        "S_ADDC_U32", "S_SETPC_B64", false));
    CHECK(sb::emit::far_sequence_valid("S_GETPC_B64", "S_SUB_U32",
                                        "S_SUBB_U32", "S_SETPC_B64", true));
    CHECK(!sb::emit::far_sequence_valid("S_GETPC_B64", "S_ADD_U32",
                                         "S_ADDC_U32", "S_SETPC_B64", true));
    CHECK(!sb::emit::far_sequence_valid("S_GETPC_B64", "S_SUB_U32",
                                         "S_SUBB_U32", "S_SETPC_B64", false));
    CHECK(!sb::emit::far_sequence_valid("S_MOV_B32", "S_ADD_U32", "S_ADDC_U32",
                                         "S_SETPC_B64", false));
  }
  std::printf("test_emit: PASS\n");
  return 0;
}
