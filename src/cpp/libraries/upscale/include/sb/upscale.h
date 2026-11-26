#pragma once
// Upscaling policy: FSR1 preset math + FSR2/3 temporal-input checklist.
//
// Sources (fetched to scratch/refs/):
//   amd-fsr.html           -> FSR1 quality modes: Ultra Quality 1.3x/dim
//                             (1.69x area, 77%), Quality 1.5x (2.25x, 67%),
//                             Balanced 1.7x (2.89x, 59%), Performance 2.0x
//                             (4x area, 50%); arbitrary 1x..4x area scaling
//                             for dynamic resolution (DRS).
//   amd-fsr-upscaler.html  -> FSR3 upscaler integration topics: input color +
//                             depth + motion vectors + reactive mask +
//                             transparency/composition mask + exposure +
//                             camera jitter + jump cuts + mipmap bias + frame
//                             time delta + HDR. This checklist tracks which of
//                             those the frame provides; it performs no
//                             upscaling itself (GPU work lands with D3D12).

#include <cstdint>
#include <string>
#include <vector>

#include "sb/result.h"

namespace sb::upscale {

enum class FsrPreset {
  UltraQuality,  // 1.30x per dimension
  Quality,       // 1.50x
  Balanced,      // 1.70x
  Performance,   // 2.00x
};

[[nodiscard]] const char* to_string(FsrPreset preset);

// Exact preset factors from the AMD FSR page.
[[nodiscard]] double per_dim_scale(FsrPreset preset);
[[nodiscard]] double area_scale(FsrPreset preset);
[[nodiscard]] double screen_fraction(FsrPreset preset);  // 0.77 / 0.67 / ...

struct Extent {
  std::uint32_t width = 0;
  std::uint32_t height = 0;
};

// Render (input) extent for a given display (output) extent + preset.
// Rounds up so the upscale ratio is never below the preset.
[[nodiscard]] ValueOr<Extent> input_for_output(Extent output, FsrPreset preset);

// Display extent for a given render extent (inverse; rounds to nearest).
[[nodiscard]] ValueOr<Extent> output_for_input(Extent input, FsrPreset preset);

// DRS operating point: arbitrary area scale in [1, 4]. Rejected outside.
[[nodiscard]] Status validate_drs_area(double area_scale);

// Temporal upscaler inputs (FSR2/3-style). Required every frame: color,
// depth, motion vectors, exposure, camera jitter, frame-time delta.
// Recommended: reactive + transparency/composition masks, mipmap bias.
// HDR frames must be tone-map-ready before UI composite.
struct TemporalInputs {
  bool color = false;
  bool depth = false;
  bool motion_vectors = false;
  bool exposure = false;
  bool reactive_mask = false;
  bool transparency_mask = false;
  bool jitter_applied = false;
  bool mipmap_bias_applied = false;
  bool frame_time_delta = false;
  bool hdr_prepared = false;
};

// Empty when the frame may be submitted; otherwise the missing items.
[[nodiscard]] std::vector<std::string> validate_temporal(const TemporalInputs& in);

}  // namespace sb::upscale
