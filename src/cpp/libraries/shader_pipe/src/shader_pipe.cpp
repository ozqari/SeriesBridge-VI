// Synthetic shader pipeline: strict validation, explicit IR, HLSL text
// emission, deterministic demo cache key.

#include "sb/shader_pipe.h"

#include <string_view>

#include "sb/span_reader.h"

namespace sb::shader {

namespace {
constexpr std::size_t kMaxRecords = 4096;
constexpr std::size_t kMaxProgram = 1u << 20;  // 1 MiB per program

std::uint64_t fnv1a64(std::string_view text) {
  std::uint64_t hash = 14695981039346656037ull;
  for (unsigned char c : text) {
    hash ^= c;
    hash *= 1099511628211ull;
  }
  return hash;
}

std::string to_hex16(std::uint64_t v) {
  static constexpr char kDigits[] = "0123456789abcdef";
  std::string out(16, '0');
  for (int i = 15; i >= 0; --i) {
    out[i] = kDigits[v & 0xF];
    v >>= 4;
  }
  return out;
}
}  // namespace

const char* to_string(Stage stage) {
  switch (stage) {
    case Stage::Vertex:
      return "vs";
    case Stage::Pixel:
      return "ps";
    case Stage::Compute:
      return "cs";
  }
  return "unknown";
}

ValueOr<std::vector<Program>> decode_container(std::span<const std::uint8_t> bytes) {
  SpanReader r(bytes);
  if (bytes.size() < 12) {
    return ValueOr<std::vector<Program>>::Err("container too small for header");
  }
  std::span<const std::uint8_t> magic;
  std::uint16_t version = 0;
  std::uint32_t count = 0;
  if (!r.read_bytes(0, 4, magic) || magic[0] != 'S' || magic[1] != 'B' || magic[2] != 'S' ||
      magic[3] != 'C') {
    return ValueOr<std::vector<Program>>::Err("bad container magic (want SBSC)");
  }
  if (!r.read_le<std::uint16_t>(4, version) || version != 1) {
    return ValueOr<std::vector<Program>>::Err("unsupported container version (want 1)");
  }
  if (!r.read_le<std::uint32_t>(8, count) || count > kMaxRecords) {
    return ValueOr<std::vector<Program>>::Err("bad record count");
  }
  std::vector<Program> out;
  out.reserve(count);
  std::size_t off = 12;
  for (std::uint32_t i = 0; i < count; ++i) {
    std::uint8_t stage_raw = 0, flags = 0;
    std::uint16_t reserved = 0;
    std::uint32_t len = 0;
    std::span<const std::uint8_t> hdr;
    if (!r.read_bytes(off, 8, hdr)) {
      return ValueOr<std::vector<Program>>::Err("truncated record header");
    }
    stage_raw = hdr[0];
    flags = hdr[1];
    (void)flags;
    reserved = static_cast<std::uint16_t>(hdr[2] | (hdr[3] << 8));
    (void)reserved;
    len = static_cast<std::uint32_t>(hdr[4] | (hdr[5] << 8) | (hdr[6] << 16) | (hdr[7] << 24));
    if (stage_raw > 2) {
      return ValueOr<std::vector<Program>>::Err("unknown shader stage");
    }
    if (len > kMaxProgram) {
      return ValueOr<std::vector<Program>>::Err("program exceeds 1 MiB cap");
    }
    std::size_t body = 0, next = 0;
    if (!checked_add(off, 8, body) || !checked_add(body, len, next) || next > bytes.size()) {
      return ValueOr<std::vector<Program>>::Err("program bytes out of bounds");
    }
    Program p;
    p.stage = static_cast<Stage>(stage_raw);
    p.bytes.assign(bytes.begin() + static_cast<std::ptrdiff_t>(body),
                   bytes.begin() + static_cast<std::ptrdiff_t>(next));
    out.push_back(std::move(p));
    off = next;
  }
  return ValueOr<std::vector<Program>>::Of(std::move(out));
}

ValueOr<Translated> translate(const Program& program) {
  if (program.bytes.size() % 3 != 0) {
    return ValueOr<Translated>::Err("program length is not a multiple of 3");
  }
  Translated t;
  t.ir.stage = program.stage;
  for (std::size_t i = 0; i < program.bytes.size(); i += 3) {
    const std::uint8_t op = program.bytes[i];
    IrInstr in;
    in.dst = program.bytes[i + 1];
    in.src = program.bytes[i + 2];
    switch (op) {
      case 0x01:
        in.op = "mov";
        break;
      case 0x02:
        in.op = "add";
        break;
      case 0x03:
        in.op = "mul";
        break;
      case 0x04:
        in.op = "tex";
        break;
      default:
        ++t.ir.unsupported;
        continue;
    }
    t.ir.instrs.push_back(in);
  }
  std::string hlsl = "float4 main_" + std::string(to_string(program.stage)) +
                      "(float4 uv : TEXCOORD0) : SV_Target {\n"
                      "  float4 r = uv;\n";
  for (const auto& in : t.ir.instrs) {
    hlsl += "  r[" + std::to_string(in.dst % 4) + "] ";
    if (in.op == "mov") {
      hlsl += "= r[" + std::to_string(in.src % 4) + "];\n";
    } else if (in.op == "add") {
      hlsl += "+= " + std::to_string(in.src) + ".0/255.0;\n";
    } else if (in.op == "mul") {
      hlsl += "*= " + std::to_string(in.src) + ".0/255.0;\n";
    } else {
      hlsl += "= frac(r[" + std::to_string(in.src % 4) + "] * 1.7);\n";
    }
  }
  hlsl += "  return r;\n}\n";
  t.hlsl = hlsl;
  t.key = to_hex16(fnv1a64(hlsl + "|sbpipe=0.1|dxc=none|model=cs_6_0"));
  return ValueOr<Translated>::Of(std::move(t));
}

}  // namespace sb::shader
