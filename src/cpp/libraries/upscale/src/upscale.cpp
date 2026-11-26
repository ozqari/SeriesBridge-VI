// FSR preset math + temporal-input checklist. Integer extents, doubles only
// for the small documented scale factors; extents are range-checked.

#include "sb/upscale.h"

#include <cmath>

namespace sb::upscale {

namespace {
constexpr std::uint32_t kMaxExtent = 16384;
}

const char* to_string(FsrPreset preset) {
  switch (preset) {
    case FsrPreset::UltraQuality:
      return "ultra_quality";
    case FsrPreset::Quality:
      return "quality";
    case FsrPreset::Balanced:
      return "balanced";
    case FsrPreset::Performance:
      return "performance";
  }
  return "unknown";
}

double per_dim_scale(FsrPreset preset) {
  switch (preset) {
    case FsrPreset::UltraQuality:
      return 1.3;
    case FsrPreset::Quality:
      return 1.5;
    case FsrPreset::Balanced:
      return 1.7;
    case FsrPreset::Performance:
      return 2.0;
  }
  return 1.0;
}

double area_scale(FsrPreset preset) {
  switch (preset) {
    case FsrPreset::UltraQuality:
      return 1.69;
    case FsrPreset::Quality:
      return 2.25;
    case FsrPreset::Balanced:
      return 2.89;
    case FsrPreset::Performance:
      return 4.0;
  }
  return 1.0;
}

double screen_fraction(FsrPreset preset) {
  switch (preset) {
    case FsrPreset::UltraQuality:
      return 0.77;
    case FsrPreset::Quality:
      return 0.67;
    case FsrPreset::Balanced:
      return 0.59;
    case FsrPreset::Performance:
      return 0.50;
  }
  return 1.0;
}

ValueOr<Extent> input_for_output(Extent output, FsrPreset preset) {
  if (output.width == 0 || output.height == 0 || output.width > kMaxExtent ||
      output.height > kMaxExtent) {
    return ValueOr<Extent>::Err("output extent out of range");
  }
  const double s = per_dim_scale(preset);
  const auto w = static_cast<std::uint32_t>(std::ceil(output.width / s));
  const auto h = static_cast<std::uint32_t>(std::ceil(output.height / s));
  if (w == 0 || h == 0) {
    return ValueOr<Extent>::Err("input extent underflow");
  }
  return ValueOr<Extent>::Of(Extent{w, h});
}

ValueOr<Extent> output_for_input(Extent input, FsrPreset preset) {
  if (input.width == 0 || input.height == 0 || input.width > kMaxExtent ||
      input.height > kMaxExtent) {
    return ValueOr<Extent>::Err("input extent out of range");
  }
  const double s = per_dim_scale(preset);
  const double w = std::round(input.width * s);
  const double h = std::round(input.height * s);
  if (w < 1 || h < 1 || w > kMaxExtent || h > kMaxExtent) {
    return ValueOr<Extent>::Err("output extent out of range");
  }
  return ValueOr<Extent>::Of(
      Extent{static_cast<std::uint32_t>(w), static_cast<std::uint32_t>(h)});
}

Status validate_drs_area(double area_scale) {
  if (!(area_scale >= 1.0) || !(area_scale <= 4.0)) {
    return Status::Fail("DRS area scale must be 1x..4x");
  }
  return Status::Ok();
}

std::vector<std::string> validate_temporal(const TemporalInputs& in) {
  std::vector<std::string> missing;
  if (!in.color) {
    missing.emplace_back("color");
  }
  if (!in.depth) {
    missing.emplace_back("depth");
  }
  if (!in.motion_vectors) {
    missing.emplace_back("motion_vectors");
  }
  if (!in.exposure) {
    missing.emplace_back("exposure");
  }
  if (!in.jitter_applied) {
    missing.emplace_back("camera_jitter");
  }
  if (!in.frame_time_delta) {
    missing.emplace_back("frame_time_delta");
  }
  // Recommended (warn-level): still reported so the caller can decide.
  if (!in.reactive_mask) {
    missing.emplace_back("reactive_mask?");
  }
  if (!in.transparency_mask) {
    missing.emplace_back("transparency_mask?");
  }
  if (!in.mipmap_bias_applied) {
    missing.emplace_back("mipmap_bias?");
  }
  if (!in.hdr_prepared) {
    missing.emplace_back("hdr?");
  }
  return missing;
}

}  // namespace sb::upscale
