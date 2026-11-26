// Unit tests: FSR1 EASU/RCAS constants (ported from AMD ffx_fsr1.h, MIT)
// + dispatch sizing (from the FSR sample FSR_Filter.cpp).

#include <cmath>
#include <cstdio>

#include "sb/fsr1.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  // 720p viewport in a 720p resource upscaled to 1080p.
  {
    auto c = sb::fsr1::easu_constants({1280, 720}, {1280, 720}, {1920, 1080});
    CHECK(c.ok());
    const auto& k = c.value();
    CHECK(std::fabs(k.con0[0] - 1280.0f / 1920.0f) < 1e-6f);
    CHECK(std::fabs(k.con0[1] - 720.0f / 1080.0f) < 1e-6f);
    CHECK(std::fabs(k.con0[2] - (0.5f * 1280.0f / 1920.0f - 0.5f)) < 1e-6f);
    CHECK(std::fabs(k.con1[0] - 1.0f / 1280.0f) < 1e-9f);
    CHECK(std::fabs(k.con1[3] + 1.0f / 720.0f) < 1e-9f);
    CHECK(std::fabs(k.con3[1] - 4.0f / 720.0f) < 1e-9f);
    CHECK(k.con3[2] == 0.0f && k.con3[3] == 0.0f);
  }
  // Viewport larger than the resource is rejected.
  CHECK(!sb::fsr1::easu_constants({1920, 1080}, {1280, 720}, {1920, 1080}).ok());
  CHECK(!sb::fsr1::easu_constants({0, 720}, {1280, 720}, {1920, 1080}).ok());

  // RCAS: 0 stops = 1.0, 1 stop = 0.5, 2 stops = 0.25.
  {
    auto r0 = sb::fsr1::rcas_constants(0.0f);
    auto r1 = sb::fsr1::rcas_constants(1.0f);
    auto r2 = sb::fsr1::rcas_constants(2.0f);
    CHECK(r0.ok() && std::fabs(r0.value().con[0] - 1.0f) < 1e-6f);
    CHECK(r1.ok() && std::fabs(r1.value().con[0] - 0.5f) < 1e-6f);
    CHECK(r2.ok() && std::fabs(r2.value().con[0] - 0.25f) < 1e-6f);
    CHECK(!sb::fsr1::rcas_constants(-0.5f).ok());
    CHECK(!sb::fsr1::rcas_constants(9.0f).ok());
  }
  // EASU input checklist.
  {
    sb::fsr1::EasuInputDesc good{true, true, true, true, true};
    CHECK(sb::fsr1::validate_easu_input(good).ok());
    sb::fsr1::EasuInputDesc bad{true, true, false, true, true};
    CHECK(!sb::fsr1::validate_easu_input(bad).ok());
  }
  // Dispatch: 1920x1080 -> 120x68 groups of 16x16.
  {
    auto d = sb::fsr1::dispatch_groups({1920, 1080});
    CHECK(d.ok() && d.value().width == 120 && d.value().height == 68);
    CHECK(!sb::fsr1::dispatch_groups({0, 1080}).ok());
  }

  std::printf("test_fsr1: PASS\n");
  return 0;
}
