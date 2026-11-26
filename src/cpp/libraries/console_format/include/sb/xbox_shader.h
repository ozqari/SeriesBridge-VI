#pragma once
// Structural walk of the Xbox shader container chain documented in the
// public XCL handoff (session 4/5, "Console shader format"):
//   DXIL bitcode ("NOBC") -> XDAT (+0x18; offsets from the program header)
//   -> XBCH v3 (zlib payload from +0x18) -> FSSM v0x101
//   (code u64 at +0xC0/+0xC8, offset counted from +0x10;
//    stage descriptors from +0x100 every 0x88 bytes,
//    tag 0xC00002AAHH with HH = PAL HW stage
//    2=ES 3=GS 4=VS 5=PS 6=CS 7=MS/NGG).
//
// Scope is DELIBERATELY structural: header validation, offset bounds checks,
// stage inventory, and content hashing. It does NOT inflate zlib (needs a
// pinned inflate dependency), does NOT split s_endpgm code segments, and
// does NOT decode RDNA2. Tag-mask and count-by-scan semantics below follow
// the session notes and are marked UNVERIFIED against real captures: verify
// with dumped shaders (XCL_DUMP_SHADERS-style dumps) before trusting this
// on title data. Synthetic fixtures only for now.

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "sb/result.h"

namespace sb::xbox {

struct StageDesc {
  std::uint8_t pal_stage = 0;  // 2=ES 3=GS 4=VS 5=PS 6=CS 7=MS/NGG
  std::uint64_t slot_offset = 0;
};

struct FssmInfo {
  std::uint32_t version = 0;
  std::uint64_t code_offset = 0;
  std::uint64_t code_size = 0;
  std::uint64_t data_offset = 0;  // first constant block, if located
  std::uint64_t data_size = 0;
  std::vector<StageDesc> stages;
  std::string content_key;  // 16 hex chars over structural bytes
};

struct XbchInfo {
  std::uint32_t version = 0;
  std::uint64_t payload_offset = 0;
  std::uint64_t payload_size = 0;  // bounded; NOT inflated here
};

struct XdatInfo {
  std::uint64_t program_offset = 0;
  std::uint64_t program_size = 0;
};

// All three parse read-only spans with full bounds validation.
ValueOr<XdatInfo> parse_xdat(std::span<const std::uint8_t> bytes);
ValueOr<XbchInfo> parse_xbch(std::span<const std::uint8_t> bytes);
ValueOr<FssmInfo> parse_fssm(std::span<const std::uint8_t> bytes);

}  // namespace sb::xbox
