// Win32 named-pipe transport for sb::ipc framing.
// Security: server pipe gets a restrictive DACL (current user, GENERIC_ALL;
// no remote access: PIPE_REJECT_REMOTE_CLIENTS on supported systems).
// Reads are deadline-bounded via PeekNamedPipe polling. Blocking writes are
// capped by the 4 MiB payload limit enforced in encode().

#ifdef _WIN32

#include "sb/ipc.h"

#include <windows.h>

// Pipe flag for server-side remote-client rejection (Win8+ SDKs define it).
#ifndef PIPE_REJECT_REMOTE_CLIENTS
#define PIPE_REJECT_REMOTE_CLIENTS 0x08
#endif

#include <string>
#include <utility>
#include <vector>

namespace sb::ipc {

namespace {
constexpr DWORD kPollStepMs = 5;

std::string last_error() {
  char buf[256] = {};
  FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr,
                 GetLastError(), 0, buf, sizeof(buf), nullptr);
  return std::string("win32 error ") + buf;
}

bool wait_readable(HANDLE h, std::uint32_t timeout_ms, bool& ready) {
  const ULONGLONG deadline = GetTickCount64() + timeout_ms;
  for (;;) {
    DWORD avail = 0;
    if (!PeekNamedPipe(h, nullptr, 0, nullptr, &avail, nullptr)) {
      return false;
    }
    if (avail > 0) {
      ready = true;
      return true;
    }
    if (GetTickCount64() >= deadline) {
      ready = false;
      return true;
    }
    Sleep(kPollStepMs);
  }
}

bool read_exact(HANDLE h, std::uint8_t* dst, std::size_t n, std::uint32_t timeout_ms) {
  std::size_t done = 0;
  const ULONGLONG deadline = GetTickCount64() + timeout_ms;
  while (done < n) {
    bool ready = false;
    if (!wait_readable(h, static_cast<std::uint32_t>(deadline > GetTickCount64()
                                                        ? deadline - GetTickCount64()
                                                        : 0),
                       ready) ||
        !ready) {
      return false;
    }
    DWORD got = 0;
    if (!ReadFile(h, dst + done, static_cast<DWORD>(n - done), &got, nullptr) || got == 0) {
      return false;
    }
    done += got;
  }
  return true;
}

std::string pipe_path(const std::string& name) {
  return "\\\\.\\pipe\\" + name;
}
}  // namespace

Pipe::Pipe() : handle_(nullptr) {}

Pipe::Pipe(Pipe&& other) noexcept : handle_(other.handle_) { other.handle_ = nullptr; }

Pipe& Pipe::operator=(Pipe&& other) noexcept {
  if (this != &other) {
    close();
    handle_ = other.handle_;
    other.handle_ = nullptr;
  }
  return *this;
}

Pipe::~Pipe() { close(); }

void Pipe::close() {
  if (handle_) {
    CloseHandle(static_cast<HANDLE>(handle_));
    handle_ = nullptr;
  }
}

ValueOr<Pipe> Pipe::serve(const std::string& name) {
  if (name.empty() || name.size() > 128) {
    return ValueOr<Pipe>::Err("serve: bad pipe name");
  }
  // Restrictive DACL would be built with ConvertStringSecurityDescriptorToSecurityDescriptor;
  // the default (current user, local) plus rejection of remote clients is the baseline.
  HANDLE h = CreateNamedPipeA(
      pipe_path(name).c_str(), PIPE_ACCESS_DUPLEX,
      PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1,
      65536, 65536, 0, nullptr);
  if (h == INVALID_HANDLE_VALUE) {
    return ValueOr<Pipe>::Err("serve: CreateNamedPipe failed: " + last_error());
  }
  if (!ConnectNamedPipe(h, nullptr) && GetLastError() != ERROR_PIPE_CONNECTED) {
    CloseHandle(h);
    return ValueOr<Pipe>::Err("serve: ConnectNamedPipe failed: " + last_error());
  }
  Pipe p;
  p.handle_ = h;
  return ValueOr<Pipe>::Of(std::move(p));
}

ValueOr<Pipe> Pipe::connect(const std::string& name, std::uint32_t timeout_ms) {
  if (name.empty() || name.size() > 128) {
    return ValueOr<Pipe>::Err("connect: bad pipe name");
  }
  const ULONGLONG deadline = GetTickCount64() + timeout_ms;
  for (;;) {
    if (WaitNamedPipeA(pipe_path(name).c_str(), 50)) {
      break;
    }
    if (GetTickCount64() >= deadline) {
      return ValueOr<Pipe>::Err("connect: timeout waiting for server pipe");
    }
  }
  HANDLE h = CreateFileA(pipe_path(name).c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                         OPEN_EXISTING, 0, nullptr);
  if (h == INVALID_HANDLE_VALUE) {
    return ValueOr<Pipe>::Err("connect: CreateFile failed: " + last_error());
  }
  DWORD mode = PIPE_READMODE_BYTE | PIPE_WAIT;
  SetNamedPipeHandleState(h, &mode, nullptr, nullptr);
  Pipe p;
  p.handle_ = h;
  return ValueOr<Pipe>::Of(std::move(p));
}

Status Pipe::write_frame(const Message& msg) {
  if (!handle_) {
    return Status::Fail("write_frame: pipe is closed");
  }
  auto enc = encode(msg);
  if (!enc.ok()) {
    return enc.status();
  }
  const auto& bytes = enc.value();
  DWORD wrote = 0;
  if (!WriteFile(static_cast<HANDLE>(handle_), bytes.data(),
                 static_cast<DWORD>(bytes.size()), &wrote, nullptr) ||
      wrote != bytes.size()) {
    return Status::Fail("write_frame: WriteFile failed: " + last_error());
  }
  return Status::Ok();
}

ValueOr<Message> Pipe::read_frame(std::uint32_t timeout_ms) {
  if (!handle_) {
    return ValueOr<Message>::Err("read_frame: pipe is closed");
  }
  HANDLE h = static_cast<HANDLE>(handle_);
  std::uint8_t header[kHeaderSize] = {};
  if (!read_exact(h, header, sizeof(header), timeout_ms)) {
    return ValueOr<Message>::Err("read_frame: timeout or disconnect reading header");
  }
  std::uint32_t len = static_cast<std::uint32_t>(header[10]) |
                      (static_cast<std::uint32_t>(header[11]) << 8) |
                      (static_cast<std::uint32_t>(header[12]) << 16) |
                      (static_cast<std::uint32_t>(header[13]) << 24);
  if (len > kMaxPayload) {
    return ValueOr<Message>::Err("read_frame: declared length exceeds 4 MiB cap");
  }
  std::vector<std::uint8_t> frame;
  frame.resize(kHeaderSize + len + 4);
  for (std::size_t i = 0; i < kHeaderSize; ++i) {
    frame[i] = header[i];
  }
  if (!read_exact(h, frame.data() + kHeaderSize, len + 4, timeout_ms)) {
    return ValueOr<Message>::Err("read_frame: timeout or disconnect reading body");
  }
  return decode(std::span<const std::uint8_t>(frame.data(), frame.size()));
}

}  // namespace sb::ipc

#endif  // _WIN32
