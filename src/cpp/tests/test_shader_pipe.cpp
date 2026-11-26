// Unit tests: synthetic shader pipeline + content-addressed cache.
// Both use in-code fixtures; no real shaders anywhere.

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "sb/shader_cache.h"
#include "sb/shader_pipe.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

namespace {

namespace fs = std::filesystem;

void push32(std::vector<std::uint8_t>& b, std::uint32_t v) {
  for (int i = 0; i < 4; ++i) {
    b.push_back(static_cast<std::uint8_t>((v >> (8 * i)) & 0xFF));
  }
}

// One compute program: mov r0,r1 | add r2,r3 | unknown(0xFF) | tex r1,r0.
std::vector<std::uint8_t> build_container() {
  std::vector<std::uint8_t> b = {'S', 'B', 'S', 'C'};
  b.push_back(1);
  b.push_back(0);  // version u16 LE
  b.push_back(0);
  b.push_back(0);  // flags u16
  push32(b, 1);    // one record
  b.push_back(2);  // stage = compute
  b.push_back(0);  // flags
  b.push_back(0);
  b.push_back(0);          // reserved
  push32(b, 12);           // 4 instructions x 3 bytes
  const std::uint8_t prog[] = {0x01, 0, 1, 0x02, 2, 3, 0xFF, 0, 0, 0x04, 1, 0};
  b.insert(b.end(), prog, prog + sizeof(prog));
  return b;
}

std::span<const std::uint8_t> span_of(const std::vector<std::uint8_t>& v) {
  return std::span<const std::uint8_t>(v.data(), v.size());
}

}  // namespace

int main() {
  // Decode + translate happy path.
  auto bytes = build_container();
  auto progs = sb::shader::decode_container(span_of(bytes));
  CHECK(progs.ok());
  CHECK(progs.value().size() == 1);
  CHECK(progs.value()[0].stage == sb::shader::Stage::Compute);
  auto t = sb::shader::translate(progs.value()[0]);
  CHECK(t.ok());
  CHECK(t.value().ir.instrs.size() == 3);
  CHECK(t.value().ir.unsupported == 1);
  CHECK(t.value().hlsl.find("main_cs") != std::string::npos);
  CHECK(t.value().key.size() == 16);
  // Deterministic key.
  auto t2 = sb::shader::translate(progs.value()[0]);
  CHECK(t2.ok() && t2.value().key == t.value().key);

  // Rejections.
  {
    auto bad = bytes;
    bad[0] = 'X';
    CHECK(!sb::shader::decode_container(span_of(bad)).ok());
  }
  {
    auto bad = bytes;
    bad[4] = 2;  // version
    CHECK(!sb::shader::decode_container(span_of(bad)).ok());
  }
  {
    auto bad = bytes;
    bad.resize(10);
    CHECK(!sb::shader::decode_container(span_of(bad)).ok());
  }
  {
    auto bad = bytes;
    bad[12 + 0] = 9;  // unknown stage
    CHECK(!sb::shader::decode_container(span_of(bad)).ok());
  }
  {
    sb::shader::Program p{sb::shader::Stage::Pixel, {0x01, 0x02}};  // not multiple of 3
    CHECK(!sb::shader::translate(p).ok());
  }

  // Cache: round-trip, miss, invalid key, corrupt entry discarded.
  const fs::path root = fs::temp_directory_path() / "sb_test_cache";
  std::error_code ec;
  fs::remove_all(root, ec);
  auto cache = sb::cache::ShaderCache::open(root);
  CHECK(cache.ok());
  const std::string key = t.value().key;
  const std::string blob = t.value().hlsl;
  CHECK(cache.value().store(key, std::span<const std::uint8_t>(
                                      reinterpret_cast<const std::uint8_t*>(blob.data()),
                                      blob.size()))
            .ok());
  auto hit = cache.value().load(key);
  CHECK(hit.ok());
  CHECK(hit.value() == std::vector<std::uint8_t>(blob.begin(), blob.end()));
  CHECK(!cache.value().load("0000000000000000").ok());  // miss
  CHECK(!cache.value().load("ZZZ").ok());               // invalid key
  CHECK(!cache.value().store("ZZZ", {}).ok());
  // Corrupt: plant a directory where the entry should be.
  fs::remove(root / key, ec);
  fs::create_directories(root / key, ec);
  CHECK(!cache.value().load(key).ok());
  CHECK(!fs::exists(root / key));  // discarded
  fs::remove_all(root, ec);

  std::printf("test_shader_pipe: PASS\n");
  return 0;
}
