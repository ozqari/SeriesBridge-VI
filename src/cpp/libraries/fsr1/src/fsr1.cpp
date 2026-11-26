// FSR1 constant setup. Float arithmetic matches the GPU path (AF1 = float);
// validation keeps denominators non-zero and extents in range.
//
// MIT attribution: constant formulas after AMD FidelityFX-FSR ffx_fsr1.h
// (c) 2021 Advanced Micro Devices, Inc. (MIT). Dispatch sizing after the
// FSR sample FSR_Filter.cpp threadGroupWorkRegionDim = 16.

#include "sb/fsr1.h"

#include <cmath>

namespace sb::fsr1 {

namespace {
constexpr std::uint32_t kMaxExtent = 16384;
constexpr float kMaxStops = 8.0f;
}  // namespace

ValueOr<EasuConstants> easu_constants(Extent viewport, Extent input, Extent output) {
  if (viewport.width == 0 || viewport.height == 0 || input.width == 0 || input.height == 0 ||
      output.width == 0 || output.height == 0) {
    return ValueOr<EasuConstants>::Err("extents must be non-zero");
  }
  if (viewport.width > kMaxExtent || viewport.height > kMaxExtent || input.width > kMaxExtent ||
      input.height > kMaxExtent || output.width > kMaxExtent || output.height > kMaxExtent) {
    return ValueOr<EasuConstants>::Err("extent out of range");
  }
  if (viewport.width > input.width || viewport.height > input.height) {
    return ValueOr<EasuConstants>::Err("viewport must fit inside input resource");
  }
  const float vpx = static_cast<float>(viewport.width);
  const float vpy = static_cast<float>(viewport.height);
  const float inx = static_cast<float>(input.width);
  const float iny = static_cast<float>(input.height);
  const float outx = static_cast<float>(output.width);
  const float outy = static_cast<float>(output.height);

  EasuConstants c;
  c.con0[0] = vpx / outx;
  c.con0[1] = vpy / outy;
  c.con0[2] = 0.5f * vpx / outx - 0.5f;
  c.con0[3] = 0.5f * vpy / outy - 0.5f;
  c.con1[0] = 1.0f / inx;
  c.con1[1] = 1.0f / iny;
  c.con1[2] = 1.0f / inx;
  c.con1[3] = -1.0f / iny;
  c.con2[0] = -1.0f / inx;
  c.con2[1] = 2.0f / iny;
  c.con2[2] = 1.0f / inx;
  c.con2[3] = 2.0f / iny;
  c.con3[0] = 0.0f / inx;
  c.con3[1] = 4.0f / iny;
  c.con3[2] = 0.0f;
  c.con3[3] = 0.0f;
  return ValueOr<EasuConstants>::Of(c);
}

ValueOr<RcasConstants> rcas_constants(float sharpness_stops) {
  if (!(sharpness_stops >= 0.0f) || !(sharpness_stops <= kMaxStops)) {
    return ValueOr<RcasConstants>::Err("sharpness stops out of range 0..8");
  }
  const float linear = std::exp2f(-sharpness_stops);
  RcasConstants c;
  c.con[0] = linear;
  c.con[1] = linear;  // packed half2 in the shader; scalar copy here
  c.con[2] = 0.0f;
  c.con[3] = 0.0f;
  return ValueOr<RcasConstants>::Of(c);
}

Status validate_easu_input(const EasuInputDesc& desc) {
  if (!desc.rgb_three_channel) {
    return Status::Fail("EASU needs 3-channel RGB");
  }
  if (!desc.range_zero_one) {
    return Status::Fail("EASU needs channels in [0,1]");
  }
  if (!desc.tonemapped_srgb_or_gamma20) {
    return Status::Fail("EASU expects tonemapped sRGB/gamma-2.0 input");
  }
  if (!desc.no_banding) {
    return Status::Fail("EASU input must not band");
  }
  if (!desc.no_high_amplitude_noise) {
    return Status::Fail("EASU input must not carry high-amplitude noise");
  }
  return Status::Ok();
}

ValueOr<Extent> dispatch_groups(Extent display) {
  if (display.width == 0 || display.height == 0 || display.width > kMaxExtent ||
      display.height > kMaxExtent) {
    return ValueOr<Extent>::Err("display extent out of range");
  }
  const std::uint32_t gx = (display.width + 15u) / 16u;
  const std::uint32_t gy = (display.height + 15u) / 16u;
  return ValueOr<Extent>::Of(Extent{gx, gy});
}

}  // namespace sb::fsr1
