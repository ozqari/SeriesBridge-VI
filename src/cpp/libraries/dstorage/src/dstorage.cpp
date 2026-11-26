// DirectStorage request/queue parsing + BCPack door.

#include "sb/dstorage.h"

namespace sb::dstorage {
namespace {

std::uint64_t rd64(const std::uint8_t* p) {
  std::uint64_t v = 0;
  for (int k = 0; k < 8; ++k) v |= static_cast<std::uint64_t>(p[k]) << (8 * k);
  return v;
}

std::uint32_t rd32(const std::uint8_t* p) {
  return static_cast<std::uint32_t>(p[0]) |
         (static_cast<std::uint32_t>(p[1]) << 8) |
         (static_cast<std::uint32_t>(p[2]) << 16) |
         (static_cast<std::uint32_t>(p[3]) << 24);
}

std::uint16_t rd16(const std::uint8_t* p) {
  return static_cast<std::uint16_t>(p[0] | (p[1] << 8));
}

}  // namespace

Options parse_options(std::uint64_t raw) {
  Options o;
  o.zlib = (raw & kZlibBit) != 0;
  o.bcpack_mode =
      static_cast<std::uint8_t>((raw & kBcpackMask) >> kBcpackShift);
  o.swizzle_mode =
      static_cast<std::uint16_t>((raw & kSwizzleMask) >> kSwizzleShift);
  o.dest_phys_pages = (raw & kDestPhysPagesBit) != 0;
  o.source_is_memory = (raw & kSourceMemoryBit) != 0;
  o.source_phys_pages = (raw & kSourcePhysPagesBit) != 0;
  o.reserved = raw >> 24;
  return o;
}

bool options_known(const Options& o) { return o.reserved == 0; }

bool can_process_bcpack(std::uint8_t mode) {
  // BC2 has no lane layout, mode 0 means "none", modes > 7 are refused.
  return mode == 1 || mode == 3 || mode == 4 || mode == 5 || mode == 6 ||
         mode == 7;
}

std::string bcpack_name(std::uint8_t mode) {
  static const char* kNames[8] = {"none", "BC1", "BC2", "BC3",
                                  "BC4",  "BC5", "BC6H", "BC7"};
  if (mode < 8) return kNames[mode];
  return "mode " + std::to_string(mode);
}

ValueOr<Request> parse_request(const std::uint8_t* bytes, std::size_t count) {
  if (bytes == nullptr || count < kRequestBytes) {
    return ValueOr<Request>::Err("request needs 0x48 bytes");
  }
  Request r;
  r.options = parse_options(rd64(bytes));
  r.destination = rd64(bytes + 8);
  r.dest_page_offset = rd16(bytes + 0x10);
  r.dest_size = rd32(bytes + 0x18);
  r.source = rd64(bytes + 0x20);
  r.file_offset = rd64(bytes + 0x28);
  r.source_size = rd32(bytes + 0x30);
  r.intermediate_size = rd32(bytes + 0x34);
  r.cancel_tag = rd64(bytes + 0x38);
  r.name_ptr = rd64(bytes + 0x40);
  return ValueOr<Request>::Of(r);
}

ValueOr<QueueDesc> parse_queue_desc(const std::uint8_t* bytes,
                                    std::size_t count) {
  if (bytes == nullptr || count < kQueueDescBytes) {
    return ValueOr<QueueDesc>::Err("queue desc needs 0x18 bytes");
  }
  QueueDesc d;
  d.source_type = rd32(bytes);
  d.capacity = rd16(bytes + 8);
  d.priority = static_cast<std::int8_t>(bytes[10]);
  d.name_ptr = rd64(bytes + 0x10);
  return ValueOr<QueueDesc>::Of(d);
}

Status validate_priority(std::int8_t priority, bool memory_queue) {
  if (priority < -1 || priority > 2) {
    return Status::Fail("priority outside -1..2");
  }
  // Upstream create-queue rule: memory queues run at priority 2.
  if (memory_queue && priority != 2) {
    return Status::Fail("memory queue needs priority 2");
  }
  return Status::Ok();
}

void BcpackRefusals::note(std::uint8_t mode, bool with_zlib_flag,
                          std::uint64_t byte_count, std::uint64_t filled) {
  const std::size_t m = mode & 0xF;
  requests[m] += 1;
  if (with_zlib_flag) with_zlib[m] += 1;
  bytes[m] += byte_count;
  filled_bytes[m] += filled;
  total += 1;
}

}  // namespace sb::dstorage
