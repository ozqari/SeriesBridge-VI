// DXBC parsing + classification. Bounds-checked; no execution.

#include "sb/dxbc.h"

#include <cstring>

namespace sb::dxbc {

namespace {
const char* kKnown[] = {"DXIL", "SHEX", "SHDR", "ISGN", "OSGN", "ISG1", "OSG1", "PSG1",
                         "PCSG", "PSV0", "RTS0", "STAT", "ILDB", "ILDN", "HASH", "SFI0",
                         "RDEF", "SPDB", "PRIV", "VERS", "SRCI", "PDBI", "OSG5", "IFCE",
                         "RDAT", "MESH"};
constexpr std::uint32_t kEndPgm = 0xBF810000u;

std::uint32_t rd32(const std::uint8_t* p) {
  return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8u) |
         (static_cast<std::uint32_t>(p[2]) << 16u) | (static_cast<std::uint32_t>(p[3]) << 24u);
}

bool contains(const std::uint8_t* bytes, std::size_t n, const char* magic, std::size_t m) {
  if (m == 0 || n < m) {
    return false;
  }
  for (std::size_t i = 0; i + m <= n; ++i) {
    if (std::memcmp(bytes + i, magic, m) == 0) {
      return true;
    }
  }
  return false;
}
}  // namespace

bool is_known_part(const std::string& fourcc) {
  for (const char* k : kKnown) {
    if (fourcc == k) {
      return true;
    }
  }
  return false;
}

ValueOr<std::vector<Part>> parse_container(const std::uint8_t* bytes, std::size_t count) {
  if (bytes == nullptr && count != 0) {
    return ValueOr<std::vector<Part>>::Err("null blob");
  }
  if (count < 32 || !(count >= 4 && bytes[0] == 'D' && bytes[1] == 'X' && bytes[2] == 'B' &&
                      bytes[3] == 'C')) {
    return ValueOr<std::vector<Part>>::Err("not a DXBC container");
  }
  const std::size_t nparts = rd32(bytes + 28);
  if (nparts == 0 || nparts > 64) {
    return ValueOr<std::vector<Part>>::Err("bad part count");
  }
  if (32 + nparts * 4 > count) {
    return ValueOr<std::vector<Part>>::Err("part table overruns blob");
  }
  std::vector<Part> parts;
  parts.reserve(nparts);
  for (std::size_t i = 0; i < nparts; ++i) {
    const std::size_t off = rd32(bytes + 32 + i * 4);
    if (off + 8 > count) {
      return ValueOr<std::vector<Part>>::Err("part header overruns blob");
    }
    const std::size_t size = rd32(bytes + off + 4);
    if (off + 8 + size > count) {
      return ValueOr<std::vector<Part>>::Err("part overruns blob");
    }
    std::string cc;
    for (int k = 0; k < 4; ++k) {
      const unsigned char c = bytes[off + static_cast<std::size_t>(k)];
      cc.push_back((c >= 0x21 && c <= 0x7E) ? static_cast<char>(c) : '?');
    }
    parts.push_back(Part{cc, off + 8, size});
  }
  return ValueOr<std::vector<Part>>::Of(std::move(parts));
}

const char* to_string(Kind kind) {
  switch (kind) {
    case Kind::Dxil:
      return "dxil";
    case Kind::Dxbc:
      return "dxbc";
    case Kind::XboxNative:
      return "xbox-native";
    case Kind::ContainerUnknown:
      return "container-unknown";
    case Kind::Elf:
      return "elf";
    case Kind::Rdna2Raw:
      return "rdna2-raw";
    case Kind::Unknown:
      return "unknown";
  }
  return "unknown";
}

Kind classify(const std::uint8_t* bytes, std::size_t count) {
  if (bytes != nullptr || count == 0) {
    auto c = parse_container(bytes, count);
    if (c.ok()) {
      const auto& parts = c.value();
      bool has_dxil = false, has_shex = false, has_shdr = false, has_rts0 = false;
      bool all_known = true;
      const Part* dxil_part = nullptr;
      for (const auto& p : parts) {
        has_dxil |= (p.fourcc == "DXIL");
        has_shex |= (p.fourcc == "SHEX");
        has_shdr |= (p.fourcc == "SHDR");
        has_rts0 |= (p.fourcc == "RTS0");
        all_known &= is_known_part(p.fourcc);
        if (p.fourcc == "DXIL") {
          dxil_part = &p;
        }
      }
      if (has_dxil && dxil_part != nullptr) {
        const std::uint8_t* d = bytes + dxil_part->offset;
        const std::size_t n = dxil_part->size;
        if (contains(d, n, "XDAT", 4) && contains(d, n, "NOBC", 4)) {
          return Kind::XboxNative;
        }
        return Kind::Dxil;
      }
      if (has_shex || has_shdr) {
        return Kind::Dxbc;
      }
      if (has_rts0 && all_known) {
        return Kind::Dxbc;
      }
      return Kind::ContainerUnknown;
    }
  }
  if (bytes != nullptr && count >= 4 && bytes[0] == 0x7Fu && bytes[1] == 'E' &&
      bytes[2] == 'L' && bytes[3] == 'F') {
    return Kind::Elf;
  }
  if (bytes != nullptr && count >= 4) {
    for (std::size_t i = 0; i + 4 <= count; ++i) {
      if (rd32(bytes + i) == kEndPgm) {
        return Kind::Rdna2Raw;
      }
    }
  }
  return Kind::Unknown;
}

}  // namespace sb::dxbc
