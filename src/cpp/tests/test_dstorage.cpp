// Unit tests: DirectStorage options/request/queue shapes (synthetic).

#include <cstdio>
#include <vector>

#include "sb/dstorage.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  // Options bitfields: zlib | bcpack 7 | swizzle 2 | phys + memory.
  {
    const std::uint64_t raw = (1ull << 0) | (7ull << 1) | (2ull << 5) |
                              (1ull << 21) | (1ull << 22);
    auto o = sb::dstorage::parse_options(raw);
    CHECK(o.zlib && o.bcpack_mode == 7 && o.swizzle_mode == 2);
    CHECK(o.dest_phys_pages && o.source_is_memory && !o.source_phys_pages);
    CHECK(sb::dstorage::options_known(o));
    CHECK(!sb::dstorage::options_known(sb::dstorage::parse_options(1ull << 24)));
    CHECK(sb::dstorage::can_process_bcpack(1));
    CHECK(sb::dstorage::can_process_bcpack(7));
    CHECK(!sb::dstorage::can_process_bcpack(0));
    CHECK(!sb::dstorage::can_process_bcpack(2));
    CHECK(!sb::dstorage::can_process_bcpack(8));
    CHECK(sb::dstorage::bcpack_name(0) == "none");
    CHECK(sb::dstorage::bcpack_name(6) == "BC6H");
    CHECK(sb::dstorage::bcpack_name(9) == "mode 9");
  }
  // Request layout: 0x48 bytes at the documented offsets.
  {
    std::vector<std::uint8_t> buf(0x48, 0);
    auto put64 = [&](std::size_t at, std::uint64_t v) {
      for (int k = 0; k < 8; ++k)
        buf.at(at + k) = static_cast<std::uint8_t>((v >> (8 * k)) & 0xFF);
    };
    auto put32 = [&](std::size_t at, std::uint32_t v) {
      for (int k = 0; k < 4; ++k)
        buf.at(at + k) = static_cast<std::uint8_t>((v >> (8 * k)) & 0xFF);
    };
    put64(0x00, (3ull << 1));  // BC3, no zlib
    put64(0x08, 0x5000);
    buf.at(0x10) = 7;
    put32(0x18, 0x4000);
    put64(0x20, 0x6000);
    put64(0x28, 0x100);
    put32(0x30, 0x200);
    put32(0x34, 0x300);
    put64(0x38, 0x42);
    auto r = sb::dstorage::parse_request(buf.data(), buf.size());
    CHECK(r.ok());
    CHECK(r.value().options.bcpack_mode == 3);
    CHECK(r.value().destination == 0x5000);
    CHECK(r.value().dest_page_offset == 7);
    CHECK(r.value().dest_size == 0x4000 && r.value().source == 0x6000);
    CHECK(r.value().file_offset == 0x100 && r.value().source_size == 0x200);
    CHECK(r.value().intermediate_size == 0x300 && r.value().cancel_tag == 0x42);
    CHECK(!sb::dstorage::parse_request(buf.data(), 0x47).ok());
  }
  // Queue desc: source type, capacity, priority, name.
  {
    std::vector<std::uint8_t> buf(0x18, 0);
    buf[0] = 1;
    buf[8] = 16;
    buf[10] = static_cast<std::uint8_t>(-1);
    auto d = sb::dstorage::parse_queue_desc(buf.data(), buf.size());
    CHECK(d.ok() && d.value().source_type == 1 && d.value().capacity == 16);
    CHECK(d.value().priority == -1);
    CHECK(sb::dstorage::validate_priority(2, true).ok());
    CHECK(!sb::dstorage::validate_priority(3, false).ok());
    CHECK(!sb::dstorage::validate_priority(-2, false).ok());
    // Memory queues run at priority 2 (upstream create-queue rule).
    CHECK(!sb::dstorage::validate_priority(0, true).ok());
    CHECK(sb::dstorage::validate_priority(0, false).ok());
    CHECK(!sb::dstorage::parse_queue_desc(buf.data(), 8).ok());
  }
  // Refusal counters: per-mode nibble slots.
  {
    sb::dstorage::BcpackRefusals r;
    r.note(2, true, 100, 10);
    r.note(9, false, 50, 0);
    CHECK(r.requests[2] == 1 && r.with_zlib[2] == 1 && r.bytes[2] == 100);
    CHECK(r.filled_bytes[2] == 10 && r.requests[9] == 1 && r.total == 2);
  }
  CHECK(sb::dstorage::kRequestBytes == 0x48);
  CHECK(sb::dstorage::kErrorRecordBytes == 0x290);
  std::printf("test_dstorage: PASS\n");
  return 0;
}
