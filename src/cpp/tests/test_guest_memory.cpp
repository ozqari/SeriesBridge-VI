// Unit tests: guest page model -- commit, fault, aliasing, decommit, bounds.

#include <cstdint>
#include <cstdio>
#include <vector>

#include "sb/guest_memory.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  using sb::guest::GuestMemory;

  // Bad configs rejected.
  CHECK(!GuestMemory::create({16ull << 20, 8192}).ok());
  CHECK(!GuestMemory::create({0, 4096}).ok());
  CHECK(!GuestMemory::create({1000, 4096}).ok());  // not a page multiple

  auto mem = GuestMemory::create({16ull << 20, 4096});
  CHECK(mem.ok());
  auto& m = mem.value();

  // Write commits on first touch; read back exact bytes across a boundary.
  std::vector<std::uint8_t> pattern(5000);
  for (std::size_t i = 0; i < pattern.size(); ++i) {
    pattern[i] = static_cast<std::uint8_t>((i * 13 + 7) & 0xFF);
  }
  CHECK(m.write(4000, pattern).ok());  // straddles pages 0 and 1
  auto back = m.read(4000, pattern.size());
  CHECK(back.ok() && back.value() == pattern);
  CHECK(m.stats().pages == 2);

  // Uncommitted reads fault; they must never synthesize data.
  CHECK(!m.read(0x8000, 16).ok());

  // Out-of-bounds and overflow rejected.
  CHECK(!m.write(16ull << 20, std::vector<std::uint8_t>{1}).ok());
  CHECK(!m.write(UINT64_MAX - 4, std::vector<std::uint8_t>{1, 2, 3, 4, 5, 6}).ok());
  CHECK(!m.read(UINT64_MAX - 4, 16).ok());

  // Alias: writes through the view land on the backing page and vice versa.
  CHECK(m.commit(0x20000, 4096).ok());
  CHECK(m.alias(0x30000, 0x20000, 4096).ok());
  CHECK(m.write(0x30000, std::vector<std::uint8_t>{9, 8, 7}).ok());
  auto via_src = m.read(0x20000, 3);
  CHECK(via_src.ok());
  CHECK((via_src.value() == std::vector<std::uint8_t>{9, 8, 7}));
  CHECK(m.write(0x20000, std::vector<std::uint8_t>{1, 2, 3}).ok());
  auto via_view = m.read(0x30000, 3);
  CHECK(via_view.ok());
  CHECK((via_view.value() == std::vector<std::uint8_t>{1, 2, 3}));
  CHECK(m.stats().aliases == 1);

  // Alias over a committed page is refused (would hide a live mapping).
  CHECK(!m.alias(0x20000, 0x1000, 4096).ok());
  // Overlapping alias views refused.
  CHECK(!m.alias(0x30000, 0x40000, 4096).ok());

  // Decommit drops backing and covering aliases; reads fault again.
  CHECK(m.decommit(0x20000, 4096).ok());
  CHECK(!m.read(0x20000, 4).ok());
  CHECK(m.stats().aliases == 0);

  // 64 KiB pages work too.
  auto big = GuestMemory::create({1ull << 20, 65536});
  CHECK(big.ok());
  CHECK(big.value().commit(0, 65536).ok());
  CHECK(big.value().stats().pages == 1);

  std::printf("test_guest_memory: PASS\n");
  return 0;
}
