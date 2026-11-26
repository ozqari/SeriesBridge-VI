// Unit tests: FSR preset math (from the fetched AMD FSR page) + DRS range
// + temporal-input checklist (from the FSR upscaler integration topics).

#include <cmath>
#include <cstdio>

#include "sb/upscale.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  using sb::upscale::FsrPreset;

  // Documented per-dimension factors.
  CHECK(std::fabs(sb::upscale::per_dim_scale(FsrPreset::UltraQuality) - 1.3) < 1e-9);
  CHECK(std::fabs(sb::upscale::per_dim_scale(FsrPreset::Quality) - 1.5) < 1e-9);
  CHECK(std::fabs(sb::upscale::per_dim_scale(FsrPreset::Balanced) - 1.7) < 1e-9);
  CHECK(std::fabs(sb::upscale::per_dim_scale(FsrPreset::Performance) - 2.0) < 1e-9);
  CHECK(std::fabs(sb::upscale::area_scale(FsrPreset::Performance) - 4.0) < 1e-9);
  CHECK(std::fabs(sb::upscale::screen_fraction(FsrPreset::UltraQuality) - 0.77) < 1e-9);

  // 4K Quality input ~= 2560x1440 ceil (3840/1.5, 2160/1.5).
  {
    auto in = sb::upscale::input_for_output({3840, 2160}, FsrPreset::Quality);
    CHECK(in.ok() && in.value().width == 2560 && in.value().height == 1440);
  }
  // 1080p Performance input = 960x540.
  {
    auto in = sb::upscale::input_for_output({1920, 1080}, FsrPreset::Performance);
    CHECK(in.ok() && in.value().width == 960 && in.value().height == 540);
  }
  // Round trip: input -> output recovers the display extent.
  {
    auto out = sb::upscale::output_for_input({1280, 720}, FsrPreset::Quality);
    CHECK(out.ok() && out.value().width == 1920 && out.value().height == 1080);
  }
  // Zero / huge extents rejected.
  {
    CHECK(!sb::upscale::input_for_output({0, 720}, FsrPreset::Quality).ok());
    CHECK(!sb::upscale::output_for_input({20000, 720}, FsrPreset::Quality).ok());
  }
  // DRS area scale is 1x..4x.
  {
    CHECK(sb::upscale::validate_drs_area(1.0).ok());
    CHECK(sb::upscale::validate_drs_area(2.5).ok());
    CHECK(sb::upscale::validate_drs_area(4.0).ok());
    CHECK(!sb::upscale::validate_drs_area(0.99).ok());
    CHECK(!sb::upscale::validate_drs_area(4.01).ok());
  }
  // Temporal checklist: full set passes required items.
  {
    sb::upscale::TemporalInputs full{true, true, true, true, true,
                                     true, true, true, true, true};
    CHECK(sb::upscale::validate_temporal(full).empty());
    sb::upscale::TemporalInputs bare;
    auto missing = sb::upscale::validate_temporal(bare);
    bool saw_color = false, saw_mv = false;
    for (const auto& m : missing) {
      if (m == "color") {
        saw_color = true;
      }
      if (m == "motion_vectors") {
        saw_mv = true;
      }
    }
    CHECK(saw_color && saw_mv && missing.size() >= 6);
  }

  std::printf("test_upscale: PASS\n");
  return 0;
}
