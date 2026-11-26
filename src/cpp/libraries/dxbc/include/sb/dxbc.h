#pragma once
// DXBC-style container parsing + shader-blob classification (portable).
//
// Logic facts from the fetched XCL code (scratch/code/xcl/...):
//   gpu/shader.rs  container_parts(): "DXBC" magic, len >= 32, count = u32@28,
//                    count <= 64, per-part offset = u32@(32+i*4), fourcc @ off,
//                    size @ off+4, bounds off+8+size <= len; non-graphic bytes
//                    in the FourCC become '?'.
//                  KNOWN_PARTS (well understood on PC): DXIL SHEX SHDR ISGN
//                    OSGN ISG1 OSG1 PSG1 PCSG PSV0 RTS0 STAT ILDB ILDN HASH
//                    SFI0 RDEF SPDB PRIV VERS SRCI PDBI OSG5 IFCE RDAT MESH.
//                  classify(): DXIL + is_xbox -> XboxNative; DXIL -> Dxil;
//                    SHEX/SHDR -> Dxbc; RTS0 with all parts known -> Dxbc
//                    (root signature); else ContainerUnknown; ELF magic
//                    "\x7fELF" -> Elf; rdna2::find_programs non-empty ->
//                    Rdna2Raw else Unknown.
//   gpu/xbox.rs    is_xbox() = XDAT table present; DXIL bitcode placeholder
//                    is the 4-byte "NOBC" marker (no LLVM bitcode).
//
// Portable heuristics here: XboxNative = DXIL part whose bytes contain both
// "XDAT" and "NOBC" (full XDAT-table validation lives in sb_console);
// Rdna2Raw = any 0xBF810000 (S_ENDPGM) dword (sb_rdna splits programs).

#include <cstdint>
#include <string>
#include <vector>

#include "sb/result.h"

namespace sb::dxbc {

struct Part {
  std::string fourcc;  // 4 chars, non-graphic shown as '?'
  std::size_t offset = 0;  // payload offset (past the 8-byte part header)
  std::size_t size = 0;
};

[[nodiscard]] ValueOr<std::vector<Part>> parse_container(const std::uint8_t* bytes,
                                                         std::size_t count);
[[nodiscard]] bool is_known_part(const std::string& fourcc);

enum class Kind {
  Dxil,
  Dxbc,
  XboxNative,
  ContainerUnknown,
  Elf,
  Rdna2Raw,
  Unknown,
};

[[nodiscard]] const char* to_string(Kind kind);
[[nodiscard]] Kind classify(const std::uint8_t* bytes, std::size_t count);

}  // namespace sb::dxbc
