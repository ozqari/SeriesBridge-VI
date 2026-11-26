#pragma once
// report.json aggregation rules shared with XCL (portable, additive).
//
// Aggregation facts from the fetched XCL code
// (scratch/code/xcl/crates/xcl/src/report.rs, GPL-2.0-only —
// independent implementation of the observed rules, no code copied):
//   source_label: Hle(m) -> "hle:<m>"; HleOther(m) -> "hle-cross:<m>";
//     System(d) -> "system:<d>"; GameDll(d) -> "game-dll:<d>";
//     Stub -> "stub".
//   build() collapses System(*) to plain "system" for imports_by_source;
//   stubbed_imports = records whose source is Stub; called_stubs sorted by
//   calls descending; ModuleInfo base/size rendered "{:#x}" (lowercase hex
//   with 0x); VfsInfo holds unmapped_paths / redirected_writes / whiteouts.
//   Fixed notes (3): D3D12.X missing-on-PC methods in called_stubs;
//     console-format shaders need fallback_pipelines until the recompiler
//     is done; direct Nt* file calls bypass the VFS.

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace sb::reportx {

[[nodiscard]] std::string source_label_hle(const std::string& module);
[[nodiscard]] std::string source_label_hle_cross(const std::string& module);
[[nodiscard]] std::string source_label_system(const std::string& module);
[[nodiscard]] std::string source_label_game_dll(const std::string& module);
[[nodiscard]] std::string source_label_stub();
// The build() collapse: every "system:*" label becomes plain "system".
[[nodiscard]] std::string build_label(const std::string& source_label);

struct ImportRecord {
  std::string importer;
  std::string dll;
  std::string function;
  std::string source_label;  // one of the source_label_*() values
};

struct MissingImport {
  std::string importer;
  std::string dll;
  std::string function;
};

[[nodiscard]] std::map<std::string, std::size_t> imports_by_source(
    const std::vector<ImportRecord>& records);
[[nodiscard]] std::vector<MissingImport> stubbed_imports(
    const std::vector<ImportRecord>& records);

struct StubCall {
  std::string dll;
  std::string function;
  std::uint64_t calls = 0;
  std::string first_caller;
};

void sort_called_stubs(std::vector<StubCall>& calls);

// Rust "{:#x}" rendering: lowercase hex with 0x prefix.
[[nodiscard]] std::string format_hex(std::uint64_t value);

[[nodiscard]] std::array<std::string, 3> fixed_notes();

struct ModuleInfo {
  std::string name;
  std::string base;  // "{:#x}" rendering of the load address
  std::string size;  // "{:#x}" rendering of the image size
};

[[nodiscard]] ModuleInfo make_module(const std::string& name,
                                     std::uint64_t base_addr,
                                     std::uint64_t size_bytes);

struct VfsInfo {
  std::vector<std::string> unmapped_paths;
  std::vector<std::string> redirected_writes;
  std::vector<std::string> whiteouts;
};

// The DXC that compiled the session's shaders: folder + versions of
// dxcompiler.dll and dxil.dll (empty when none was loaded).
struct DxcToolchain {
  std::string folder;
  std::string dxcompiler_version;
  std::string dxil_version;
};

[[nodiscard]] bool dxc_toolchain_empty(const DxcToolchain& t);

}  // namespace sb::reportx
