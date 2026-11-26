#pragma once
// Upper-lane value algebra for wave64-in-32-lane-waves (portable, ISA-free).
//
// Value facts from the fetched XCL code
// (scratch/code/xcl/crates/xcl/src/gpu/recomp/upper_lanes.rs, GPL-2.0-only —
// independent implementation of the observed rules, no code copied):
//   Word (one SGPR word as Zero/Ones/Any): of(0)=Zero, of(MAX)=Ones;
//     join = same else Any; not flips Zero/Ones; and: Zero wins, Ones&Ones;
//     or = De Morgan; xor: Any->Any, equal->Zero, else Ones; value().
//   bitop by name's second part: AND OR XOR ANDN2 ORN2 NAND NOR XNOR ANDN1.
//   Hi (lane >= 32 of a VGPR): Unwritten/Const/Shadow/Unknown; join lets
//     Unwritten take the other, equal else Unknown.
//   src32(code): 0..=124,126,127 state; 125,128 Zero; 193 Ones; 255 literal
//     (Word::of) else Any; other codes Any. src64(code): pairs as
//     (state[c],state[c+1]) for 0..=123,126; (Zero,Zero) for 125,128;
//     (Any,Zero) 129..192; (Ones,Ones) 193; (Any,Ones) 194..208;
//     (literal,Zero) 255; else (Any,Any).
//   lane_operand(SRC1 code): 128..192 Const(code-128)&63; 193..208
//     Const(-(code-192))&63; 240..248 Const(f32bits&63); 255 literal&63 else
//     Sgpr; 125 Const(0); else Sgpr.
//   operand(code): 256..511 upper[code-256][lane]; 128..192 Const(code-128);
//     193..208 Const(-(code-192)); 240..248 Const(f32bits); 255 literal else
//     Unknown; else state-word value else Unknown.
//   binary (per-lane integer ALU): V_MIN/MAX_U32, V_MIN/MAX_I32, V_OR/AND/
//     XOR_B32, V_ADD_NC_U32; absorbing Const (AND/MIN_U32:0, OR/MAX_U32:MAX,
//     MIN_I32:INT_MIN, MAX_I32:INT_MAX) decides vs Unwritten; (Const,Const)
//     folds; Unknown/Shadow poisons; XOR never folds mixed; else Unwritten.
//   dpp16_lane(ctrl, lane): quad permute / shift-up/down / rotate / mirror /
//     mirror-half / broadcast / xor rows; out-of-range or unknown ctrl has
//     no source. n = ctrl&15, row = lane&~15, i = lane&15.
//   Entry: s[125] (NULL) and s[127] (EXEC-hi: lanes 32..63 unpopulated) are
//     Zero, the rest Any. set() writes r < 128 except 125.
//   Read: Native (unwritten/inactive lanes) / Const / Shadow (spill slot) /
//     Unknown (hazard): "v_readlane: lane >= 32", "v_readlane: lane number
//     from an SGPR", "ds_(b)permute: arbitrary lane".

#include <cstdint>
#include <optional>
#include <string>

namespace sb::upper {

enum class Word { Zero, Ones, Any };

[[nodiscard]] Word word_of(std::uint32_t v);
[[nodiscard]] Word word_join(Word a, Word b);
[[nodiscard]] Word word_not(Word a);
[[nodiscard]] Word word_and(Word a, Word b);
[[nodiscard]] Word word_or(Word a, Word b);
[[nodiscard]] Word word_xor(Word a, Word b);
[[nodiscard]] std::optional<std::uint32_t> word_value(Word w);
[[nodiscard]] std::optional<Word> bitop(const std::string& op, Word a,
                                        Word b);

enum class HiKind { Unwritten, Const, Shadow, Unknown };

struct Hi {
  HiKind kind = HiKind::Unknown;
  std::uint32_t value = 0;  // valid when kind == Const
};

[[nodiscard]] Hi hi_join(Hi a, Hi b);

enum class SrcKind { State, Zero, Ones, Literal, Other };

[[nodiscard]] SrcKind src32_kind(std::uint64_t code);

struct Src64 {
  SrcKind lo = SrcKind::Other;
  SrcKind hi = SrcKind::Other;
};

[[nodiscard]] Src64 src64_kind(std::uint64_t code);

struct LaneOp {
  bool is_const = false;
  std::uint32_t lane = 0;
};

[[nodiscard]] LaneOp lane_operand(std::uint64_t code,
                                  std::optional<std::uint32_t> literal);
[[nodiscard]] std::optional<std::uint32_t> f32_bits(std::uint64_t code);

[[nodiscard]] Hi lane_value_operand(std::uint64_t code, Hi upper,
                                    std::optional<Word> state_word,
                                    std::optional<std::uint32_t> literal);

[[nodiscard]] std::optional<Hi> binary_hi(const std::string& name, Hi a,
                                          Hi b);

// DPP16 cross-lane source of `lane`: supported=false for unknownctrl;
// has_source=false when the lane is masked out of range.
struct DppLane {
  bool supported = false;
  bool has_source = false;
  std::uint32_t lane = 0;
};

[[nodiscard]] DppLane dpp16_lane(std::uint64_t ctrl, std::uint32_t lane);

[[nodiscard]] Word entry_word(unsigned reg);
[[nodiscard]] bool set_writes_reg(std::uint64_t r);

enum class ReadKind { Native, Const, Shadow, Unknown };

[[nodiscard]] const char* read_label(ReadKind r);
[[nodiscard]] const char* hazard_label(const std::string& inst,
                                       bool lane_is_const);

}  // namespace sb::upper
