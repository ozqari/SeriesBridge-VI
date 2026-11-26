#pragma once
// BCPack lane geometry + rANS table-init math (portable; no VIctory code).
//
// Geometry facts from the fetched XCL code
// (scratch/code/xcl/crates/xcl/src/hle/bcpack/victory.rs — ported there from
// VIctory, GPL-3.0 — independent implementation of the observed SHAPES only,
// no decoder code copied):
//   lane_layout(bc): symbol-bits-minus-1 per lane + symbols per lane/block:
//     1: [7,7,4,5,4,4,5,4,7,7,7,7]x1 | 3: [3,3,7,5,5,5,5,4,5,4,7,7]x2 |
//     4: [7,7,7,7,5,5,5,5,5,5,5,5]x1 | 5: [3,3,7,7,5,5,5,5,5,5,5,5]x2 |
//     6: [3,3,7,7,7,4,4,4,5,5,5,7,7,7,7,4]x2 |
//     7: [3,3,7,7,7,7,7,6,6,4,5,7,7,7,7,4]x2.
//     stride = lane_count * per; records = blocks * stride bytes (12 lanes
//     for BC1/3/4/5, 16 for BC6H/7).
//   Lane phases: 0 header, 1 length-low, 2 length-high, 3 payload; header
//     byte b at width w (w >= 3): group = w - (b >> 6), model = group*16 +
//     (b & 15), reset = b & 0x10, long = b & 0x20 (two-byte length).
//     Short length: left = b + 1, straight to payload; long: left = b,
//     then left = (b << 8 | left) + 257.
//   rANS: LOW = 1<<24 (decode while above, read while below); ROUND_BYTES 8
//     input bytes per schedule round; HISTORY 256 blocks of back-reference;
//     128 static models; model m uses used = m/16+2 buckets with
//     start[b] = prefix of (freq[b] << max(b-1,0)), recip[b] = ceil(2^32 /
//     freq[b]), tail slots read as 1<<16.
//   rANS payload step (phase 3, mirrors Lane::step): x < LOW with a latched
//     byte reads (left -= 1, x = x<<8|b); x > LOW decodes one symbol from
//     slot = x & 0xFFFF (bucket b over start[1..], sym 0/1 direct else
//     2^(b-1) + ((slot-start[b])*recip[b] >> 32), renorm
//     x = (x>>16)*f - c + slot); x == LOW with symbols left holds; left at
//     0 ends the fragment (phase 0, x zeroed when reset). Corrupt input
//     (bucket/symbol/model out of range) is refused, never wrapped.

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "sb/result.h"

namespace sb::blanes {

inline constexpr std::uint32_t kLow = 1u << 24;
inline constexpr std::size_t kRoundBytes = 8;
inline constexpr std::size_t kHistory = 256;
inline constexpr unsigned kModels = 128;
inline constexpr std::uint32_t kTailStart = 1u << 16;

struct LaneLayout {
  std::array<std::uint8_t, 16> widths{};
  std::size_t lane_count = 0;
  unsigned per = 0;  // symbols each lane yields per block
};

[[nodiscard]] std::optional<LaneLayout> lane_layout(std::uint8_t bc);
[[nodiscard]] std::size_t lane_stride(const LaneLayout& l);
[[nodiscard]] ValueOr<std::size_t> record_bytes(std::size_t blocks,
                                                const LaneLayout& l);

struct LaneHeader {
  unsigned group = 0;
  unsigned model = 0;
  bool reset = false;
};

// Header byte at lane width w (w >= 3).
[[nodiscard]] ValueOr<LaneHeader> parse_header(std::uint8_t width,
                                              std::uint8_t b);

// CDF prefix init over n buckets (freq[i] > 0): start/recip per the rule.
struct CdfInit {
  std::vector<std::uint32_t> start;
  std::vector<std::uint64_t> recip;
};

[[nodiscard]] ValueOr<CdfInit> init_cdf(const std::uint32_t* freq,
                                       std::size_t n);

// ---- Lane control (header/length phases 0..2) ----

struct LaneControl {
  unsigned model = 0;
  bool reset = false;
  bool long_len = false;  // two-byte length follows (header 0x20 bit)
  std::uint32_t left = 0;
  unsigned phase = 0;  // 0 header, 1 length-low, 2 length-high, 3 payload
};

// Feed one latched byte through the header/length machine. Phase 0 needs
// the lane width (w >= 3, same rule as parse_header); phase 3 is refused
// (payload bytes go through rans_step, not here).
[[nodiscard]] ValueOr<LaneControl> lane_control_step(LaneControl st,
                                                     std::uint8_t width,
                                                     std::uint8_t b);

// ---- rANS payload step (phase 3) ----

// One model's frequency table plus its init_cdf start/recip rows.
struct RansModel {
  std::vector<std::uint32_t> freq;
  std::vector<std::uint32_t> start;
  std::vector<std::uint64_t> recip;
};

// Build a model from n nonzero bucket frequencies (init_cdf rules).
[[nodiscard]] ValueOr<RansModel> make_rans_model(const std::uint32_t* freq,
                                                 std::size_t n);

struct RansStep {
  std::uint32_t x = 0;     // carried state after the step
  std::uint32_t left = 0;  // symbols still owed (decremented by reads)
  bool decoded = false;    // a symbol was produced this step
  std::uint8_t sym = 0;
  bool fragment_end = false;  // left hit 0: lane returns to phase 0
  bool need_byte = false;     // schedule: fetch a byte for this lane next
};

// One phase-3 step with an optional latched byte. Pure arithmetic over the
// carried (x, left): reads, decodes, holds, and fragment ends per the
// rules above; corrupt input is an Err, and x wraps modulo 2^32.
[[nodiscard]] ValueOr<RansStep> rans_step(std::uint32_t x, std::uint32_t left,
                                          bool reset,
                                          std::optional<std::uint8_t> latch,
                                          const RansModel& m);

}  // namespace sb::blanes
