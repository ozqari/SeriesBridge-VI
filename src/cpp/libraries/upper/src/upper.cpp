// Upper-lane value algebra: Word/Hi rules, operand maps, DPP, reads.

#include "sb/upper.h"

namespace sb::upper {

Word word_of(std::uint32_t v) {
  if (v == 0) return Word::Zero;
  if (v == 0xFFFFFFFFu) return Word::Ones;
  return Word::Any;
}

Word word_join(Word a, Word b) { return a == b ? a : Word::Any; }

Word word_not(Word a) {
  switch (a) {
    case Word::Zero: return Word::Ones;
    case Word::Ones: return Word::Zero;
    case Word::Any: return Word::Any;
  }
  return Word::Any;
}

Word word_and(Word a, Word b) {
  if (a == Word::Zero || b == Word::Zero) return Word::Zero;
  if (a == Word::Ones && b == Word::Ones) return Word::Ones;
  return Word::Any;
}

Word word_or(Word a, Word b) {
  return word_not(word_and(word_not(a), word_not(b)));
}

Word word_xor(Word a, Word b) {
  if (a == Word::Any || b == Word::Any) return Word::Any;
  return a == b ? Word::Zero : Word::Ones;
}

std::optional<std::uint32_t> word_value(Word w) {
  switch (w) {
    case Word::Zero: return 0u;
    case Word::Ones: return 0xFFFFFFFFu;
    case Word::Any: return std::nullopt;
  }
  return std::nullopt;
}

std::optional<Word> bitop(const std::string& op, Word a, Word b) {
  if (op == "AND") return word_and(a, b);
  if (op == "OR") return word_or(a, b);
  if (op == "XOR") return word_xor(a, b);
  if (op == "ANDN2") return word_and(a, word_not(b));
  if (op == "ORN2") return word_or(a, word_not(b));
  if (op == "NAND") return word_not(word_and(a, b));
  if (op == "NOR") return word_not(word_or(a, b));
  if (op == "XNOR") return word_not(word_xor(a, b));
  if (op == "ANDN1") return word_and(word_not(a), b);
  if (op == "ORN1") return word_or(word_not(a), b);
  return std::nullopt;
}

Hi hi_join(Hi a, Hi b) {
  if (a.kind == HiKind::Unwritten) return b;
  if (b.kind == HiKind::Unwritten) return a;
  if (a.kind == b.kind && a.value == b.value) return a;
  return Hi{HiKind::Unknown, 0};
}

SrcKind src32_kind(std::uint64_t code) {
  if ((code <= 124) || code == 126 || code == 127) return SrcKind::State;
  if (code == 125 || code == 128) return SrcKind::Zero;
  if (code == 193) return SrcKind::Ones;
  if (code == 255) return SrcKind::Literal;
  return SrcKind::Other;
}

Src64 src64_kind(std::uint64_t code) {
  if ((code <= 123) || code == 126) return {SrcKind::State, SrcKind::State};
  if (code == 125 || code == 128) return {SrcKind::Zero, SrcKind::Zero};
  if (code >= 129 && code <= 192) return {SrcKind::Other, SrcKind::Zero};
  if (code == 193) return {SrcKind::Ones, SrcKind::Ones};
  if (code >= 194 && code <= 208) return {SrcKind::Other, SrcKind::Ones};
  if (code == 255) return {SrcKind::Literal, SrcKind::Zero};
  return {SrcKind::Other, SrcKind::Other};
}

std::optional<std::uint32_t> f32_bits(std::uint64_t code) {
  switch (code) {
    case 240: return 0x3F000000u;  // 0.5
    case 241: return 0xBF000000u;  // -0.5
    case 242: return 0x3F800000u;  // 1.0
    case 243: return 0xBF800000u;  // -1.0
    case 244: return 0x40000000u;  // 2.0
    case 245: return 0xC0000000u;  // -2.0
    case 246: return 0x40800000u;  // 4.0
    case 247: return 0xC0800000u;  // -4.0
    case 248: return 0x3E22F983u;  // 0.15915494
    default: return std::nullopt;
  }
}

LaneOp lane_operand(std::uint64_t code,
                    std::optional<std::uint32_t> literal) {
  if (code >= 128 && code <= 192) {
    return {true, static_cast<std::uint32_t>(code - 128) & 63};
  }
  if (code >= 193 && code <= 208) {
    const auto neg = static_cast<std::uint32_t>(
        -(static_cast<std::int64_t>(code - 192)));
    return {true, neg & 63};
  }
  if (code >= 240 && code <= 248) {
    return {true, f32_bits(code).value_or(0) & 63};
  }
  if (code == 255 && literal.has_value()) {
    return {true, literal.value() & 63};
  }
  if (code == 125) return {true, 0};
  return {false, 0};
}

Hi lane_value_operand(std::uint64_t code, Hi upper,
                      std::optional<Word> state_word,
                      std::optional<std::uint32_t> literal) {
  if (code >= 256 && code <= 511) return upper;
  if (code >= 128 && code <= 192) {
    return {HiKind::Const, static_cast<std::uint32_t>(code - 128)};
  }
  if (code >= 193 && code <= 208) {
    return {HiKind::Const, static_cast<std::uint32_t>(
                               -(static_cast<std::int64_t>(code - 192)))};
  }
  if (code >= 240 && code <= 248) {
    return {HiKind::Const, f32_bits(code).value_or(0)};
  }
  if (code == 255) {
    if (literal.has_value()) return {HiKind::Const, literal.value()};
    return {HiKind::Unknown, 0};
  }
  // Any other scalar code reads the state word, if it has one.
  if (state_word.has_value()) {
    auto v = word_value(state_word.value());
    if (v.has_value()) return {HiKind::Const, v.value()};
  }
  return {HiKind::Unknown, 0};
}

std::optional<Hi> binary_hi(const std::string& name, Hi a, Hi b) {
  const bool supported =
      name == "V_MIN_U32" || name == "V_MAX_U32" ||
      name == "V_MIN_I32" || name == "V_MAX_I32" || name == "V_OR_B32" ||
      name == "V_AND_B32" || name == "V_XOR_B32" || name == "V_ADD_NC_U32";
  if (!supported) return std::nullopt;
  auto fold = [&](std::uint32_t x, std::uint32_t y) -> std::uint32_t {
    if (name == "V_MIN_U32") return x < y ? x : y;
    if (name == "V_MAX_U32") return x > y ? x : y;
    if (name == "V_MIN_I32") {
      const auto sx = static_cast<std::int32_t>(x);
      const auto sy = static_cast<std::int32_t>(y);
      return static_cast<std::uint32_t>(sx < sy ? sx : sy);
    }
    if (name == "V_MAX_I32") {
      const auto sx = static_cast<std::int32_t>(x);
      const auto sy = static_cast<std::int32_t>(y);
      return static_cast<std::uint32_t>(sx > sy ? sx : sy);
    }
    if (name == "V_OR_B32") return x | y;
    if (name == "V_AND_B32") return x & y;
    if (name == "V_XOR_B32") return x ^ y;
    return x + y;  // V_ADD_NC_U32 wraps
  };
  auto absorbing = [&](std::uint32_t c) {
    if (name == "V_AND_B32" || name == "V_MIN_U32") return c == 0;
    if (name == "V_OR_B32" || name == "V_MAX_U32") return c == 0xFFFFFFFFu;
    if (name == "V_MIN_I32")
      return c == static_cast<std::uint32_t>(static_cast<std::int32_t>(0x80000000));
    if (name == "V_MAX_I32")
      return c == static_cast<std::uint32_t>(0x7FFFFFFF);
    return false;
  };
  if (a.kind == HiKind::Const && b.kind == HiKind::Const) {
    return Hi{HiKind::Const, fold(a.value, b.value)};
  }
  if (a.kind == HiKind::Unknown || a.kind == HiKind::Shadow ||
      b.kind == HiKind::Unknown || b.kind == HiKind::Shadow) {
    return Hi{HiKind::Unknown, 0};
  }
  if (a.kind == HiKind::Const && b.kind == HiKind::Unwritten &&
      absorbing(a.value)) {
    return Hi{HiKind::Const, a.value};
  }
  if (b.kind == HiKind::Const && a.kind == HiKind::Unwritten &&
      absorbing(b.value)) {
    return Hi{HiKind::Const, b.value};
  }
  if (name == "V_XOR_B32") return Hi{HiKind::Unknown, 0};
  return Hi{HiKind::Unwritten, 0};
}

DppLane dpp16_lane(std::uint64_t ctrl, std::uint32_t lane) {
  const std::uint32_t n = static_cast<std::uint32_t>(ctrl & 15);
  const std::uint32_t row = lane & ~15u;
  const std::uint32_t i = lane & 15;
  if (ctrl <= 0x0FF) {
    const std::uint32_t sel =
        (lane & ~3u) | ((static_cast<std::uint32_t>(ctrl >> (2 * (lane & 3)))) & 3);
    return {true, true, sel};
  }
  if (ctrl >= 0x101 && ctrl <= 0x10F) {
    if (i + n < 16) return {true, true, lane + n};
    return {true, false, 0};
  }
  if (ctrl >= 0x111 && ctrl <= 0x11F) {
    if (i >= n) return {true, true, lane - n};
    return {true, false, 0};
  }
  if (ctrl >= 0x121 && ctrl <= 0x12F) {
    return {true, true, row | ((i + 16 - n) & 15)};
  }
  if (ctrl == 0x140) return {true, true, row | (15 - i)};
  if (ctrl == 0x141) return {true, true, row | (i & 8) | (7 - (i & 7))};
  if (ctrl >= 0x150 && ctrl <= 0x15F) return {true, true, row | n};
  if (ctrl >= 0x160 && ctrl <= 0x16F) return {true, true, lane ^ n};
  return {false, false, 0};
}

Word entry_word(unsigned reg) {
  if (reg == 125 || reg == 127) return Word::Zero;
  return Word::Any;
}

bool set_writes_reg(std::uint64_t r) { return r < 128 && r != 125; }

const char* read_label(ReadKind r) {
  switch (r) {
    case ReadKind::Native:
      return "lanes >= 32 never written (or inactive)";
    case ReadKind::Const:
      return "lane >= 32 holds a constant (whole-wave identity)";
    case ReadKind::Shadow:
      return "spill slot from its v_writelane shadow";
    case ReadKind::Unknown:
      return "not followed";
  }
  return "not followed";
}

const char* hazard_label(const std::string& inst, bool lane_is_const) {
  if (inst == "V_READLANE_B32") {
    return lane_is_const ? "v_readlane: lane >= 32"
                         : "v_readlane: lane number from an SGPR";
  }
  return "ds_(b)permute: arbitrary lane";
}

}  // namespace sb::upper
