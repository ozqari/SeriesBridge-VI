#pragma once
// Versioned local IPC framing between launcher and runtime/worker.
//
// Wire format (all integers little-endian):
//   magic u32  ('SBIP' = 0x50494253) | version u16 (1) | type u32 |
//   payload_len u32 | payload bytes | crc u32 (FNV-1a32 over header+payload)
//
// `decode` accepts exactly one frame and validates every field, including
// size caps and the checksum. Transports must provide frame boundaries
// (the Win32 named-pipe wrapper below reads header-then-body).
// Never transmit credentials, keys, or secrets in a message.

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "sb/result.h"

namespace sb::ipc {

inline constexpr std::uint32_t kMagic = 0x50494253u;
inline constexpr std::uint16_t kVersion = 1;
inline constexpr std::size_t kMaxPayload = 4u * 1024u * 1024u;
inline constexpr std::size_t kHeaderSize = 4 + 2 + 4 + 4;  // magic+version+type+len

enum class MsgType : std::uint32_t {
  Hello = 1,
  StartRuntime = 2,
  StopRuntime = 3,
  Progress = 4,
  Log = 5,
  Ack = 6,
  Error = 7,
  Shutdown = 8,
};

struct Message {
  MsgType type = MsgType::Hello;
  std::vector<std::uint8_t> payload;
};

[[nodiscard]] const char* to_string(MsgType type);
[[nodiscard]] std::uint32_t checksum(std::span<const std::uint8_t> bytes);  // FNV-1a32, integrity only

ValueOr<std::vector<std::uint8_t>> encode(const Message& msg);
ValueOr<Message> decode(std::span<const std::uint8_t> bytes);

#ifdef _WIN32
// Blocking named-pipe endpoint with deadline-bounded reads.
// Server side (launcher) creates the pipe; client (runtime) connects.
// Restrictive ACL: current user only (see ipc_win32.cpp).
class Pipe {
 public:
  Pipe();
  Pipe(Pipe&& other) noexcept;
  Pipe& operator=(Pipe&& other) noexcept;
  ~Pipe();

  Pipe(const Pipe&) = delete;
  Pipe& operator=(const Pipe&) = delete;

  static ValueOr<Pipe> serve(const std::string& name);
  static ValueOr<Pipe> connect(const std::string& name, std::uint32_t timeout_ms);

  Status write_frame(const Message& msg);
  ValueOr<Message> read_frame(std::uint32_t timeout_ms);
  void close();

 private:
  void* handle_;  // HANDLE; void* keeps windows.h out of the header
};
#endif

}  // namespace sb::ipc
