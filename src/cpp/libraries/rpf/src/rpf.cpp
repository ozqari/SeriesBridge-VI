// RPF9 record scanner: header validation + name-stage sniffing.

#include "sb/rpf.h"

namespace sb::rpf {
namespace {

bool is_name_first(std::uint8_t c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
}

bool is_name_char(std::uint8_t c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
         (c >= '0' && c <= '9') || c == '_' || c == ':';
}

std::uint32_t rd32(const std::uint8_t* p) {
  return static_cast<std::uint32_t>(p[0]) |
         (static_cast<std::uint32_t>(p[1]) << 8) |
         (static_cast<std::uint32_t>(p[2]) << 16) |
         (static_cast<std::uint32_t>(p[3]) << 24);
}

}  // namespace

ValueOr<std::vector<Record>> scan(const std::uint8_t* bytes, std::size_t count,
                                  std::size_t from) {
  if (bytes == nullptr && count != 0) {
    return ValueOr<std::vector<Record>>::Err("null input");
  }
  if (from > count) from = count;
  std::vector<Record> out;
  std::size_t i = from;
  while (i < count - (count >= 32 ? 32 : count)) {
    if (count < 32) break;
    const std::size_t len = bytes[i];
    // checked: p = i + len, header_end = p + 18
    if (len > count - i) {
      ++i;
      continue;
    }
    const std::size_t p = i + len;
    if (18 > count - p) {
      ++i;  // header cannot fit here; a later start still might
      continue;
    }
    const std::size_t header_end = p + 18;
    if (len >= 4 && header_end <= count && bytes[p] == 0 &&
        is_name_first(bytes[i + 1])) {
      bool name_ok = true;
      for (std::size_t k = i + 2; k < p; ++k) {
        if (!is_name_char(bytes[k])) {
          name_ok = false;
          break;
        }
      }
      if (name_ok) {
        const std::size_t c1 = rd32(bytes + p + 2);
        const std::size_t c2 = rd32(bytes + p + 10);
        const std::size_t u = rd32(bytes + p + 14);
        const bool sizes_ok = (c1 == c2) && c1 > 0 && c1 < kMaxCSize &&
                              u > 0 && u < kMaxUSize;
        const bool fits =
            sizes_ok && c1 <= count - header_end;
        if (sizes_ok && fits) {
          Record r;
          r.name.assign(reinterpret_cast<const char*>(bytes + i + 1), p - i - 1);
          r.offset = i;
          r.flag = bytes[p + 1];
          r.data = header_end;
          r.csize = c1;
          r.usize = u;
          out.push_back(std::move(r));
          i = header_end + c1;
          continue;
        }
      }
    }
    ++i;
  }
  return ValueOr<std::vector<Record>>::Of(std::move(out));
}

std::optional<std::string> name_stage(const std::string& name) {
  const auto pos = name.rfind(':');
  const std::string base =
      (pos == std::string::npos) ? name : name.substr(pos + 1);
  if (base.size() < 2) return std::nullopt;
  char a = base[0], b = base[1];
  if (a >= 'a' && a <= 'z') a = static_cast<char>(a - 'a' + 'A');
  if (b >= 'a' && b <= 'z') b = static_cast<char>(b - 'a' + 'A');
  const std::string up{a, b};
  for (const char* s : {"PS", "VS", "MS", "GS", "CS", "HS", "DS", "AS"}) {
    if (up == s) return std::string(s);
  }
  return std::nullopt;
}

// ---- Raw-deflate subset (stored + fixed Huffman, RFC 1951 §3.2) ----

namespace {

// Length/distance base + extra-bit tables (RFC 1951 §3.2.5).
constexpr unsigned kLenBase[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11, 13,
                                   15, 17, 19, 23, 27, 31, 35, 43, 51, 59,
                                   67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr unsigned kLenExt[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2,
                                  2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
constexpr unsigned kDistBase[30] = {
    1,    2,    3,    4,    5,    7,    9,    13,    17,    25,
    33,   49,   65,   97,   129,  193,  257,  385,  513,   769,
    1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
constexpr unsigned kDistExt[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5,
                                   6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11,
                                   12, 12, 13, 13};

// LSB-first bit reader over a bounded range; latches bad_ on overrun.
struct BitReader {
  const std::uint8_t* pos = nullptr;
  const std::uint8_t* end = nullptr;
  std::uint32_t bits = 0;
  int have = 0;
  bool bad = false;

  bool get_bit(unsigned* out) {
    if (have == 0) {
      if (pos == end) {
        bad = true;
        return false;
      }
      bits = *pos++;
      have = 8;
    }
    *out = bits & 1u;
    bits >>= 1;
    --have;
    return true;
  }

  bool get_bits(unsigned n, unsigned* out) {
    unsigned v = 0;
    for (unsigned k = 0; k < n; ++k) {
      unsigned b = 0;
      if (!get_bit(&b)) return false;
      v |= b << k;
    }
    *out = v;
    return true;
  }

  void align_to_byte() {
    bits = 0;
    have = 0;
  }
};

// Binary prefix tree for one Huffman alphabet. Nodes live in a vector;
// child links are -1 when absent, sym is -1 for interior nodes.
struct PrefixTree {
  struct Node {
    int child[2] = {-1, -1};
    int sym = -1;
  };
  std::vector<Node> nodes{Node{}};
  bool bad = false;

  void insert(int sym, unsigned code, unsigned len) {
    int at = 0;
    for (unsigned k = len; k > 0; --k) {
      const int b = static_cast<int>((code >> (k - 1)) & 1u);
      if (nodes[static_cast<std::size_t>(at)].child[b] < 0) {
        nodes[static_cast<std::size_t>(at)].child[b] =
            static_cast<int>(nodes.size());
        nodes.push_back(Node{});
      }
      at = nodes[static_cast<std::size_t>(at)].child[b];
    }
    nodes[static_cast<std::size_t>(at)].sym = sym;
  }

  // Canonical assignment (RFC 1951 §3.2.2): counts per length, then
  // code = (code + bl_count[len-1]) << 1 per length; codes are consumed
  // with the first wire bit as the most significant.
  void build(const unsigned* lengths, std::size_t count, unsigned max_len) {
    std::vector<unsigned> bl(static_cast<std::size_t>(max_len) + 1, 0);
    for (std::size_t s = 0; s < count; ++s) {
      if (lengths[s] > max_len) {
        bad = true;
        return;
      }
      if (lengths[s] != 0) bl[lengths[s]]++;
    }
    std::vector<unsigned> next(static_cast<std::size_t>(max_len) + 1, 0);
    unsigned code = 0;
    for (unsigned len = 1; len <= max_len; ++len) {
      code = (code + bl[len - 1]) << 1;
      next[len] = code;
    }
    for (std::size_t s = 0; s < count; ++s) {
      if (lengths[s] != 0) insert(static_cast<int>(s), next[lengths[s]]++,
                                  lengths[s]);
    }
  }

  bool decode(BitReader* r, int* sym) {
    int at = 0;
    for (;;) {
      unsigned b = 0;
      if (!r->get_bit(&b)) return false;
      at = nodes[static_cast<std::size_t>(at)].child[static_cast<int>(b)];
      if (at < 0) return false;
      const int s = nodes[static_cast<std::size_t>(at)].sym;
      if (s >= 0) {
        *sym = s;
        return true;
      }
    }
  }
};

void build_fixed(PrefixTree* lit, PrefixTree* dist) {
  unsigned ll[288];
  for (int s = 0; s < 288; ++s) {
    ll[s] = s < 144 ? 8u : (s < 256 ? 9u : (s < 280 ? 7u : 8u));
  }
  lit->build(ll, 288, 9);
  unsigned dd[32];
  for (int s = 0; s < 32; ++s) dd[s] = 5;
  dist->build(dd, 32, 5);
}

}  // namespace

ValueOr<std::vector<std::uint8_t>> inflate_nodynamic(
    const std::uint8_t* bytes, std::size_t count, const Record& r) {
  if (bytes == nullptr && count != 0) {
    return ValueOr<std::vector<std::uint8_t>>::Err("null input");
  }
  if (r.usize == 0 || r.usize > kMaxUSize) {
    return ValueOr<std::vector<std::uint8_t>>::Err("usize out of range");
  }
  if (r.csize > count || r.data > count - r.csize) {
    return ValueOr<std::vector<std::uint8_t>>::Err(
        "record range out of bounds");
  }
  PrefixTree lit, dist;
  build_fixed(&lit, &dist);
  if (lit.bad || dist.bad) {
    return ValueOr<std::vector<std::uint8_t>>::Err("fixed tables invalid");
  }
  BitReader br{bytes + r.data, bytes + r.data + r.csize, 0, 0, false};
  std::vector<std::uint8_t> out;
  for (;;) {
    unsigned bfinal = 0, btype = 0;
    if (!br.get_bit(&bfinal) || !br.get_bits(2, &btype)) {
      return ValueOr<std::vector<std::uint8_t>>::Err("truncated block header");
    }
    if (btype == 0) {
      br.align_to_byte();
      // LEN/NLEN header needs 4 bytes past the current position.
      const std::size_t avail =
          static_cast<std::size_t>(br.end - br.pos);
      if (avail < 4) {
        return ValueOr<std::vector<std::uint8_t>>::Err(
            "truncated stored header");
      }
      const unsigned len =
          static_cast<unsigned>(br.pos[0]) |
          (static_cast<unsigned>(br.pos[1]) << 8);
      const unsigned nlen =
          static_cast<unsigned>(br.pos[2]) |
          (static_cast<unsigned>(br.pos[3]) << 8);
      br.pos += 4;
      if (((len + nlen) & 0xFFFFu) != 0xFFFFu) {
        return ValueOr<std::vector<std::uint8_t>>::Err(
            "invalid stored LEN complement");
      }
      if (len > static_cast<std::size_t>(br.end - br.pos)) {
        return ValueOr<std::vector<std::uint8_t>>::Err("truncated stored data");
      }
      for (unsigned k = 0; k < len; ++k) {
        if (out.size() >= r.usize) {
          return ValueOr<std::vector<std::uint8_t>>::Err("output exceeds usize");
        }
        out.push_back(*br.pos++);
      }
    } else if (btype == 1) {
      for (;;) {
        int sym = -1;
        if (!lit.decode(&br, &sym)) {
          return ValueOr<std::vector<std::uint8_t>>::Err(
              "invalid fixed literal/length code");
        }
        if (sym < 256) {
          if (out.size() >= r.usize) {
            return ValueOr<std::vector<std::uint8_t>>::Err(
                "output exceeds usize");
          }
          out.push_back(static_cast<std::uint8_t>(sym));
        } else if (sym == 256) {
          break;
        } else {
          const unsigned li = static_cast<unsigned>(sym - 257);
          unsigned len = kLenBase[li];
          if (kLenExt[li] != 0) {
            unsigned extra = 0;
            if (!br.get_bits(kLenExt[li], &extra)) {
              return ValueOr<std::vector<std::uint8_t>>::Err(
                  "truncated length extra bits");
            }
            len += extra;
          }
          int dsym = -1;
          if (!dist.decode(&br, &dsym) || dsym < 0 || dsym > 29) {
            return ValueOr<std::vector<std::uint8_t>>::Err(
                "invalid fixed distance code");
          }
          const unsigned di = static_cast<unsigned>(dsym);
          unsigned off = kDistBase[di];
          if (kDistExt[di] != 0) {
            unsigned extra = 0;
            if (!br.get_bits(kDistExt[di], &extra)) {
              return ValueOr<std::vector<std::uint8_t>>::Err(
                  "truncated distance extra bits");
            }
            off += extra;
          }
          if (off < 1 || off > out.size()) {
            return ValueOr<std::vector<std::uint8_t>>::Err(
                "match distance before start");
          }
          for (unsigned k = 0; k < len; ++k) {
            if (out.size() >= r.usize) {
              return ValueOr<std::vector<std::uint8_t>>::Err(
                  "output exceeds usize");
            }
            out.push_back(out[out.size() - off]);  // overlap-safe copy
          }
        }
      }
    } else if (btype == 2) {
      return ValueOr<std::vector<std::uint8_t>>::Err(
          "dynamic Huffman block refused (full decoder future)");
    } else {
      return ValueOr<std::vector<std::uint8_t>>::Err("reserved BTYPE 3");
    }
    if (bfinal != 0) {
      if (out.size() != r.usize) {
        return ValueOr<std::vector<std::uint8_t>>::Err("size mismatch");
      }
      return ValueOr<std::vector<std::uint8_t>>::Of(std::move(out));
    }
    // else: next block; every block consumes input, so this terminates.
  }
}

}  // namespace sb::rpf
