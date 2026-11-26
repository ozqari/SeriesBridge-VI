// Unit tests: IPC framing -- round-trip, and every rejection path.

#include <cstdint>
#include <cstdio>
#include <vector>

#include "sb/ipc.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  using sb::ipc::Message;
  using sb::ipc::MsgType;

  // Round-trip every message type, empty and non-empty payloads.
  for (std::uint32_t t = static_cast<std::uint32_t>(MsgType::Hello);
       t <= static_cast<std::uint32_t>(MsgType::Shutdown); ++t) {
    for (int big = 0; big < 2; ++big) {
      Message m;
      m.type = static_cast<MsgType>(t);
      if (big) {
        m.payload.assign(1000, 0xAB);
      }
      auto enc = sb::ipc::encode(m);
      CHECK(enc.ok());
      auto dec = sb::ipc::decode(enc.value());
      CHECK(dec.ok());
      CHECK(dec.value().type == m.type);
      CHECK(dec.value().payload == m.payload);
    }
  }

  auto good = sb::ipc::encode(Message{MsgType::Progress, {1, 2, 3}});
  CHECK(good.ok());

  // Bad magic.
  {
    auto b = good.value();
    b[0] = 'X';
    CHECK(!sb::ipc::decode(b).ok());
  }
  // Version mismatch.
  {
    auto b = good.value();
    b[4] = 0xFF;
    CHECK(!sb::ipc::decode(b).ok());
  }
  // Unknown type.
  {
    auto b = good.value();
    b[6] = 0x7F;
    CHECK(!sb::ipc::decode(b).ok());
  }
  // Truncated frame.
  {
    auto b = good.value();
    b.pop_back();
    CHECK(!sb::ipc::decode(b).ok());
  }
  {
    std::vector<std::uint8_t> tiny = {1, 2, 3};
    CHECK(!sb::ipc::decode(tiny).ok());
  }
  // Checksum mismatch.
  {
    auto b = good.value();
    b[sb::ipc::kHeaderSize] ^= 0xFF;
    CHECK(!sb::ipc::decode(b).ok());
  }
  // Trailing garbage rejected (exact-frame rule).
  {
    auto b = good.value();
    b.push_back(0x00);
    CHECK(!sb::ipc::decode(b).ok());
  }
  // Declared length beyond the cap.
  {
    auto b = good.value();
    b[10] = 0xFF;
    b[11] = 0xFF;
    b[12] = 0xFF;
    b[13] = 0xFF;
    CHECK(!sb::ipc::decode(b).ok());
  }
  // Oversize payload refused at encode time.
  {
    Message m{MsgType::Log, {}};
    m.payload.assign(sb::ipc::kMaxPayload + 1, 0);
    CHECK(!sb::ipc::encode(m).ok());
  }
  // Bad encode type refused.
  {
    Message m{static_cast<MsgType>(0xFFFF), {}};
    CHECK(!sb::ipc::encode(m).ok());
  }

  std::printf("test_ipc: PASS\n");
  return 0;
}
