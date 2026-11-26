// Batch synthetic-shader preparation: decode every .sbsc container in a
// directory, run the translate pipeline, and store the HLSL text in a
// content-addressed cache. Reports per-stage counts. (Production would feed
// DXC here; this tool proves scan -> decode -> IR -> HLSL -> cache key.)

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "sb/shader_cache.h"
#include "sb/shader_pipe.h"

namespace fs = std::filesystem;

int main(int argc, char** argv) {
  if (argc < 2 || argc > 3) {
    std::cout << "usage: shader_scan <dir> [cache_dir]\n";
    return 2;
  }
  const fs::path dir = argv[1];
  std::error_code ec;
  if (!fs::is_directory(dir, ec) || ec) {
    std::cout << "not a directory: " << dir.string() << "\n";
    return 2;
  }
  sb::cache::ShaderCache cache = sb::cache::ShaderCache::open(
                                     argc == 3 ? fs::path(argv[2]) : fs::path("shader_cache"))
                                     .value();
  int files = 0, ok = 0, bad = 0, stored = 0;
  std::uint64_t unsupported = 0;
  for (auto it = fs::directory_iterator(dir, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
    if (ec || !it->is_regular_file(ec) || ec) {
      continue;
    }
    if (it->path().extension() != ".sbsc") {
      continue;
    }
    ++files;
    const auto size = fs::file_size(it->path(), ec);
    if (ec || size == 0 || size > 64u * 1024u * 1024u) {
      ++bad;
      continue;
    }
    std::ifstream f(it->path(), std::ios::binary);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    if (!f || !f.read(reinterpret_cast<char*>(bytes.data()),
                      static_cast<std::streamsize>(bytes.size()))) {
      ++bad;
      continue;
    }
    auto progs = sb::shader::decode_container(bytes);
    if (!progs.ok()) {
      ++bad;
      std::cout << "REJECTED " << it->path().filename().string() << ": "
                << progs.status().message() << "\n";
      continue;
    }
    for (const auto& p : progs.value()) {
      auto t = sb::shader::translate(p);
      if (!t.ok()) {
        ++bad;
        continue;
      }
      ++ok;
      unsupported += t.value().ir.unsupported;
      const std::string blob = t.value().hlsl;
      if (cache
              .store(t.value().key,
                     std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(blob.data()),
                                                  blob.size()))
              .ok()) {
        ++stored;
      }
    }
  }
  std::cout << "scan: files=" << files << " translated=" << ok << " failed=" << bad
            << " stored=" << stored << " unsupported_instrs=" << unsupported
            << " cache=" << cache.root().string() << "\n";
  return bad == 0 ? 0 : 1;
}
