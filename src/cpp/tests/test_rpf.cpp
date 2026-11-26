// Unit tests: RPF9 record scan + name-stage sniffing (synthetic pack).

#include <cstdio>
#include <vector>

#include "sb/rpf.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

namespace {

// Record bytes per the observed layout (payload is opaque to scan()).
std::vector<std::uint8_t> make_record(const std::string& name,
                                      const std::vector<std::uint8_t>& payload,
                                      std::uint8_t flag = 50) {
  std::vector<std::uint8_t> v;
  v.push_back(static_cast<std::uint8_t>(name.size() + 1));
  v.insert(v.end(), name.begin(), name.end());
  v.push_back(0);
  v.push_back(flag);
  auto u32 = [&](std::uint32_t x) {
    for (int k = 0; k < 4; ++k)
      v.push_back(static_cast<std::uint8_t>((x >> (8 * k)) & 0xFF));
  };
  u32(static_cast<std::uint32_t>(payload.size()));
  u32(0xddce7);
  u32(static_cast<std::uint32_t>(payload.size()));
  u32(64);  // synthetic usize
  v.insert(v.end(), payload.begin(), payload.end());
  return v;
}

}  // namespace

int main() {
  // Records between noise; scan resumes after each payload.
  std::vector<std::uint8_t> pack = {'9', 'F', 'P', 'R'};
  pack.resize(0x40, 0xAA);
  auto a = make_record("PS_Test_1234abcd_Wrapped", {1, 2, 3, 4});
  pack.insert(pack.end(), a.begin(), a.end());
  pack.insert(pack.end(), {0x13, 0x37, 0, 1, 2, 3});
  auto b = make_record("VS_Other", {'D', 'X', 'B', 'C'});
  pack.insert(pack.end(), b.begin(), b.end());
  pack.insert(pack.end(), 40, 0);
  {
    auto recs = sb::rpf::scan(pack.data(), pack.size(), 0x40);
    CHECK(recs.ok() && recs.value().size() == 2);
    CHECK(recs.value()[0].name == "PS_Test_1234abcd_Wrapped");
    CHECK(recs.value()[0].flag == 50);
    CHECK(recs.value()[0].csize == 4 && recs.value()[0].usize == 64);
    CHECK(recs.value()[0].data + 4 <= pack.size());
    CHECK(sb::rpf::name_stage(recs.value()[0].name).value_or("") == "PS");
    CHECK(sb::rpf::name_stage(recs.value()[1].name).value_or("") == "VS");
    CHECK(sb::rpf::name_stage("ptfx_x").has_value() == false);
  }
  // Effect-qualified name whose ':' byte equals the tail length: one whole
  // record (alias suffix skipped by resuming after the payload).
  {
    const std::string tail = "CS_Trap" + std::string(42, 'a') + "_Wrapped";
    CHECK(tail.size() + 1 == static_cast<std::size_t>(':'));
    const std::string qualified = "Autofocus:" + tail;
    std::vector<std::uint8_t> p2 = {'9', 'F', 'P', 'R'};
    p2.resize(0x40, 0xAA);
    auto r = make_record(qualified, {'Q'});
    p2.insert(p2.end(), r.begin(), r.end());
    auto r2 = make_record("alphaResolve:CS_Denoise_2871f2e9_Wrapped", {'R'});
    p2.insert(p2.end(), r2.begin(), r2.end());
    p2.insert(p2.end(), 40, 0);
    auto recs = sb::rpf::scan(p2.data(), p2.size(), 0x40);
    CHECK(recs.ok() && recs.value().size() == 2);
    CHECK(recs.value()[0].name == qualified);
    CHECK(sb::rpf::name_stage(recs.value()[0].name).value_or("") == "CS");
    CHECK(sb::rpf::name_stage(recs.value()[1].name).value_or("") == "CS");
  }
  // Rejections: c1 != c2, empty input, truncation.
  {
    std::vector<std::uint8_t> bad;
    bad.push_back(5);
    bad.insert(bad.end(), {'P', 'S', '_', 'x'});
    bad.push_back(0);
    bad.push_back(1);
    auto u32 = [&](std::uint32_t x) {
      for (int k = 0; k < 4; ++k)
        bad.push_back(static_cast<std::uint8_t>((x >> (8 * k)) & 0xFF));
    };
    u32(4);
    u32(0);
    u32(9);
    u32(8);  // c1 != c2
    bad.insert(bad.end(), {1, 2, 3, 4});
    bad.insert(bad.end(), 40, 0);
    auto recs = sb::rpf::scan(bad.data(), bad.size(), 0);
    CHECK(recs.ok() && recs.value().empty());
    auto empty = sb::rpf::scan(nullptr, 0, 0);
    CHECK(empty.ok() && empty.value().empty());
    // from past the end clamps to empty.
    auto past = sb::rpf::scan(pack.data(), pack.size(), pack.size() + 99);
    CHECK(past.ok() && past.value().empty());
  }
  // inflate_nodynamic: stored + fixed Huffman; dynamic refused.
  {
    auto rec = [](std::size_t csize, std::size_t usize) {
      sb::rpf::Record r;
      r.name = "PS_Synthetic";
      r.offset = 0;
      r.flag = 0;
      r.data = 0;
      r.csize = csize;
      r.usize = usize;
      return r;
    };
    // Stored block "ABC" (hand-derived: 0x01, LEN/NLEN, literals).
    const std::vector<std::uint8_t> stored = {0x01, 0x03, 0x00,
                                              0xFC, 0xFF, 65, 66, 67};
    {
      auto v = sb::rpf::inflate_nodynamic(stored.data(), stored.size(),
                                          rec(stored.size(), 3));
      CHECK(v.ok() &&
            v.value() == std::vector<std::uint8_t>({65, 66, 67}));
    }
    // Fixed-Huffman "A" (hand-derived: header + 8-bit code 0x71 + EOB).
    const std::vector<std::uint8_t> fix_a = {0x73, 0x04, 0x00};
    {
      auto v = sb::rpf::inflate_nodynamic(fix_a.data(), fix_a.size(),
                                          rec(fix_a.size(), 1));
      CHECK(v.ok() && v.value() == std::vector<std::uint8_t>({65}));
    }
    // Fixed "AAAA": literal + len-3/dist-1 match + EOB (hand-derived).
    const std::vector<std::uint8_t> fix_aaaa = {0x73, 0x04, 0x02, 0x00};
    {
      auto v = sb::rpf::inflate_nodynamic(fix_aaaa.data(), fix_aaaa.size(),
                                          rec(fix_aaaa.size(), 4));
      CHECK(v.ok() &&
            v.value() == std::vector<std::uint8_t>({65, 65, 65, 65}));
    }
    // Two stored blocks ("Hi", then "!").
    const std::vector<std::uint8_t> two = {0x00, 0x02, 0x00, 0xFD, 0xFF, 72,
                                           105, 0x01, 0x01, 0x00, 0xFE, 0xFF,
                                           33};
    {
      auto v = sb::rpf::inflate_nodynamic(two.data(), two.size(),
                                          rec(two.size(), 3));
      CHECK(v.ok() &&
            v.value() == std::vector<std::uint8_t>({72, 105, 33}));
    }
    // Longer fixed-Huffman stream (51-byte hello payload, encoder-made).
    const std::vector<std::uint8_t> fix_hw = {203, 72,  205, 201, 201, 87,
                                              40,  207, 47,  202, 73,  209,
                                              81,  32,  138, 163, 8,   0};
    {
      auto v = sb::rpf::inflate_nodynamic(fix_hw.data(), fix_hw.size(),
                                          rec(fix_hw.size(), 51));
      const std::string want =
          "hello world, hello world, hello world, hello world!";
      CHECK(v.ok() && v.value().size() == want.size());
      for (std::size_t k = 0; k < want.size(); ++k) {
        CHECK(v.value()[k] == static_cast<std::uint8_t>(want[k]));
      }
    }
    // Refusals and corruptions.
    const std::vector<std::uint8_t> dyn = {0x05};  // BFINAL=1, BTYPE=10
    CHECK(!sb::rpf::inflate_nodynamic(dyn.data(), dyn.size(),
                                      rec(dyn.size(), 1))
               .ok());
    const std::vector<std::uint8_t> res = {0x07};  // BFINAL=1, BTYPE=11
    CHECK(!sb::rpf::inflate_nodynamic(res.data(), res.size(),
                                      rec(res.size(), 1))
               .ok());
    const std::vector<std::uint8_t> trunc_hdr = {0x01, 0x03, 0x00};
    CHECK(!sb::rpf::inflate_nodynamic(trunc_hdr.data(), trunc_hdr.size(),
                                      rec(trunc_hdr.size(), 3))
               .ok());
    const std::vector<std::uint8_t> bad_nlen = {0x01, 0x01, 0x00,
                                                0x00, 0x00, 65};
    CHECK(!sb::rpf::inflate_nodynamic(bad_nlen.data(), bad_nlen.size(),
                                      rec(bad_nlen.size(), 1))
               .ok());
    const std::vector<std::uint8_t> trunc_data = {0x01, 0x05, 0x00,
                                                  0xFA, 0xFF, 65};
    CHECK(!sb::rpf::inflate_nodynamic(trunc_data.data(), trunc_data.size(),
                                      rec(trunc_data.size(), 5))
               .ok());
    CHECK(!sb::rpf::inflate_nodynamic(stored.data(), stored.size(),
                                      rec(stored.size(), 2))
               .ok());  // output exceeds usize
    CHECK(!sb::rpf::inflate_nodynamic(stored.data(), stored.size(),
                                      rec(stored.size(), 4))
               .ok());  // size mismatch (short)
    CHECK(!sb::rpf::inflate_nodynamic(stored.data(), stored.size(),
                                      rec(stored.size(), 0))
               .ok());  // usize 0
    CHECK(!sb::rpf::inflate_nodynamic(stored.data(), stored.size(),
                                      rec(stored.size(), sb::rpf::kMaxUSize + 1))
               .ok());
    {
      auto r = rec(stored.size() + 1, 3);  // range past the end
      CHECK(!sb::rpf::inflate_nodynamic(stored.data(), stored.size(), r).ok());
    }
    CHECK(!sb::rpf::inflate_nodynamic(nullptr, 0, rec(0, 1)).ok());
  }
  // scan -> inflate integration: stored payload with a matching usize.
  {
    std::vector<std::uint8_t> pk = {'9', 'F', 'P', 'R'};
    pk.resize(0x40, 0xAA);
    const std::vector<std::uint8_t> payload = {0x01, 0x03, 0x00,
                                               0xFC, 0xFF, 65, 66, 67};
    auto r = make_record("PS_StoredBlob", payload);
    // make_record stamps usize=64; patch it to the real stored size (3).
    const std::size_t uoff = r.size() - payload.size() - 4;
    r[uoff] = 3;
    r[uoff + 1] = 0;
    r[uoff + 2] = 0;
    r[uoff + 3] = 0;
    pk.insert(pk.end(), r.begin(), r.end());
    pk.insert(pk.end(), 40, 0);
    auto recs = sb::rpf::scan(pk.data(), pk.size(), 0x40);
    CHECK(recs.ok() && recs.value().size() == 1);
    auto v = sb::rpf::inflate_nodynamic(pk.data(), pk.size(), recs.value()[0]);
    CHECK(v.ok() && v.value() == std::vector<std::uint8_t>({65, 66, 67}));
  }
  std::printf("test_rpf: PASS\n");
  return 0;
}
