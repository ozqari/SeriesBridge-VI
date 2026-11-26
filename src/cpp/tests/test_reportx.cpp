// Unit tests: report.json aggregation rules (labels, sorting, hex, notes).

#include <cstdio>

#include "sb/reportx.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  // source labels.
  CHECK(sb::reportx::source_label_hle("d3d12_x") == "hle:d3d12_x");
  CHECK(sb::reportx::source_label_hle_cross("m") == "hle-cross:m");
  CHECK(sb::reportx::source_label_system("d") == "system:d");
  CHECK(sb::reportx::source_label_game_dll("d") == "game-dll:d");
  CHECK(sb::reportx::source_label_stub() == "stub");
  // build() collapses System(*) to plain "system".
  CHECK(sb::reportx::build_label("system:kernel32") == "system");
  CHECK(sb::reportx::build_label("hle:d3d12_x") == "hle:d3d12_x");
  // imports_by_source counting + collapse.
  {
    using sb::reportx::ImportRecord;
    std::vector<ImportRecord> recs = {
        {"a.exe", "k", "f", "system:kernel32"},
        {"a.exe", "k", "g", "system:other"},
        {"a.exe", "d", "h", "hle:d3d12_x"},
        {"a.exe", "x", "y", "stub"},
    };
    auto by = sb::reportx::imports_by_source(recs);
    CHECK(by["system"] == 2 && by["hle:d3d12_x"] == 1 && by["stub"] == 1);
    auto stubbed = sb::reportx::stubbed_imports(recs);
    CHECK(stubbed.size() == 1 && stubbed[0].function == "y");
  }
  // called_stubs sort descending.
  {
    std::vector<sb::reportx::StubCall> calls = {
        {"a", "f1", 2, "0x1"}, {"b", "f2", 9, "0x2"}, {"c", "f3", 5, "0x3"}};
    sb::reportx::sort_called_stubs(calls);
    CHECK(calls[0].calls == 9 && calls[2].calls == 2);
  }
  // hex rendering.
  CHECK(sb::reportx::format_hex(0) == "0x0");
  CHECK(sb::reportx::format_hex(0xFF) == "0xff");
  CHECK(sb::reportx::format_hex(0x123456789ABCDEF0ull) ==
        "0x123456789abcdef0");
  // fixed notes: exactly 3, covering the three documented facts.
  {
    auto notes = sb::reportx::fixed_notes();
    CHECK(notes.size() == 3);
    CHECK(notes[0].find("not on PC") != std::string::npos);
    CHECK(notes[1].find("fallback_pipelines") != std::string::npos);
    CHECK(notes[2].find("Nt*") != std::string::npos);
  }
  // Module info: hex-rendered base/size.
  {
    auto m = sb::reportx::make_module("game.exe", 0x140000000ull, 0x1A0000);
    CHECK(m.name == "game.exe" && m.base == "0x140000000" &&
          m.size == "0x1a0000");
  }
  // VFS info: three path lists, empty by default.
  {
    sb::reportx::VfsInfo v;
    CHECK(v.unmapped_paths.empty() && v.redirected_writes.empty() &&
          v.whiteouts.empty());
    v.whiteouts.push_back("game:/stale.tmp");
    CHECK(v.whiteouts.size() == 1);
  }
  // DXC toolchain: empty when no compiler was loaded.
  {
    sb::reportx::DxcToolchain t;
    CHECK(sb::reportx::dxc_toolchain_empty(t));
    t.folder = "dxc-1.8";
    CHECK(!sb::reportx::dxc_toolchain_empty(t));
  }
  std::printf("test_reportx: PASS\n");
  return 0;
}
