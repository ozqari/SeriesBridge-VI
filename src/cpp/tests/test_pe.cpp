// Unit tests: checked PE parser against synthetic fixtures built in-code.
// No game files, no real binaries: every byte below is constructed here.

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "sb/pe.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

namespace {

void put16(std::vector<std::uint8_t>& b, std::size_t o, std::uint16_t v) {
  b[o] = static_cast<std::uint8_t>(v & 0xFF);
  b[o + 1] = static_cast<std::uint8_t>((v >> 8) & 0xFF);
}

void put32(std::vector<std::uint8_t>& b, std::size_t o, std::uint32_t v) {
  for (int i = 0; i < 4; ++i) {
    b[o + i] = static_cast<std::uint8_t>((v >> (8 * i)) & 0xFF);
  }
}

// Minimal PE32+ with one section. with_import=true adds an import directory
// pointing at a hand-built descriptor naming KERNEL32.dll.
std::vector<std::uint8_t> build_pe(bool with_import) {
  constexpr std::size_t kHeaders = 0x80 + 4 + 20 + 240 + 40;  // dos+sig+coff+opt+1 sect
  constexpr std::uint32_t kRawPtr = 0x200;
  constexpr std::uint32_t kRawSize = 64;
  std::vector<std::uint8_t> b(kRawPtr + kRawSize, 0);
  b[0] = 'M';
  b[1] = 'Z';
  put32(b, 0x3C, 0x80);
  b[0x80] = 'P';
  b[0x81] = 'E';
  put16(b, 0x84, 0x8664);  // machine x64
  put16(b, 0x86, 1);       // one section
  put16(b, 0x94, 0xF0);    // optional header size (PE32+)
  put16(b, 0x96, 0x22);    // characteristics
  put16(b, 0x98, 0x20B);   // PE32+ magic
  // Section: name, vsize, vaddr, raw size, raw ptr.
  const std::size_t sect = 0x80 + 4 + 20 + 240;
  const char* name = with_import ? ".idata" : ".text";
  for (int i = 0; name[i]; ++i) {
    b[sect + i] = static_cast<std::uint8_t>(name[i]);
  }
  put32(b, sect + 8, 0x100);    // virtual size
  put32(b, sect + 12, 0x1000);  // virtual address
  put32(b, sect + 16, kRawSize);
  put32(b, sect + 20, kRawPtr);
  for (std::uint32_t i = 0; i < kRawSize; ++i) {
    b[kRawPtr + i] = 0xCC;
  }
  if (with_import) {
    // Import descriptor at raw+0: Name RVA = section base + 40.
    put32(b, kRawPtr + 12, 0x1000 + 40);
    const char* dll = "KERNEL32.dll";
    for (int i = 0; dll[i]; ++i) {
      b[kRawPtr + 40 + i] = static_cast<std::uint8_t>(dll[i]);
    }
    // Data directory 1 (import): dirs start at opt+112 for PE32+.
    put32(b, 0x98 + 112 + 8, 0x1000);
    put32(b, 0x98 + 112 + 12, 40);
  }
  (void)kHeaders;
  return b;
}

std::span<const std::uint8_t> span_of(const std::vector<std::uint8_t>& v) {
  return std::span<const std::uint8_t>(v.data(), v.size());
}

}  // namespace

int main() {
  // Valid PE32+, no imports.
  {
    auto b = build_pe(false);
    auto res = sb::pe::parse(span_of(b));
    CHECK(res.ok());
    CHECK(res.value().is_64_bit);
    CHECK(res.value().machine == 0x8664);
    CHECK(res.value().num_sections == 1);
    CHECK(res.value().import_dlls.empty());
    CHECK(res.value().sections[0].name == ".text");
  }
  // Valid PE32+ with one import.
  {
    auto b = build_pe(true);
    auto res = sb::pe::parse(span_of(b));
    CHECK(res.ok());
    CHECK(res.value().import_dlls.size() == 1);
    CHECK(res.value().import_dlls[0] == "KERNEL32.dll");
  }
  // Missing MZ.
  {
    auto b = build_pe(false);
    b[0] = 'X';
    CHECK(!sb::pe::parse(span_of(b)).ok());
  }
  // Truncated file.
  {
    auto b = build_pe(false);
    b.resize(10);
    CHECK(!sb::pe::parse(span_of(b)).ok());
  }
  // Wild e_lfanew.
  {
    auto b = build_pe(false);
    b[0x3C] = 0xFF;
    b[0x3D] = 0xFF;
    b[0x3E] = 0xFF;
    b[0x3F] = 0x7F;
    CHECK(!sb::pe::parse(span_of(b)).ok());
  }
  // Absurd section count.
  {
    auto b = build_pe(false);
    b[0x86] = 200;
    CHECK(!sb::pe::parse(span_of(b)).ok());
  }
  // Overlapping raw data.
  {
    auto b = build_pe(false);
    // Duplicate the single section entry into a fake second one is complex;
    // instead corrupt raw_ptr so the section runs past EOF.
    const std::size_t sect = 0x80 + 4 + 20 + 240;
    b[sect + 20] = 0xFF;
    b[sect + 21] = 0xFF;
    b[sect + 22] = 0xFF;
    b[sect + 23] = 0xFF;
    CHECK(!sb::pe::parse(span_of(b)).ok());
  }
  // Zero sections: headers parse, nothing else to check.
  {
    auto b = build_pe(false);
    b[0x86] = 0;
    b[0x87] = 0;
    auto res = sb::pe::parse(span_of(b));
    CHECK(res.ok());
    CHECK(res.value().sections.empty());
  }
  std::printf("test_pe: PASS\n");
  return 0;
}
