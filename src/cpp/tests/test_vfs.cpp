// Unit tests: VFS overlay — containment, copy-up, whiteouts, S:/T:.
// Builds a synthetic title tree + data dir under the temp directory.

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "sb/vfs.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

namespace {

namespace fs = std::filesystem;

void write_file(const fs::path& p, const std::string& content) {
  fs::create_directories(p.parent_path());
  std::ofstream f(p, std::ios::binary | std::ios::trunc);
  f << content;
}

std::string read_all(const fs::path& p) {
  std::ifstream f(p, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

}  // namespace

int main() {
  const fs::path base = fs::temp_directory_path() / "sb_test_vfs";
  std::error_code ec;
  fs::remove_all(base, ec);
  const fs::path title = base / "title";
  write_file(title / "game.exe", "MZ-fake");
  write_file(title / "data" / "pack.bin", "0123456789");
  auto fs = sb::vfs::OverlayFS::open(title.string(), (base / "data_root").string());
  CHECK(fs.ok());

  // Title files are visible read-only; paths normalize.
  {
    auto r = fs.value().resolve_read("GAME:data/pack.bin");
    CHECK(r.ok() && read_all(r.value()) == "0123456789");
    auto r2 = fs.value().resolve_read("G:\\data\\.\\pack.bin");
    CHECK(r2.ok() && r2.value() == r.value());
  }
  // Missing file.
  CHECK(!fs.value().resolve_read("GAME:nope.bin").ok());
  // Attacks rejected.
  CHECK(!fs.value().resolve_read("GAME:..\\..\\evil").ok());
  CHECK(!fs.value().resolve_read("GAME:/abs/path").ok());  // not found, never escapes
  CHECK(!fs.value().resolve_read("C:\\windows").ok());              // unknown drive
  CHECK(!fs.value().resolve_read("GAME:CON.txt").ok());             // reserved name
  CHECK(!fs.value().resolve_read("GAME:a*b").ok());                 // wildcard
  // S: round-trip; title untouched.
  {
    auto w = fs.value().resolve_write("S:saves\\slot1.dat");
    CHECK(w.ok());
    write_file(w.value(), "save1");
    auto r2 = fs.value().resolve_read("S:saves/slot1.dat");
    CHECK(r2.ok() && read_all(r2.value()) == "save1");
    CHECK(!fs::exists(title / "saves" / "slot1.dat"));
  }
  // Copy-up: title file mirrored on first overlay write, title intact.
  {
    auto w = fs.value().resolve_write("GAME:data/pack.bin");
    CHECK(w.ok());
    CHECK(w.value().string().find(title.string()) == std::string::npos);
    CHECK(read_all(w.value()) == "0123456789");
    write_file(w.value(), "MODIFIED!!");
    auto r = fs.value().resolve_read("GAME:data/pack.bin");
    CHECK(r.ok() && read_all(r.value()) == "MODIFIED!!");
    CHECK(read_all(title / "data" / "pack.bin") == "0123456789");
  }
  // Whiteout hides without touching the title; remove of missing fails.
  {
    CHECK(fs.value().remove("GAME:data/pack.bin").ok());
    CHECK(!fs.value().resolve_read("GAME:data/pack.bin").ok());
    CHECK(read_all(title / "data" / "pack.bin") == "0123456789");
    CHECK(!fs.value().remove("GAME:data/pack.bin").ok());
  }
  // Shared smoke passes on a fresh overlay.
  {
    const fs::path base2 = base / "smoke";
    write_file(base2 / "title" / "t.txt", "x");
    auto fs2 = sb::vfs::OverlayFS::open((base2 / "title").string(), (base2 / "d").string());
    CHECK(fs2.ok());
    std::vector<std::string> log;
    CHECK(sb::vfs::vfs_smoke(fs2.value(), log).ok());
    for (const auto& line : log) {
      CHECK(line.rfind("ok ", 0) == 0);
    }
  }

  fs::remove_all(base, ec);
  std::printf("test_vfs: PASS\n");
  return 0;
}
