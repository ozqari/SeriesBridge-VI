// Unit tests: BCPack lane geometry (synthetic layouts).

#include <cstdio>

#include "sb/blanes.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  // lane_layout: exact width rows + per + lane counts.
  {
    auto l1 = sb::blanes::lane_layout(1);
    CHECK(l1.has_value() && l1->lane_count == 12 && l1->per == 1);
    CHECK(l1->widths[0] == 7 && l1->widths[2] == 4);
    auto l7 = sb::blanes::lane_layout(7);
    CHECK(l7.has_value() && l7->lane_count == 16 && l7->per == 2);
    CHECK(l7->widths[7] == 6 && l7->widths[9] == 4);
    auto l6 = sb::blanes::lane_layout(6);
    CHECK(l6.has_value() && l6->lane_count == 16 && l6->per == 2);
    CHECK(!sb::blanes::lane_layout(2).has_value());
    CHECK(!sb::blanes::lane_layout(9).has_value());
    CHECK(sb::blanes::lane_stride(l7.value()) == 32);
    auto rb = sb::blanes::record_bytes(10, l7.value());
    CHECK(rb.ok() && rb.value() == 320);
    auto rb0 = sb::blanes::record_bytes(10, sb::blanes::LaneLayout{});
    CHECK(rb0.ok() && rb0.value() == 0);
  }
  // parse_header: group/model/reset from the width and byte.
  {
    auto h = sb::blanes::parse_header(7, 0xD5);
    CHECK(h.ok() && h.value().group == 4 && h.value().model == 69 &&
          h.value().reset);
    auto h2 = sb::blanes::parse_header(7, 0xC5);
    CHECK(h2.ok() && h2.value().model == 69 && !h2.value().reset);
    CHECK(!sb::blanes::parse_header(2, 0xFF).ok());
  }
  // init_cdf: prefix starts + ceil(2^32/freq) reciprocals.
  {
    const std::uint32_t freq[2] = {4, 4};
    auto c = sb::blanes::init_cdf(freq, 2);
    CHECK(c.ok());
    CHECK(c.value().start[0] == 0 && c.value().start[1] == 4);
    CHECK(c.value().recip[0] == 0x40000000ull);
    const std::uint32_t bad[2] = {4, 0};
    CHECK(!sb::blanes::init_cdf(bad, 2).ok());
    CHECK(!sb::blanes::init_cdf(nullptr, 0).ok());
  }
  // lane_control_step: header + short/long length phases.
  {
    sb::blanes::LaneControl st;
    auto h0 = sb::blanes::lane_control_step(st, 7, 0x00);
    CHECK(h0.ok() && h0.value().model == 112 && !h0.value().reset &&
          !h0.value().long_len && h0.value().left == 0 &&
          h0.value().phase == 1);
    auto hff = sb::blanes::lane_control_step(st, 7, 0xFF);
    CHECK(hff.ok() && hff.value().model == 79 && hff.value().reset &&
          hff.value().long_len && hff.value().phase == 1);
    CHECK(!sb::blanes::lane_control_step(st, 2, 0x00).ok());  // width < 3
    // Short length: b + 1, straight to payload.
    auto sh = sb::blanes::lane_control_step(h0.value(), 7, 0x05);
    CHECK(sh.ok() && sh.value().left == 6 && sh.value().phase == 3);
    // Long length: low byte, then (high << 8 | low) + 257.
    auto lo = sb::blanes::lane_control_step(hff.value(), 7, 0x05);
    CHECK(lo.ok() && lo.value().left == 5 && lo.value().phase == 2);
    auto hi = sb::blanes::lane_control_step(lo.value(), 7, 0x01);
    CHECK(hi.ok() && hi.value().left == 518 && hi.value().phase == 3);
    CHECK(!sb::blanes::lane_control_step(hi.value(), 7, 0x00).ok());
  }
  // make_rans_model + rans_step: symbol buckets, renorm, read/hold/end.
  {
    const std::uint32_t fa[2] = {3, 1};  // start [0, 3]
    auto ma = sb::blanes::make_rans_model(fa, 2);
    CHECK(ma.ok() && ma.value().start[1] == 3);
    const std::uint32_t fb[3] = {3, 1, 4};  // start [0, 3, 4]
    auto mb = sb::blanes::make_rans_model(fb, 3);
    CHECK(mb.ok() && mb.value().start[2] == 4);
    CHECK(!sb::blanes::make_rans_model(nullptr, 0).ok());
    const std::uint32_t z[2] = {3, 0};
    CHECK(!sb::blanes::make_rans_model(z, 2).ok());
    // Bucket 1: sym 1, x = 256*1 - 3 + 5.
    auto s1 = sb::blanes::rans_step(0x01000005, 7, false, std::nullopt,
                                    ma.value());
    CHECK(s1.ok() && s1.value().decoded && s1.value().sym == 1 &&
          s1.value().x == 258 && s1.value().left == 7 &&
          s1.value().need_byte);
    // Bucket 0: sym 0, x = 256*2 - 1 + 1.
    auto s0 = sb::blanes::rans_step(0x01000001, 7, false, std::nullopt,
                                    ma.value());
    CHECK(s0.ok() && s0.value().decoded && s0.value().sym == 0 &&
          s0.value().x == 512);
    // Bucket 2 via recip: sym 2, x = 256*4 - 4 + 4.
    auto s2 = sb::blanes::rans_step(0x01000004, 4, false, std::nullopt,
                                    mb.value());
    CHECK(s2.ok() && s2.value().decoded && s2.value().sym == 2 &&
          s2.value().x == 1024 && s2.value().left == 4);
    // Decode with a held (unconsumed) latch: need_byte is false.
    auto held = sb::blanes::rans_step(0x01000005, 7, false,
                                      std::optional<std::uint8_t>(0xFF),
                                      ma.value());
    CHECK(held.ok() && held.value().decoded && !held.value().need_byte &&
          held.value().left == 7);
    // Read below LOW: left drops, byte shifts in, lane holds.
    auto rd = sb::blanes::rans_step(0x100, 5, false,
                                    std::optional<std::uint8_t>(0xAB),
                                    ma.value());
    CHECK(rd.ok() && !rd.value().decoded && !rd.value().fragment_end &&
          rd.value().x == 0x100AB && rd.value().left == 4 &&
          rd.value().need_byte);
    // Hold at exactly LOW with symbols left.
    auto hold = sb::blanes::rans_step(sb::blanes::kLow, 3, false,
                                      std::nullopt, ma.value());
    CHECK(hold.ok() && hold.value().x == sb::blanes::kLow &&
          hold.value().left == 3 && !hold.value().fragment_end);
    // Fragment end: reset zeroes the state, otherwise it is kept.
    auto endr = sb::blanes::rans_step(sb::blanes::kLow, 0, true, std::nullopt,
                                      ma.value());
    CHECK(endr.ok() && endr.value().fragment_end &&
          endr.value().x == 0 && endr.value().need_byte);
    auto endk = sb::blanes::rans_step(sb::blanes::kLow, 0, false, std::nullopt,
                                      ma.value());
    CHECK(endk.ok() && endk.value().fragment_end &&
          endk.value().x == sb::blanes::kLow);
    // Corrupt input is refused, never wrapped.
    auto toosmall = sb::blanes::rans_step(0x0100000C, 1, false, std::nullopt,
                                          mb.value());
    CHECK(!toosmall.ok());  // sym 4 needs freq[3]: model too small
    auto toobig = sb::blanes::rans_step(0x01FFFFFF, 1, false, std::nullopt,
                                        mb.value());
    CHECK(!toobig.ok());  // sym 16384: out of u8 range
    const std::uint32_t ten[10] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
    auto m10 = sb::blanes::make_rans_model(ten, 10);
    CHECK(m10.ok());
    CHECK(!sb::blanes::rans_step(0x0100012C, 1, false, std::nullopt,
                                 m10.value())
               .ok());  // bucket 9: out of range
    sb::blanes::RansModel bad;
    CHECK(!sb::blanes::rans_step(sb::blanes::kLow + 1, 1, false, std::nullopt,
                                 bad)
               .ok());
  }
  CHECK(sb::blanes::kLow == (1u << 24) && sb::blanes::kHistory == 256 &&
        sb::blanes::kRoundBytes == 8 && sb::blanes::kModels == 128);
  std::printf("test_blanes: PASS\n");
  return 0;
}
