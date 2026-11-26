// RDNA scan foundation: program splitting, literal rule, console opcode
// facts, stage names, wave flag. All bounds-checked; no ISA tables copied.

#include "sb/rdna.h"

namespace sb::rdna {

namespace {
const ConsoleOp kConsoleOps[] = {
    {"v_mac_f32", 2, 0x1Fu, false},
    {"v_mac_f32", 3, 0x11Fu, false},
    {"v_madmk_f32", 2, 0x20u, true},
    {"v_madak_f32", 2, 0x21u, true},
    {"v_mad_f32", 3, 0x141u, false},
};
}  // namespace

const ConsoleOp* find_console_op(unsigned encoding, std::uint32_t opcode) {
  for (const auto& op : kConsoleOps) {
    if (op.encoding == encoding && op.opcode == opcode) {
      return &op;
    }
  }
  return nullptr;
}

const char* hw_stage_name(unsigned hw) {
  switch (hw) {
    case 0:
      return "LS";
    case 1:
      return "HS";
    case 2:
      return "ES";
    case 3:
      return "GS";
    case 4:
      return "VS";
    case 5:
      return "PS";
    case 6:
      return "CS";
    case 7:
      return "NGG";
    default:
      return "hw#?";
  }
}

const char* api_stage_name(unsigned api) {
  switch (api) {
    case 0:
      return "VS";
    case 1:
      return "PS";
    case 2:
      return "GS";
    case 3:
      return "CS";
    case 6:
      return "MS";
    default:
      return "api#?";
  }
}

ValueOr<std::vector<std::vector<std::uint32_t>>> split_programs(const std::uint32_t* words,
                                                                std::size_t count) {
  if (words == nullptr && count != 0) {
    return ValueOr<std::vector<std::vector<std::uint32_t>>>::Err("null words");
  }
  if (count == 0) {
    return ValueOr<std::vector<std::vector<std::uint32_t>>>::Err("empty stream");
  }
  if (count > 64u * 1024u * 1024u) {
    return ValueOr<std::vector<std::vector<std::uint32_t>>>::Err("stream exceeds cap");
  }
  std::vector<std::vector<std::uint32_t>> programs;
  std::vector<std::uint32_t> cur;
  cur.reserve(64);
  for (std::size_t i = 0; i < count; ++i) {
    const std::uint32_t w = words[i];
    if (w == kCodeEnd) {
      continue;  // padding between programs
    }
    cur.push_back(w);
    if (w == kEndPgm) {
      if (cur.size() > 1 || cur[0] == kEndPgm) {
        // A lone s_endpgm still closes a (possibly empty-body) program;
        // the constant-block form `s_endpgm | N | N words | s_endpgm` is
        // kept as its own program here and classified by the caller.
        programs.push_back(cur);
      }
      cur.clear();
    }
    if (programs.size() > 65536) {
      return ValueOr<std::vector<std::vector<std::uint32_t>>>::Err("too many programs");
    }
  }
  if (!cur.empty()) {
    return ValueOr<std::vector<std::vector<std::uint32_t>>>::Err("missing s_endpgm terminator");
  }
  if (programs.empty()) {
    return ValueOr<std::vector<std::vector<std::uint32_t>>>::Err("no programs found");
  }
  return ValueOr<std::vector<std::vector<std::uint32_t>>>::Of(std::move(programs));
}

}  // namespace sb::rdna
