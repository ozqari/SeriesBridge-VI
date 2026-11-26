// Unit tests: import router + call log. Seed table is fixed; routing rules
// (exact > module default > unsupported; case-insensitive) are verified.

#include <cstdio>
#include <string>

#include "sb/router.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  using sb::hle::Action;
  auto r = sb::hle::Router::with_xcl_observed_table();

  // Exact hits from the observed table.
  CHECK(r.route("kernelx.dll", "VirtualAlloc") == Action::Stub);
  CHECK(r.route("KERNELX.DLL", "virtualalloc") == Action::Stub);  // case-insensitive
  CHECK(r.route("d3d12_xs.dll", "PresentX") == Action::Stub);
  CHECK(r.route("d3d12_xs.dll", "GetResourceAllocationInfo") == Action::Stub);
  // Game-owned modules run natively (module defaults).
  CHECK(r.route("bink2w64.dll", "BinkOpen") == Action::Hle);
  CHECK(r.route("xboxbvhbuilder.dll", "Anything") == Action::Hle);
  CHECK(r.route("amd_fidelityfx_upscaler_xbox.dll", "F") == Action::Hle);
  // Unknown names fail loudly.
  CHECK(r.route("kernelx.dll", "NoSuchApi") == Action::Unsupported);
  CHECK(r.route("unknown.dll", "Foo") == Action::Unsupported);
  CHECK(r.route("", "") == Action::Unsupported);

  // Notes carry provenance.
  const std::string* note = nullptr;
  CHECK(r.route("d3d12_xs.dll", "PresentX", &note) == Action::Stub);
  CHECK(note && !note->empty());

  // Custom table: exact beats module default; "*" catch-all works.
  sb::hle::Router custom;
  custom.add({"game.dll", "", Action::Hle, "all game code native"});
  custom.add({"game.dll", "Evil", Action::Stub, "blocked entry"});
  custom.add({"*", "", Action::Unsupported, "default deny"});
  CHECK(custom.route("game.dll", "Run") == Action::Hle);
  CHECK(custom.route("game.dll", "evil") == Action::Stub);
  CHECK(custom.route("other.dll", "Run") == Action::Unsupported);

  // Call log counts per (module, function, action).
  sb::hle::CallLog log;
  log.record("d3d12_xs.dll", "PresentX", Action::Stub);
  log.record("D3D12_XS.DLL", "presentx", Action::Stub);
  log.record("kernelx.dll", "VirtualAlloc", Action::Stub);
  CHECK(log.total() == 3);
  CHECK(log.entries().size() == 2);
  CHECK(log.entries()[0].hits == 2);

  std::printf("test_router: PASS\n");
  return 0;
}
