// Checked PE parser implementation. Every offset/length/count is validated
// (with overflow-checked arithmetic) before any byte is read.

#include "sb/pe.h"

#include <algorithm>
#include <cstdio>

#include "sb/span_reader.h"

namespace sb::pe {

namespace {
constexpr std::uint16_t kMachineX64 = 0x8664;
constexpr std::uint16_t kMachineX86 = 0x014C;
constexpr std::uint16_t kMachineArm64 = 0xAA64;
constexpr std::size_t kMaxSections = 96;
constexpr std::size_t kMaxImports = 512;
constexpr std::size_t kMaxDllName = 256;

std::string machine_name(std::uint16_t m) {
  switch (m) {
    case kMachineX64:
      return "x64";
    case kMachineX86:
      return "x86";
    case kMachineArm64:
      return "ARM64";
    default:
      break;
  }
  char buf[32] = {};
  std::snprintf(buf, sizeof(buf), "machine=0x%04x", m);
  return std::string(buf);
}

// Convert an RVA to a file offset using the section table. Fails when no
// section covers the address (does not guess).
bool rva_to_offset(const std::vector<SectionInfo>& sections, std::uint32_t rva,
                   std::size_t file_size, std::size_t& out) {
  for (const auto& s : sections) {
    const std::uint32_t span = (std::max)(s.virtual_size, s.raw_size);
    std::size_t end = 0;
    if (!checked_add(s.virtual_address, span, end) || end <= s.virtual_address) {
      continue;
    }
    if (rva >= s.virtual_address && rva < end) {
      std::size_t off = 0;
      if (!checked_add(s.raw_ptr, rva - s.virtual_address, off) || off >= file_size) {
        return false;
      }
      out = off;
      return true;
    }
  }
  return false;
}
}  // namespace

ValueOr<PeSummary> parse(std::span<const std::uint8_t> bytes) {
  SpanReader r(bytes);
  if (bytes.size() < 64) {
    return ValueOr<PeSummary>::Err("too small for DOS header");
  }
  std::uint8_t m0 = 0, m1 = 0;
  std::span<const std::uint8_t> two;
  if (!r.read_bytes(0, 2, two)) {
    return ValueOr<PeSummary>::Err("truncated DOS magic");
  }
  m0 = two[0];
  m1 = two[1];
  if (m0 != 'M' || m1 != 'Z') {
    return ValueOr<PeSummary>::Err("missing MZ magic: not a PE file");
  }
  std::uint32_t e_lfanew = 0;
  if (!r.read_le<std::uint32_t>(0x3C, e_lfanew)) {
    return ValueOr<PeSummary>::Err("truncated e_lfanew");
  }
  std::size_t nt = 0;
  if (!checked_add(static_cast<std::size_t>(e_lfanew), 6, nt) || nt > bytes.size()) {
    return ValueOr<PeSummary>::Err("bad e_lfanew offset");
  }
  std::span<const std::uint8_t> sig;
  if (!r.read_bytes(e_lfanew, 4, sig) || sig[0] != 'P' || sig[1] != 'E' || sig[2] != 0 ||
      sig[3] != 0) {
    return ValueOr<PeSummary>::Err("missing PE\\0\\0 signature");
  }
  std::uint16_t machine = 0, num_sections = 0, opt_size = 0;
  if (!r.read_le<std::uint16_t>(e_lfanew + 4, machine) ||
      !r.read_le<std::uint16_t>(e_lfanew + 6, num_sections) ||
      !r.read_le<std::uint16_t>(e_lfanew + 20, opt_size)) {
    return ValueOr<PeSummary>::Err("truncated COFF header");
  }
  if (num_sections > kMaxSections) {
    return ValueOr<PeSummary>::Err("unreasonable section count");
  }
  std::uint16_t opt_magic = 0;
  if (!r.read_le<std::uint16_t>(e_lfanew + 24, opt_magic)) {
    return ValueOr<PeSummary>::Err("truncated optional header");
  }
  const bool is64 = (opt_magic == 0x20B);
  if (!is64 && opt_magic != 0x10B) {
    return ValueOr<PeSummary>::Err("unknown optional-header magic (not PE32/PE32+)");
  }

  PeSummary out;
  out.is_64_bit = is64;
  out.machine = machine;
  out.machine_name = machine_name(machine);
  out.num_sections = num_sections;
  if (machine != kMachineX64) {
    out.warnings.push_back("not an x64 image (" + out.machine_name + "); Series target is x64");
  }

  // Section table follows COFF header (20) + optional header.
  std::size_t table = 0, table_end = 0, sect_bytes = 0;
  if (!checked_mul(num_sections, static_cast<std::size_t>(40), sect_bytes) ||
      !checked_add(static_cast<std::size_t>(e_lfanew) + 24, opt_size, table) ||
      !checked_add(table, sect_bytes, table_end) || table_end > bytes.size()) {
    return ValueOr<PeSummary>::Err("section table out of bounds");
  }
  for (std::uint16_t i = 0; i < num_sections; ++i) {
    std::span<const std::uint8_t> row;
    if (!r.read_bytes(table + i * 40, 40, row)) {
      return ValueOr<PeSummary>::Err("truncated section entry");
    }
    SectionInfo s;
    for (int k = 0; k < 8 && row[k] != 0; ++k) {
      s.name.push_back(static_cast<char>(row[k]));
    }
    auto u32 = [&](int o) {
      return static_cast<std::uint32_t>(row[o]) | (static_cast<std::uint32_t>(row[o + 1]) << 8) |
             (static_cast<std::uint32_t>(row[o + 2]) << 16) |
             (static_cast<std::uint32_t>(row[o + 3]) << 24);
    };
    s.virtual_size = u32(8);
    s.virtual_address = u32(12);
    s.raw_size = u32(16);
    s.raw_ptr = u32(20);
    if (s.raw_size > 0) {
      std::size_t raw_end = 0;
      if (!checked_add(s.raw_ptr, s.raw_size, raw_end) || raw_end > bytes.size()) {
        return ValueOr<PeSummary>::Err("section raw data out of bounds: " + s.name);
      }
    }
    out.sections.push_back(s);
  }
  // Raw-data overlap is malformed for inspection purposes.
  for (std::size_t i = 0; i < out.sections.size(); ++i) {
    if (out.sections[i].raw_size == 0) {
      continue;
    }
    const std::size_t a0 = out.sections[i].raw_ptr;
    const std::size_t a1 = a0 + out.sections[i].raw_size;
    for (std::size_t j = i + 1; j < out.sections.size(); ++j) {
      if (out.sections[j].raw_size == 0) {
        continue;
      }
      const std::size_t b0 = out.sections[j].raw_ptr;
      const std::size_t b1 = b0 + out.sections[j].raw_size;
      if (a0 < b1 && b0 < a1) {
        return ValueOr<PeSummary>::Err("overlapping section raw data");
      }
    }
  }

  // Import directory: data directory index 1.
  const std::size_t dirs = e_lfanew + 24 + (is64 ? 112 : 96);
  const std::size_t dir1 = dirs + 8;  // second 8-byte entry
  std::uint32_t imp_rva = 0, imp_size = 0;
  std::size_t dirs_end = 0;
  if (checked_add(dirs, 16 * 8, dirs_end) && dirs_end <= bytes.size() &&
      r.read_le<std::uint32_t>(dir1, imp_rva) && r.read_le<std::uint32_t>(dir1 + 4, imp_size) &&
      imp_rva != 0 && imp_size != 0) {
    if (imp_size > 1024 * 1024) {
      return ValueOr<PeSummary>::Err("import directory unreasonably large");
    }
    std::size_t imp_off = 0;
    if (!rva_to_offset(out.sections, imp_rva, bytes.size(), imp_off)) {
      out.warnings.push_back("import directory RVA not covered by any section");
    } else {
      for (std::size_t n = 0; n < kMaxImports; ++n) {
        std::size_t d = 0;
        if (!checked_add(imp_off, n * 20, d) || !checked_add(d, 20, d) || d > bytes.size()) {
          break;
        }
        std::uint32_t name_rva = 0;
        if (!r.read_le<std::uint32_t>(imp_off + n * 20 + 12, name_rva)) {
          break;
        }
        if (name_rva == 0) {
          // All-zero entry terminates the table; verify the rest is zero.
          std::uint32_t probe = 0;
          bool all_zero = true;
          for (int k = 0; k < 20; k += 4) {
            if (!r.read_le<std::uint32_t>(imp_off + n * 20 + k, probe) || probe != 0) {
              all_zero = false;
              break;
            }
          }
          if (all_zero) {
            break;
          }
          continue;
        }
        std::size_t name_off = 0;
        if (!rva_to_offset(out.sections, name_rva, bytes.size(), name_off)) {
          out.warnings.push_back("import name RVA outside sections; stopping");
          break;
        }
        std::string dll;
        if (!r.read_cstr(name_off, kMaxDllName, dll) || dll.empty()) {
          out.warnings.push_back("unreadable import name; stopping");
          break;
        }
        out.import_dlls.push_back(dll);
      }
    }
  }
  return ValueOr<PeSummary>::Of(std::move(out));
}

}  // namespace sb::pe
