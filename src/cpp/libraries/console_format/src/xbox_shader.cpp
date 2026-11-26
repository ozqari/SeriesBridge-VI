// Structural Xbox container walk. Every offset is validated with
// overflow-checked arithmetic before any byte is read; unknown versions,
// bad magics, and out-of-range tables are errors, never guesses.

#include "sb/xbox_shader.h"

#include <cstring>

#include "sb/span_reader.h"

namespace sb::xbox {

namespace {
constexpr std::size_t kMaxBytes = 512u * 1024u * 1024u;
constexpr std::size_t kFssmStageStride = 0x88;
constexpr std::size_t kFssmStageBase = 0x100;
constexpr std::size_t kFssmMaxStages = 8;

bool pal_stage_known(std::uint8_t hh) {
  return hh >= 2 && hh <= 7;
}

std::uint64_t fnv1a64(std::span<const std::uint8_t> bytes) {
  std::uint64_t h = 14695981039346656037ull;
  for (std::uint8_t b : bytes) {
    h ^= b;
    h *= 1099511628211ull;
  }
  return h;
}

std::string to_hex16(std::uint64_t v) {
  static constexpr char kDigits[] = "0123456789abcdef";
  std::string out(16, '0');
  for (int i = 15; i >= 0; --i) {
    out[static_cast<std::size_t>(i)] = kDigits[v & 0xF];
    v >>= 4;
  }
  return out;
}

bool magic_is(std::span<const std::uint8_t> bytes, std::size_t off, const char* m4) {
  if (off + 4 > bytes.size()) {
    return false;
  }
  return std::memcmp(bytes.data() + off, m4, 4) == 0;
}
}  // namespace

ValueOr<XdatInfo> parse_xdat(std::span<const std::uint8_t> bytes) {
  if (bytes.size() > kMaxBytes) {
    return ValueOr<XdatInfo>::Err("xdat: exceeds 512 MiB cap");
  }
  if (!magic_is(bytes, 0, "XDAT")) {
    return ValueOr<XdatInfo>::Err("xdat: bad magic (want XDAT)");
  }
  SpanReader r(bytes);
  // Per session notes: program-header-relative offsets live at +0x18.
  std::uint32_t prog_off = 0, prog_size = 0;
  if (!r.read_le<std::uint32_t>(0x18, prog_off) || !r.read_le<std::uint32_t>(0x1C, prog_size)) {
    return ValueOr<XdatInfo>::Err("xdat: truncated program header");
  }
  std::size_t end = 0;
  if (!checked_add(prog_off, prog_size, end) || end > bytes.size() || prog_size == 0) {
    return ValueOr<XdatInfo>::Err("xdat: program range out of bounds");
  }
  XdatInfo info;
  info.program_offset = prog_off;
  info.program_size = prog_size;
  return ValueOr<XdatInfo>::Of(info);
}

ValueOr<XbchInfo> parse_xbch(std::span<const std::uint8_t> bytes) {
  if (bytes.size() > kMaxBytes) {
    return ValueOr<XbchInfo>::Err("xbch: exceeds 512 MiB cap");
  }
  if (!magic_is(bytes, 0, "XBCH")) {
    return ValueOr<XbchInfo>::Err("xbch: bad magic (want XBCH)");
  }
  SpanReader r(bytes);
  std::uint32_t version = 0;
  if (!r.read_le<std::uint32_t>(4, version)) {
    return ValueOr<XbchInfo>::Err("xbch: truncated version");
  }
  if (version != 3) {
    return ValueOr<XbchInfo>::Err("xbch: unsupported version (want v3)");
  }
  // Per session notes: zlib payload starts at +0x18. Inflation is deferred
  // (needs a pinned inflate dependency); we only bound the payload.
  constexpr std::size_t kPayload = 0x18;
  if (bytes.size() <= kPayload) {
    return ValueOr<XbchInfo>::Err("xbch: no payload after header");
  }
  XbchInfo info;
  info.version = version;
  info.payload_offset = kPayload;
  info.payload_size = bytes.size() - kPayload;
  return ValueOr<XbchInfo>::Of(info);
}

ValueOr<FssmInfo> parse_fssm(std::span<const std::uint8_t> bytes) {
  if (bytes.size() > kMaxBytes) {
    return ValueOr<FssmInfo>::Err("fssm: exceeds 512 MiB cap");
  }
  if (!magic_is(bytes, 0, "FSSM")) {
    return ValueOr<FssmInfo>::Err("fssm: bad magic (want FSSM)");
  }
  SpanReader r(bytes);
  std::uint32_t version = 0;
  if (!r.read_le<std::uint32_t>(4, version) || version != 0x101) {
    return ValueOr<FssmInfo>::Err("fssm: unsupported version (want 0x101)");
  }
  // Code range: u64 at +0xC0 (offset counted FROM +0x10) and u64 at +0xC8.
  std::uint64_t code_rel = 0, code_size = 0;
  if (!r.read_le<std::uint64_t>(0xC0, code_rel) || !r.read_le<std::uint64_t>(0xC8, code_size)) {
    return ValueOr<FssmInfo>::Err("fssm: truncated code header");
  }
  std::size_t code_off = 0;
  if (!checked_add(static_cast<std::size_t>(0x10), code_rel, code_off) || code_size == 0) {
    return ValueOr<FssmInfo>::Err("fssm: bad code offset/size");
  }
  std::size_t code_end = 0;
  if (!checked_add(code_off, code_size, code_end) || code_end > bytes.size()) {
    return ValueOr<FssmInfo>::Err("fssm: code range out of bounds");
  }
  FssmInfo info;
  info.version = version;
  info.code_offset = code_off;
  info.code_size = code_size;

  // Stage table: slots from +0x100 every 0x88 bytes. A slot is live when its
  // tag matches 0xC00002AAHH (UNVERIFIED mask; AA semantics unknown, HH must
  // be a known PAL stage). Scan stops at the first non-matching slot.
  for (std::size_t i = 0; i < kFssmMaxStages; ++i) {
    std::size_t slot = 0;
    if (!checked_add(kFssmStageBase, i * kFssmStageStride, slot) ||
        !checked_add(slot, 8, slot) || slot > bytes.size()) {
      break;
    }
    std::uint64_t tag = 0;
    if (!r.read_le<std::uint64_t>(slot, tag)) {
      break;
    }
    const std::uint32_t hi = static_cast<std::uint32_t>(tag >> 32);
    const std::uint8_t hh = static_cast<std::uint8_t>(tag & 0xFF);
    // UNVERIFIED: top bytes must be C0 00 02; low byte must be a PAL stage.
    if ((hi & 0xFFFFFF00u) != 0xC0000200u || !pal_stage_known(hh)) {
      break;
    }
    StageDesc d;
    d.pal_stage = hh;
    d.slot_offset = slot;
    info.stages.push_back(d);
  }
  info.content_key = to_hex16(fnv1a64(bytes.subspan(0, code_end)));
  return ValueOr<FssmInfo>::Of(std::move(info));
}

}  // namespace sb::xbox
