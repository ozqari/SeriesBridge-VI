// Unit tests: XGameSave layout (facts from XCL gamesave.rs) — encoding,
// device names, dirs, tmp names, quota.

#include <cstdio>
#include <string>

#include "sb/gamesave.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  // Plain names survive; '~' always encodes (tmp-prefix safety).
  CHECK(sb::gamesave::encode_name("save 01.dat") == "save 01.dat");
  CHECK(sb::gamesave::encode_name("a~b") == "a%7Eb");
  CHECK(sb::gamesave::decode_name("a%7Eb") == "a~b");
  CHECK(sb::gamesave::decode_name("%ZZ") == "%ZZ");
  // Device / dots / trailing dot rules.
  {
    const std::string con = sb::gamesave::encode_name("CON");
    CHECK(con != "CON" && con.rfind("%", 0) == 0);
    CHECK(sb::gamesave::decode_name(con) == "CON");
    CHECK(sb::gamesave::encode_name("...") != "...");
    const std::string trail = sb::gamesave::encode_name("blob.");
    CHECK(trail.size() >= 3 && trail.substr(trail.size() - 3) == "%2E");
    CHECK(sb::gamesave::decode_name(trail) == "blob.");
  }
  // Container names 1..256.
  CHECK(sb::gamesave::validate_container_name("c").ok());
  CHECK(!sb::gamesave::validate_container_name("").ok());
  CHECK(!sb::gamesave::validate_container_name(std::string(257, 'x')).ok());
  // Layout: provider / container / blob / display / tmp.
  {
    const std::string prov = sb::gamesave::provider_dir("D:/data", "cfg 1");
    CHECK(prov == "D:/data/gamesave/cfg 1");
    auto cd = sb::gamesave::container_dir(prov, "slot~1");
    CHECK(cd.ok() && cd.value() == prov + "/slot%7E1");
    CHECK(sb::gamesave::blob_path(cd.value(), "a/b") == cd.value() + "/b/a%2Fb");
    CHECK(sb::gamesave::display_path(cd.value()) == cd.value() + "/display");
    const std::string t = sb::gamesave::tmp_for(cd.value() + "/b/x", 7);
    CHECK(t.find("~xcltmp.7.") != std::string::npos);
    CHECK(sb::gamesave::decode_name("slot%7E1") == "slot~1");
  }
  // Quota 256 MiB, clamped at zero.
  CHECK(sb::gamesave::remaining_quota(0) == sb::gamesave::kQuotaBytes);
  CHECK(sb::gamesave::remaining_quota(sb::gamesave::kQuotaBytes + 1) == 0);

  std::printf("test_gamesave: PASS\n");
  return 0;
}
