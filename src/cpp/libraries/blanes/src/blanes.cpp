// BCPack lane geometry: layouts, header parse, CDF init math.

#include "sb/blanes.h"

#include <limits>

namespace sb::blanes {

std::optional<LaneLayout> lane_layout(std::uint8_t bc) {
  LaneLayout l;
  auto fill = [&](std::initializer_list<std::uint8_t> ws, unsigned per) {
    std::size_t k = 0;
    for (auto w : ws) l.widths[k++] = w;
    l.lane_count = k;
    l.per = per;
  };
  switch (bc) {
    case 1:
      fill({7, 7, 4, 5, 4, 4, 5, 4, 7, 7, 7, 7}, 1);
      return l;
    case 3:
      fill({3, 3, 7, 5, 5, 5, 5, 4, 5, 4, 7, 7}, 2);
      return l;
    case 4:
      fill({7, 7, 7, 7, 5, 5, 5, 5, 5, 5, 5, 5}, 1);
      return l;
    case 5:
      fill({3, 3, 7, 7, 5, 5, 5, 5, 5, 5, 5, 5}, 2);
      return l;
    case 6:
      fill({3, 3, 7, 7, 7, 4, 4, 4, 5, 5, 5, 7, 7, 7, 7, 4}, 2);
      return l;
    case 7:
      fill({3, 3, 7, 7, 7, 7, 7, 6, 6, 4, 5, 7, 7, 7, 7, 4}, 2);
      return l;
    default:
      return std::nullopt;
  }
}

std::size_t lane_stride(const LaneLayout& l) {
  return l.lane_count * l.per;
}

ValueOr<std::size_t> record_bytes(std::size_t blocks,
                                  const LaneLayout& l) {
  const std::size_t stride = lane_stride(l);
  if (blocks != 0 && stride > std::numeric_limits<std::size_t>::max() / blocks) {
    return ValueOr<std::size_t>::Err("record bytes overflow");
  }
  return ValueOr<std::size_t>::Of(blocks * stride);
}

ValueOr<LaneHeader> parse_header(std::uint8_t width, std::uint8_t b) {
  if (width < 3) {
    return ValueOr<LaneHeader>::Err("lane width under 3");
  }
  const unsigned group = static_cast<unsigned>(width) - (b >> 6);
  LaneHeader h;
  h.group = group;
  h.model = group * 16 + (b & 15);
  h.reset = (b & 0x10) != 0;
  return ValueOr<LaneHeader>::Of(h);
}

ValueOr<CdfInit> init_cdf(const std::uint32_t* freq, std::size_t n) {
  if (freq == nullptr || n == 0) {
    return ValueOr<CdfInit>::Err("need at least one bucket");
  }
  CdfInit out;
  out.start.reserve(n);
  out.recip.reserve(n);
  std::uint64_t at = 0;
  for (std::size_t b = 0; b < n; ++b) {
    if (freq[b] == 0) {
      return ValueOr<CdfInit>::Err("bucket frequency must be nonzero");
    }
    out.start.push_back(static_cast<std::uint32_t>(at));
    // recip = ceil(2^32 / freq).
    const std::uint64_t q =
        (0x1'0000'0000ull + freq[b] - 1) / freq[b];
    out.recip.push_back(q);
    const unsigned shift = b >= 1 ? static_cast<unsigned>(b - 1) : 0;
    if (shift >= 64 ||
        (static_cast<std::uint64_t>(freq[b]) << shift) >
            (std::numeric_limits<std::uint64_t>::max() - at)) {
      return ValueOr<CdfInit>::Err("cdf prefix overflows");
    }
    at += static_cast<std::uint64_t>(freq[b]) << shift;
    if (at > 0xFFFFFFFFull) {
      return ValueOr<CdfInit>::Err("cdf prefix overflows");
    }
  }
  return ValueOr<CdfInit>::Of(std::move(out));
}

ValueOr<LaneControl> lane_control_step(LaneControl st, std::uint8_t width,
                                       std::uint8_t b) {
  if (st.phase == 0) {
    if (width < 3) {
      return ValueOr<LaneControl>::Err("lane width under 3");
    }
    // Header: top two bits shrink the alphabet; 0x10 resets the state at
    // the fragment end, 0x20 selects the two-byte length.
    const unsigned group =
        static_cast<unsigned>(width) - (static_cast<unsigned>(b) >> 6);
    st.model = group * 16 + (b & 15);
    st.reset = (b & 0x10) != 0;
    st.long_len = (b & 0x20) != 0;
    st.left = 0;
    st.phase = 1;
    return ValueOr<LaneControl>::Of(st);
  }
  if (st.phase == 1) {
    if (st.long_len) {
      st.left = b;
      st.phase = 2;
    } else {
      st.left = static_cast<std::uint32_t>(b) + 1;
      st.phase = 3;
    }
    return ValueOr<LaneControl>::Of(st);
  }
  if (st.phase == 2) {
    st.left =
        (static_cast<std::uint32_t>(b) << 8 | st.left) + 257;
    st.phase = 3;
    return ValueOr<LaneControl>::Of(st);
  }
  return ValueOr<LaneControl>::Err("already in payload phase");
}

ValueOr<RansModel> make_rans_model(const std::uint32_t* freq, std::size_t n) {
  auto cdf = init_cdf(freq, n);
  if (!cdf.ok()) {
    return ValueOr<RansModel>::Err(cdf.status().message());
  }
  RansModel m;
  m.freq.assign(freq, freq + n);
  m.start = std::move(cdf.value().start);
  m.recip = std::move(cdf.value().recip);
  return ValueOr<RansModel>::Of(std::move(m));
}

namespace {

unsigned bit_length(unsigned v) {
  unsigned k = 0;
  while (v != 0) {
    ++k;
    v >>= 1;
  }
  return k;
}

}  // namespace

ValueOr<RansStep> rans_step(std::uint32_t x, std::uint32_t left, bool reset,
                            std::optional<std::uint8_t> latch,
                            const RansModel& m) {
  if (m.freq.empty() || m.freq.size() != m.start.size() ||
      m.freq.size() != m.recip.size()) {
    return ValueOr<RansStep>::Err("rans model mismatch");
  }
  const bool took = x < kLow && latch.has_value();
  if (took) {
    // A byte read in the fragment-end step below does not reach the state;
    // here the read lands: one symbol owed less, state shifted in.
    --left;  // wraps like wrapping_sub; the hold/end rules read it next
    x = (x << 8) | latch.value();
  }
  // The latch is held only when it was provided and not consumed above.
  const bool held = latch.has_value() && !took;
  if (x > kLow) {
    const std::uint32_t slot = x & 0xFFFFu;
    // The bucket: starts are ascending; count start[1..] at or under slot.
    std::size_t b = 0;
    for (std::size_t i = 1; i < m.start.size(); ++i) {
      if (m.start[i] <= slot) ++b;
    }
    unsigned sym = 0;
    if (b < 2) {
      sym = static_cast<unsigned>(b);
    } else {
      // Buckets 0 and 1 hold one symbol each; elsewhere the reciprocal
      // divides exactly. b >= 9 cannot fit a u8 symbol: refuse corrupt
      // input instead of wrapping it.
      if (b > 8) {
        return ValueOr<RansStep>::Err("rans bucket out of range");
      }
      const std::uint64_t off =
          (static_cast<std::uint64_t>(slot - m.start[b]) * m.recip[b]) >> 32;
      const std::uint64_t s = (1ull << (b - 1)) + off;
      if (s > 0xFFull) {
        return ValueOr<RansStep>::Err("rans symbol out of range");
      }
      sym = static_cast<unsigned>(s);
    }
    // Slot 0 is never used: symbol 0 owns 1 .. freq[0] - 1.
    std::uint32_t f = 0, c = 0;
    if (sym == 0) {
      if (m.freq[0] == 0) {
        return ValueOr<RansStep>::Err("rans bucket zero frequency");
      }
      f = m.freq[0] - 1;
      c = 1;
    } else {
      const unsigned k = bit_length(sym);
      if (k >= m.freq.size()) {
        return ValueOr<RansStep>::Err("rans model too small");
      }
      f = m.freq[k];
      c = ((sym - (1u << (k - 1))) * f + m.start[k]) & 0xFFFFu;
    }
    RansStep s;
    s.x = (x >> 16) * f - c + slot;  // unsigned wraps modulo 2^32
    s.left = left;
    s.decoded = true;
    s.sym = static_cast<std::uint8_t>(sym);
    s.need_byte = left != 0 && !held;
    return ValueOr<RansStep>::Of(s);
  }
  if (left != 0) {
    // At exactly LOW the lane neither reads nor decodes again.
    RansStep s;
    s.x = x;
    s.left = left;
    s.need_byte = !held;
    return ValueOr<RansStep>::Of(s);
  }
  // The fragment ends; the carried state resets only on the reset flag.
  RansStep s;
  s.x = reset ? 0 : x;
  s.left = 0;
  s.fragment_end = true;
  s.need_byte = !held;
  return ValueOr<RansStep>::Of(s);
}

}  // namespace sb::blanes
