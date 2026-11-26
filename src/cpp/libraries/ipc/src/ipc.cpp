// Portable IPC framing: encode/decode with full validation.
// Transport lives in ipc_win32.cpp (_WIN32 only).

#include "sb/ipc.h"

#include "sb/span_reader.h"

namespace sb::ipc {

const char* to_string(MsgType type) {
  switch (type) {
    case MsgType::Hello:
      return "Hello";
    case MsgType::StartRuntime:
      return "StartRuntime";
    case MsgType::StopRuntime:
      return "StopRuntime";
    case MsgType::Progress:
      return "Progress";
    case MsgType::Log:
      return "Log";
    case MsgType::Ack:
      return "Ack";
    case MsgType::Error:
      return "Error";
    case MsgType::Shutdown:
      return "Shutdown";
  }
  return "Unknown";
}

std::uint32_t checksum(std::span<const std::uint8_t> bytes) {
  std::uint32_t hash = 2166136261u;
  for (std::uint8_t b : bytes) {
    hash ^= b;
    hash *= 16777619u;
  }
  return hash;
}

namespace {
void append_u16(std::vector<std::uint8_t>& out, std::uint16_t v) {
  out.push_back(static_cast<std::uint8_t>(v & 0xFF));
  out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
}

void append_u32(std::vector<std::uint8_t>& out, std::uint32_t v) {
  for (int i = 0; i < 4; ++i) {
    out.push_back(static_cast<std::uint8_t>((v >> (8 * i)) & 0xFF));
  }
}

bool valid_type(std::uint32_t v) {
  return v >= static_cast<std::uint32_t>(MsgType::Hello) &&
         v <= static_cast<std::uint32_t>(MsgType::Shutdown);
}
}  // namespace

ValueOr<std::vector<std::uint8_t>> encode(const Message& msg) {
  if (!valid_type(static_cast<std::uint32_t>(msg.type))) {
    return ValueOr<std::vector<std::uint8_t>>::Err("encode: unknown message type");
  }
  if (msg.payload.size() > kMaxPayload) {
    return ValueOr<std::vector<std::uint8_t>>::Err("encode: payload exceeds 4 MiB cap");
  }
  std::vector<std::uint8_t> out;
  out.reserve(kHeaderSize + msg.payload.size() + 4);
  append_u32(out, kMagic);
  append_u16(out, kVersion);
  append_u32(out, static_cast<std::uint32_t>(msg.type));
  append_u32(out, static_cast<std::uint32_t>(msg.payload.size()));
  out.insert(out.end(), msg.payload.begin(), msg.payload.end());
  append_u32(out, checksum(std::span<const std::uint8_t>(out.data(), out.size())));
  return ValueOr<std::vector<std::uint8_t>>::Of(std::move(out));
}

ValueOr<Message> decode(std::span<const std::uint8_t> bytes) {
  if (bytes.size() < kHeaderSize + 4) {
    return ValueOr<Message>::Err("decode: frame smaller than header+crc");
  }
  SpanReader r(bytes);
  std::uint32_t magic = 0, type_raw = 0, len = 0;
  std::uint16_t version = 0;
  if (!r.read_le<std::uint32_t>(0, magic) || !r.read_le<std::uint16_t>(4, version) ||
      !r.read_le<std::uint32_t>(6, type_raw) || !r.read_le<std::uint32_t>(10, len)) {
    return ValueOr<Message>::Err("decode: truncated header");
  }
  if (magic != kMagic) {
    return ValueOr<Message>::Err("decode: bad magic");
  }
  if (version != kVersion) {
    return ValueOr<Message>::Err("decode: version mismatch");
  }
  if (!valid_type(type_raw)) {
    return ValueOr<Message>::Err("decode: unknown message type");
  }
  if (len > kMaxPayload) {
    return ValueOr<Message>::Err("decode: payload length exceeds 4 MiB cap");
  }
  std::size_t total = 0;
  if (!checked_add(kHeaderSize, len, total) || !checked_add(total, 4, total)) {
    return ValueOr<Message>::Err("decode: length arithmetic overflow");
  }
  if (bytes.size() != total) {
    return ValueOr<Message>::Err("decode: frame size does not match header length");
  }
  std::uint32_t want = 0;
  if (!r.read_le<std::uint32_t>(kHeaderSize + len, want)) {
    return ValueOr<Message>::Err("decode: truncated checksum");
  }
  if (checksum(bytes.subspan(0, kHeaderSize + len)) != want) {
    return ValueOr<Message>::Err("decode: checksum mismatch");
  }
  Message msg;
  msg.type = static_cast<MsgType>(type_raw);
  msg.payload.assign(bytes.begin() + static_cast<std::ptrdiff_t>(kHeaderSize),
                     bytes.begin() + static_cast<std::ptrdiff_t>(kHeaderSize + len));
  return ValueOr<Message>::Of(std::move(msg));
}

}  // namespace sb::ipc
