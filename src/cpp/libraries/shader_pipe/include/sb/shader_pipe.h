#pragma once
// Staged synthetic shader pipeline proving the architecture, not the product:
//   validate container -> decode -> IR -> HLSL text -> cache key
//
// Container `SBSC` (SeriesBridge Synthetic Container, version 1):
//   magic "SBSC" | u16 version | u16 flags | u32 record_count |
//   per record: u8 stage (0=vs,1=ps,2=cs) | u8 flags | u16 reserved |
//               u32 byte_len | program bytes
// A program is fixed 3-byte instructions: u8 opcode, u8 dst, u8 src.
// Opcodes: 0x01 mov, 0x02 add, 0x03 mul, 0x04 tex. Anything else counts as
// unsupported (reported, never silently replaced).
//
// This is a stand-in for the RDNA2 -> IR -> HLSL -> DXC chain (M4). The key
// uses FNV-1a64 and is a demo identifier; production cache keys must use a
// cryptographic hash over (source bytes, translator, DXC version, profile).

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "sb/result.h"

namespace sb::shader {

enum class Stage : std::uint8_t { Vertex = 0, Pixel = 1, Compute = 2 };

[[nodiscard]] const char* to_string(Stage stage);

struct Program {
  Stage stage = Stage::Compute;
  std::vector<std::uint8_t> bytes;
};

struct IrInstr {
  std::string op;  // "mov" | "add" | "mul" | "tex"
  std::uint8_t dst = 0;
  std::uint8_t src = 0;
};

struct IrModule {
  Stage stage = Stage::Compute;
  std::vector<IrInstr> instrs;
  std::uint64_t unsupported = 0;
};

struct Translated {
  IrModule ir;
  std::string hlsl;
  std::string key;  // 16 lowercase hex chars
};

ValueOr<std::vector<Program>> decode_container(std::span<const std::uint8_t> bytes);
ValueOr<Translated> translate(const Program& program);

}  // namespace sb::shader
