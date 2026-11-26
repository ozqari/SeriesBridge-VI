// Unit tests: DXC policy (from XCL dxc.rs + HANDOFF) — version parse,
// release detection, outdated flag, candidate order, -O0 threshold, key.

#include <cstdio>
#include <string>

#include "sb/dxc.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  // Version parse.
  {
    auto v = sb::dxc::parse_version("1.9.2602.17");
    CHECK(v.ok() && v.value()[0] == 1 && v.value()[1] == 9 && v.value()[2] == 2602 &&
          v.value()[3] == 17);
    CHECK(!sb::dxc::parse_version("1.9.x").ok());
    CHECK(!sb::dxc::parse_version("1.9.2602.17.5").ok());
  }
  // Release detection: 1.x is DXC, 10.x is a Windows build number.
  {
    CHECK(sb::dxc::is_dxc_release({1, 7, 2308, 16}));
    CHECK(!sb::dxc::is_dxc_release({10, 0, 26100, 0}));
  }
  // Outdated: recommended is 1.8 (DXC 1.7 DXIL 2-2.7x size, slower drivers).
  {
    sb::dxc::Version old{1, 7, 2308, 16};
    auto lv = sb::dxc::library_version(&old, 0, 0);
    CHECK(lv.has && sb::dxc::outdated(lv));
    sb::dxc::Version cur{1, 9, 2602, 17};
    CHECK(!sb::dxc::outdated(sb::dxc::library_version(&cur, 0, 0)));
    CHECK(!sb::dxc::outdated(sb::dxc::library_version(nullptr, 0, 0)));  // unknown
  }
  // Candidates: release folders first.
  {
    auto order = sb::dxc::order_candidates({{"sdk-26100", false}, {"dxc-1.9", true}});
    CHECK(order.size() == 2 && order[0] == "dxc-1.9");
  }
  // -O0 above 256 KiB (optimizer superlinear; driver optimizes anyway).
  {
    auto small = sb::dxc::compile_args("cs_6_6", 1024);
    auto big = sb::dxc::compile_args("cs_6_6", 300u * 1024u);
    CHECK(!small.optimize_none && big.optimize_none && big.profile == "cs_6_6");
  }
  // Cache key stable + sensitive to each field.
  {
    const std::string a = sb::dxc::cache_key("src", "t1", "1.9", "cs_6_6");
    const std::string b = sb::dxc::cache_key("src", "t1", "1.9", "cs_6_6");
    const std::string c = sb::dxc::cache_key("src", "t2", "1.9", "cs_6_6");
    CHECK(a == b && a.size() == 16 && a != c);
  }

  std::printf("test_dxc: PASS\n");
  return 0;
}
