// Instruction-semantics subset: no-op set, scalar/literal names, VOPC math.

#include "sb/emit.h"

#include <algorithm>
#include <cstdio>

namespace sb::emit {
namespace {

const char* kNoops[] = {
    "s_nop",           "s_waitcnt",       "s_waitcnt_vscnt",
    "s_waitcnt_vmcnt", "s_waitcnt_expcnt", "s_waitcnt_lgkmcnt",
    "s_waitcnt_depctr", "s_inst_prefetch",  "s_clause",
    "s_code_end",      "s_setprio",       "s_sleep",
    "s_icache_inv",    "s_dcache_inv",    "s_gl1_inv",
    "s_ttracedata",    "s_ttracedata_imm", "v_nop",
    "s_denorm_mode",   "s_sendmsg",       "s_sendmsghalt",
    "s_set_gpr_idx_off", "s_version",     "buffer_gl0_inv",
    "buffer_gl1_inv",  "ds_nop",
};

std::optional<std::string> rel(const std::string& r, const std::string& a,
                               const std::string& b) {
  if (r == "lt") return a + " < " + b;
  if (r == "eq") return a + " == " + b;
  if (r == "le") return a + " <= " + b;
  if (r == "gt") return a + " > " + b;
  if (r == "ge") return a + " >= " + b;
  if (r == "lg") return "or(" + a + " < " + b + ", " + a + " > " + b + ")";
  return std::nullopt;
}

}  // namespace

bool is_noop(const std::string& mnemonic) {
  for (const char* n : kNoops) {
    if (mnemonic == n) return true;
  }
  return false;
}

std::optional<std::string> scalar_name(std::uint64_t code) {
  if (code <= 105) return "s" + std::to_string(code);
  if (code == 106) return "vcc_lo";
  if (code == 107) return "vcc_hi";
  if (code >= 108 && code <= 123) {
    return "ttmp" + std::to_string(code - 108);
  }
  if (code == 124) return "m0";
  if (code == 126) return "exec_lo";
  if (code == 127) return "exec_hi";
  return std::nullopt;
}

std::string reg_range(const std::string& prefix, std::uint64_t n,
                      std::uint16_t size) {
  std::uint64_t k = (static_cast<std::uint64_t>(size) + 31u) / 32u;
  if (k < 1) k = 1;
  if (k == 1) return prefix + std::to_string(n);
  char b[96];
  std::snprintf(b, sizeof(b), "%s[%llu:%llu]", prefix.c_str(),
                static_cast<unsigned long long>(n),
                static_cast<unsigned long long>(n + k - 1));
  return b;
}

std::string scalar_text(std::uint64_t code, std::uint16_t size,
                        std::optional<std::uint32_t> literal) {
  const bool wide = size > 32;
  if (code <= 105) return reg_range("s", code, size);
  if (code == 106) return wide ? "vcc" : "vcc_lo";
  if (code == 107) return "vcc_hi";
  if (code >= 108 && code <= 123) return reg_range("ttmp", code - 108, size);
  if (code == 124) return "m0";
  if (code == 125) return "null";
  if (code == 126) return wide ? "exec" : "exec_lo";
  if (code == 127) return "exec_hi";
  if (code == 128) return "0";
  if (code >= 129 && code <= 192) return std::to_string(code - 128);
  if (code >= 193 && code <= 208)
    return "-" + std::to_string(code - 192);
  if (code == 235) return "src_shared_base";
  if (code == 236) return "src_shared_limit";
  if (code == 237) return "src_private_base";
  if (code == 238) return "src_private_limit";
  if (code == 239) return "src_pops_exiting_wave_id";
  if (code == 240) return "0.5";
  if (code == 241) return "-0.5";
  if (code == 242) return "1.0";
  if (code == 243) return "-1.0";
  if (code == 244) return "2.0";
  if (code == 245) return "-2.0";
  if (code == 246) return "4.0";
  if (code == 247) return "-4.0";
  if (code == 248) return "0.15915494";
  if (code == 251) return "src_vccz";
  if (code == 252) return "src_execz";
  if (code == 253) return "src_scc";
  if (code == 254) return "src_lds_direct";
  if (code == 255) {
    char b[32];
    std::snprintf(b, sizeof(b), "0x%x", literal.value_or(0));
    return b;
  }
  return "?" + std::to_string(code);
}

std::optional<std::uint32_t> scalar_int(
    std::uint64_t code, std::optional<std::uint32_t> literal) {
  if (code >= 128 && code <= 192) return static_cast<std::uint32_t>(code - 128);
  if (code >= 193 && code <= 208) {
    const std::int32_t neg = -static_cast<std::int32_t>(code - 192);
    return static_cast<std::uint32_t>(neg);
  }
  if (code == 255) return literal;
  return std::nullopt;
}

std::uint64_t register_scale(const std::string& field) {
  if (field == "SBASE") return 2;
  if (field == "SRSRC" || field == "SSAMP") return 4;
  return 1;
}

std::uint64_t branch_target(std::uint64_t pc, std::uint16_t simm16) {
  const std::int32_t off = static_cast<std::int16_t>(simm16);
  const std::int64_t delta =
      4 + static_cast<std::int64_t>(off) * 4;
  return static_cast<std::uint64_t>(static_cast<std::int64_t>(pc) + delta);
}

bool can_select_literal(const std::string& ty) {
  return ty == "OPR_SRC" || ty == "OPR_SRC_NOLDS" ||
         ty == "OPR_SRC_VGPR" || ty == "OPR_SSRC" ||
         ty == "OPR_SSRC_NOLDS" || ty == "OPR_SSRC_LANESEL" ||
         ty == "OPR_SIMM32";
}

std::optional<float> f32_const(std::uint64_t code) {
  switch (code) {
    case 240: return 0.5f;
    case 241: return -0.5f;
    case 242: return 1.0f;
    case 243: return -1.0f;
    case 244: return 2.0f;
    case 245: return -2.0f;
    case 246: return 4.0f;
    case 247: return -4.0f;
    case 248: return 0.15915494f;
    default: return std::nullopt;
  }
}

std::optional<std::uint32_t> f16_const(std::uint64_t code) {
  switch (code) {
    case 240: return 0x3800u;
    case 241: return 0xB800u;
    case 242: return 0x3C00u;
    case 243: return 0xBC00u;
    case 244: return 0x4000u;
    case 245: return 0xC000u;
    case 246: return 0x4400u;
    case 247: return 0xC400u;
    case 248: return 0x3118u;
    default: return std::nullopt;
  }
}

std::optional<std::string> float_compare(const std::string& op,
                                         const std::string& a,
                                         const std::string& b,
                                         const std::string& isnan) {
  const std::string nan = "or(" + isnan + "(" + a + "), " + isnan + "(" + b + "))";
  if (op == "f") return "false";
  if (op == "t" || op == "tru") return "true";
  if (op == "o") return "!" + nan;
  if (op == "u") return nan;
  if (!op.empty() && op[0] == 'n') {
    auto r = rel(op.substr(1), a, b);
    if (!r.has_value()) return std::nullopt;
    return "or(" + nan + ", !(" + r.value() + "))";
  }
  auto r = rel(op, a, b);
  if (!r.has_value()) return std::nullopt;
  return "and(!" + nan + ", " + r.value() + ")";
}

std::vector<std::uint64_t> image_write_srsrcs(
    const std::vector<ImageOp>& ops) {
  std::vector<std::uint64_t> v;
  for (const auto& op : ops) {
    if (op.is_mimg && op.is_store_or_atomic) v.push_back(op.srsrc);
  }
  std::sort(v.begin(), v.end());
  v.erase(std::unique(v.begin(), v.end()), v.end());
  if (v.size() > 16) v.resize(16);
  return v;
}

std::vector<std::uint64_t> sgpr_range(std::uint64_t base_scaled,
                                       std::uint32_t size_bits) {
  if (base_scaled > 127 || base_scaled == 125) return {};
  std::uint64_t n = (static_cast<std::uint64_t>(size_bits) + 31u) / 32u;
  if (n < 1) n = 1;
  std::uint64_t end = base_scaled + n;
  if (end > 128) end = 128;
  std::vector<std::uint64_t> out;
  for (std::uint64_t r = base_scaled; r < end; ++r) out.push_back(r);
  return out;
}

std::optional<std::uint64_t> image_dmask_count(const std::string& mnemonic,
                                               std::uint32_t dmask, bool d16,
                                               std::uint32_t tfe_lwe) {
  const bool counted = mnemonic.rfind("IMAGE_SAMPLE", 0) == 0 ||
                       mnemonic.rfind("IMAGE_GATHER4", 0) == 0 ||
                       mnemonic.rfind("IMAGE_LOAD", 0) == 0 ||
                       mnemonic == "IMAGE_GET_LOD";
  if (!counted) return std::nullopt;
  std::uint64_t n;
  if (mnemonic.rfind("IMAGE_GATHER4", 0) == 0) {
    n = 4;
  } else {
    n = 0;
    for (std::uint32_t m = dmask; m != 0; m &= m - 1) n += 1;
    if (n < 1) n = 1;
  }
  if (d16) n = (n + 1) / 2;
  n += tfe_lwe & 1u;
  return n;
}

std::string sdwa_source(std::uint64_t v, std::uint16_t size,
                        std::uint32_t m) {
  std::string s = ((m >> 7) & 1u) != 0u
                      ? scalar_text(v, size, std::nullopt)
                      : reg_range("v", v, size);
  if (((m >> 5) & 1u) != 0u) s = "|" + s + "|";
  if (((m >> 4) & 1u) != 0u) s.insert(s.begin(), '-');
  if (((m >> 3) & 1u) != 0u) s = "sext(" + s + ")";
  return s;
}

std::string dpp_source(std::uint64_t v, std::uint16_t size,
                       std::uint32_t m) {
  std::string s = reg_range("v", v, size);
  if (((m >> 1) & 1u) != 0u) s = "|" + s + "|";
  if ((m & 1u) != 0u) s.insert(s.begin(), '-');
  return s;
}

std::string sdwa_sel_name(std::uint32_t sel) {
  static const char* kSel[] = {"BYTE_0", "BYTE_1", "BYTE_2", "BYTE_3",
                               "WORD_0", "WORD_1", "DWORD"};
  if (sel < 7) return kSel[sel];
  return std::to_string(sel);
}

std::string sdwa_unused_name(std::uint32_t u) {
  static const char* kUnused[] = {"UNUSED_PAD", "UNUSED_SEXT",
                                  "UNUSED_PRESERVE"};
  if (u < 3) return kUnused[u];
  return std::to_string(u);
}

std::string sdwa_modifiers_text(bool is_vopc, bool is_vop1,
                                std::uint32_t ext) {
  std::string s;
  if (!is_vopc) {
    if (((ext >> 13) & 1u) != 0u) s += " clamp";
    static const char* kMul[] = {"", " mul:2", " mul:4", " div:2"};
    s += kMul[(ext >> 14) & 3u];
    s += " dst_sel:" + sdwa_sel_name((ext >> 8) & 7u) +
         " dst_unused:" + sdwa_unused_name((ext >> 11) & 3u);
  }
  s += " src0_sel:" + sdwa_sel_name((ext >> 16) & 7u);
  if (!is_vop1) s += " src1_sel:" + sdwa_sel_name((ext >> 24) & 7u);
  return s;
}

std::optional<std::uint64_t> sdwa_compare_code(bool is_sdwa, bool is_vopc,
                                               std::uint32_t ext) {
  if (is_sdwa && is_vopc && ((ext >> 15) & 1u) != 0u) {
    return (ext >> 8) & 0x7Fu;
  }
  return std::nullopt;
}

std::string dpp_ctrl_text(std::uint32_t ctrl) {
  char b[64];
  if (ctrl <= 0xFF) {
    std::snprintf(b, sizeof(b), " quad_perm:[%u,%u,%u,%u]", ctrl & 3u,
                  (ctrl >> 2) & 3u, (ctrl >> 4) & 3u, (ctrl >> 6) & 3u);
    return b;
  }
  if (ctrl >= 0x101 && ctrl <= 0x10F) return " row_shl:" + std::to_string(ctrl & 15u);
  if (ctrl >= 0x111 && ctrl <= 0x11F) return " row_shr:" + std::to_string(ctrl & 15u);
  if (ctrl >= 0x121 && ctrl <= 0x12F) return " row_ror:" + std::to_string(ctrl & 15u);
  if (ctrl == 0x140) return " row_mirror";
  if (ctrl == 0x141) return " row_half_mirror";
  if (ctrl >= 0x150 && ctrl <= 0x15F) {
    return " row_share:" + std::to_string(ctrl & 15u);
  }
  if (ctrl >= 0x160 && ctrl <= 0x16F) {
    return " row_xmask:" + std::to_string(ctrl & 15u);
  }
  std::snprintf(b, sizeof(b), " dpp_ctrl:0x%x", ctrl);
  return b;
}

std::string dpp_suffix_text(bool is_dpp8, std::uint32_t ext,
                            std::uint32_t word0) {
  if (is_dpp8) {
    std::string s = " dpp8:[";
    for (int i = 0; i < 8; ++i) {
      if (i != 0) s += ",";
      s += std::to_string((ext >> (8 + 3 * i)) & 7u);
    }
    s += "]";
    if ((word0 & 0x1FFu) == 0xEAu) s += " fi:1";
    return s;
  }
  char b[64];
  std::string s = dpp_ctrl_text((ext >> 8) & 0x1FFu);
  std::snprintf(b, sizeof(b), " row_mask:0x%x bank_mask:0x%x", ext >> 28,
                (ext >> 24) & 15u);
  s += b;
  if (((ext >> 19) & 1u) != 0u) s += " bound_ctrl:1";
  if (((ext >> 18) & 1u) != 0u) s += " fi:1";
  return s;
}

std::string hex_text(std::uint64_t v) {
  char b[32];
  std::snprintf(b, sizeof(b), "0x%llx",
                static_cast<unsigned long long>(v));
  return b;
}

std::string label_text(std::uint64_t pc, std::uint16_t v) {
  return hex_text(branch_target(pc, v));
}

namespace {
bool starts_with(const std::string& s, const std::string& prefix) {
  return s.compare(0, prefix.size(), prefix) == 0;
}

bool has_token(const std::string& name, const std::string& token) {
  std::size_t i = 0;
  while (i <= name.size()) {
    const std::size_t j = name.find('_', i);
    const std::string part =
        (j == std::string::npos) ? name.substr(i) : name.substr(i, j - i);
    if (part == token) return true;
    if (j == std::string::npos) break;
    i = j + 1;
  }
  return false;
}

std::uint64_t popcount32(std::uint32_t v) {
  std::uint64_t n = 0;
  while (v != 0) {
    n += v & 1u;
    v >>= 1;
  }
  return n;
}
}  // namespace

std::optional<std::uint64_t> operand_vgpr_index(const std::string& ty,
                                                std::uint32_t width,
                                                std::uint64_t v) {
  if ((ty == "OPR_VGPR" || ty == "OPR_VGPR_OR_LDS") && width <= 8) return v;
  if (width >= 9 &&
      (starts_with(ty, "OPR_SRC") || starts_with(ty, "OPR_VGPR")) &&
      v >= 256) {
    return v - 256;
  }
  return std::nullopt;
}

std::string operand_text_9bit(const std::string& ty, std::uint32_t width,
                              std::uint64_t v, std::uint16_t size,
                              std::optional<std::uint32_t> literal) {
  if (const auto idx = operand_vgpr_index(ty, width, v); idx.has_value()) {
    return reg_range("v", *idx, size);
  }
  if (ty == "OPR_SRC_SIMPLE") return reg_range("v", v, size);
  return scalar_text(v, size, literal);
}

bool needs_literal(bool always_literal, bool is_valu,
                   const std::vector<SrcOperand>& operands,
                   const std::vector<std::uint64_t>& src012_values) {
  if (always_literal) return true;
  for (const auto& o : operands) {
    if (!o.implicit && o.value == 255 && can_select_literal(o.ty)) return true;
  }
  // VALU hidden-literal rule: any SRC0/1/2 field selecting 255 fetches the
  // dword even when the opcode ignores that source.
  if (is_valu) {
    for (const auto v : src012_values) {
      if (v == 255) return true;
    }
  }
  return false;
}

std::string mnemonic_with_variant(const std::string& base_lower,
                                  Variant variant) {
  switch (variant) {
    case Variant::Sdwa: return base_lower + "_sdwa";
    case Variant::Dpp16: return base_lower + "_dpp";
    case Variant::Dpp8: return base_lower + "_dpp8";
    case Variant::Plain: break;
  }
  return base_lower;
}

std::uint64_t mimg_address_dwords(const std::string& mnemonic,
                                  std::uint64_t dim, bool a16) {
  static const std::uint64_t kCoords[8] = {1, 2, 3, 3, 2, 3, 3, 4};
  static const std::uint64_t kGradients[8] = {2, 4, 6, 4, 2, 4, 0, 0};
  if (mnemonic.find("BVH") != std::string::npos) {
    const std::uint64_t base =
        (mnemonic.find("BVH64") != std::string::npos) ? 12 : 11;
    return base - (a16 ? 3 : 0);
  }
  if (mnemonic == "IMAGE_GET_RESINFO") return 1;
  const std::uint64_t d = (dim < 8) ? dim : 0;
  const bool mip = has_token(mnemonic, "MIP") || has_token(mnemonic, "CL") ||
                   has_token(mnemonic, "L");
  const std::uint64_t components = kCoords[d] + (mip ? 1 : 0);
  std::uint64_t n =
      (has_token(mnemonic, "O") ? 1 : 0) + (has_token(mnemonic, "B") ? 1 : 0) +
      (has_token(mnemonic, "C") ? 1 : 0) +
      (a16 ? (components + 1) / 2 : components);
  if (has_token(mnemonic, "D") || has_token(mnemonic, "CD")) {
    if (has_token(mnemonic, "G16")) {
      n += ((kGradients[d] / 2) + 1) / 2 * 2;  // pairs, rounded up to even
    } else {
      n += kGradients[d];
    }
  }
  return n;
}

std::uint64_t mimg_data_count(const std::string& mnemonic, std::uint32_t dmask,
                              bool d16, std::uint32_t tfe) {
  if (mnemonic.find("BVH") != std::string::npos) return 4;
  const std::uint64_t least =
      (mnemonic.find("CMPSWAP") != std::string::npos) ? 2 : 1;
  std::uint64_t n = mnemonic.rfind("IMAGE_GATHER4", 0) == 0
                        ? 4
                        : std::max(popcount32(dmask), least);
  if (d16) n = (n + 1) / 2;
  return n + (tfe & 1u);
}

std::string smem_suffix_text(std::uint64_t soffset, std::uint64_t offset,
                             std::uint32_t glc, std::uint32_t dlc) {
  std::string s;
  if (soffset == 125) {
    s += (offset != 0) ? ", " + hex_text(offset) : ", null";
  } else if (offset != 0) {
    s += " offset:" + hex_text(offset);
  }
  if (glc == 1) s += " glc";
  if (dlc == 1) s += " dlc";
  return s;
}

std::string mem_offset_suffix_text(std::uint64_t offset, std::uint64_t offset0,
                                   std::uint64_t offset1) {
  std::string s;
  if (offset != 0) s += " offset:" + std::to_string(offset);
  if (offset0 != 0) s += " offset0:" + std::to_string(offset0);
  if (offset1 != 0) s += " offset1:" + std::to_string(offset1);
  return s;
}

std::string literal_operand_text(std::optional<std::uint32_t> literal) {
  return hex_text(literal.value_or(0));
}

std::string variant_src0_text(Variant variant, std::uint64_t v,
                              std::uint16_t size, std::uint32_t ext) {
  switch (variant) {
    case Variant::Sdwa: return sdwa_source(v, size, ext >> 16);
    case Variant::Dpp16: return dpp_source(v, size, ext >> 20);
    case Variant::Dpp8:
    case Variant::Plain: break;
  }
  return reg_range("v", v, size);
}

std::optional<std::string> vsrc1_variant_text(Variant variant, std::uint64_t v,
                                              std::uint16_t size,
                                              std::uint32_t ext) {
  switch (variant) {
    case Variant::Sdwa: return sdwa_source(v, size, ext >> 24);
    case Variant::Dpp16: return dpp_source(v, size, ext >> 22);
    case Variant::Dpp8:
    case Variant::Plain: break;
  }
  return std::nullopt;
}

bool is_imm_hex(const std::string& ty) {
  return ty == "OPR_SIMM16" || ty == "OPR_WAITCNT" || ty == "OPR_HWREG" ||
         ty == "OPR_SENDMSG" || ty == "OPR_CLAUSE" || ty == "OPR_VERSION" ||
         ty == "OPR_WAITCNT_DEPCTR" || ty == "OPR_TGT";
}

std::string hex_text_padded32(std::uint32_t v) {
  char b[16];
  std::snprintf(b, sizeof(b), "0x%08x", v);
  return b;
}

std::string unknown_dword_text(std::uint32_t v) {
  return ".long " + hex_text_padded32(v);
}

std::optional<std::uint32_t> far_half_constant(
    std::uint64_t sdst, std::uint64_t reg, std::uint64_t ssrc0,
    std::uint64_t ssrc1, bool is_sub, std::optional<std::uint32_t> lit0,
    std::optional<std::uint32_t> lit1) {
  if (sdst != reg) return std::nullopt;
  if (ssrc0 == reg) return scalar_int(ssrc1, lit1);
  if (ssrc1 == reg && !is_sub) return scalar_int(ssrc0, lit0);
  return std::nullopt;
}

bool far_sequence_valid(const std::string& get_name,
                        const std::string& lo_name,
                        const std::string& hi_name,
                        const std::string& set_name, bool is_sub) {
  if (get_name != "S_GETPC_B64" || set_name != "S_SETPC_B64") return false;
  if (is_sub) return lo_name == "S_SUB_U32" && hi_name == "S_SUBB_U32";
  return lo_name == "S_ADD_U32" && hi_name == "S_ADDC_U32";
}

}  // namespace sb::emit
