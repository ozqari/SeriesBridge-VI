// Read-only PE inspection: `pe_inspect <file>` prints machine, section
// table, and imported DLL names. Malformed input is rejected with a reason.

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "sb/pe.h"

namespace fs = std::filesystem;

int main(int argc, char** argv) {
  if (argc != 2) {
    std::cout << "usage: pe_inspect <file>\n";
    return 2;
  }
  std::error_code ec;
  const auto size = fs::file_size(argv[1], ec);
  if (ec || size == 0 || size > 512u * 1024u * 1024u) {
    std::cout << "REJECTED: cannot stat file or size out of range\n";
    return 1;
  }
  std::ifstream f(argv[1], std::ios::binary);
  if (!f) {
    std::cout << "REJECTED: cannot open file\n";
    return 1;
  }
  std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
  if (!f.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) {
    std::cout << "REJECTED: short read\n";
    return 1;
  }
  auto summary = sb::pe::parse(bytes);
  if (!summary.ok()) {
    std::cout << "REJECTED: " << summary.status().message() << "\n";
    return 1;
  }
  const auto& s = summary.value();
  std::cout << "format: " << (s.is_64_bit ? "PE32+" : "PE32") << " machine: " << s.machine_name
            << " sections: " << s.num_sections << "\n";
  for (const auto& sec : s.sections) {
    std::cout << "  [" << sec.name << "] vaddr=0x" << std::hex << sec.virtual_address << " vsize=0x"
              << sec.virtual_size << " raw=0x" << sec.raw_size << "@0x" << sec.raw_ptr << std::dec
              << "\n";
  }
  std::cout << "imports (" << s.import_dlls.size() << "):\n";
  for (const auto& d : s.import_dlls) {
    std::cout << "  " << d << "\n";
  }
  for (const auto& w : s.warnings) {
    std::cout << "warning: " << w << "\n";
  }
  return 0;
}
