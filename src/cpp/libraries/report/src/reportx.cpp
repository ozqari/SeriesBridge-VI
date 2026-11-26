// report.json aggregation rules shared with XCL.

#include "sb/reportx.h"

#include <algorithm>
#include <sstream>

namespace sb::reportx {

std::string source_label_hle(const std::string& module) {
  return "hle:" + module;
}

std::string source_label_hle_cross(const std::string& module) {
  return "hle-cross:" + module;
}

std::string source_label_system(const std::string& module) {
  return "system:" + module;
}

std::string source_label_game_dll(const std::string& module) {
  return "game-dll:" + module;
}

std::string source_label_stub() { return "stub"; }

std::string build_label(const std::string& source_label) {
  if (source_label.rfind("system:", 0) == 0) return "system";
  return source_label;
}

std::map<std::string, std::size_t> imports_by_source(
    const std::vector<ImportRecord>& records) {
  std::map<std::string, std::size_t> by_source;
  for (const auto& r : records) {
    by_source[build_label(r.source_label)] += 1;
  }
  return by_source;
}

std::vector<MissingImport> stubbed_imports(
    const std::vector<ImportRecord>& records) {
  std::vector<MissingImport> out;
  for (const auto& r : records) {
    if (r.source_label == "stub") {
      out.push_back(MissingImport{r.importer, r.dll, r.function});
    }
  }
  return out;
}

void sort_called_stubs(std::vector<StubCall>& calls) {
  std::sort(calls.begin(), calls.end(), [](const StubCall& a, const StubCall& b) {
    return a.calls > b.calls;
  });
}

std::string format_hex(std::uint64_t value) {
  if (value == 0) return "0x0";
  std::string digits;
  while (value > 0) {
    const unsigned d = static_cast<unsigned>(value & 0xFu);
    digits.push_back(static_cast<char>(d < 10 ? '0' + d : 'a' + d - 10));
    value >>= 4;
  }
  std::reverse(digits.begin(), digits.end());
  return "0x" + digits;
}

std::array<std::string, 3> fixed_notes() {
  return {
      "D3D12.X methods missing on PC show up in called_stubs as "
      "'<Interface>::#slot (not on PC)'.",
      "Console-format shaders are replaced (fallback_pipelines) until the "
      "RDNA2 recompiler is finished.",
      "Direct Nt* calls on files do not go through the VFS.",
  };
}

ModuleInfo make_module(const std::string& name, std::uint64_t base_addr,
                       std::uint64_t size_bytes) {
  return ModuleInfo{name, format_hex(base_addr), format_hex(size_bytes)};
}

bool dxc_toolchain_empty(const DxcToolchain& t) {
  return t.folder.empty() && t.dxcompiler_version.empty() &&
         t.dxil_version.empty();
}

}  // namespace sb::reportx
