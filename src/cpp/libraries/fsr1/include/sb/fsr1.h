#pragma once
// FSR1 EASU/RCAS constant setup (CPU-side, portable).
//
// Ported math from AMD FidelityFX-FSR `ffx_fsr1.h` (MIT, (c) AMD 2021):
//   FsrEasuCon  -> 4x uint4 constants from (inputViewport, inputSize, outputSize)
//   FsrRcasCon  -> sharpness stops -> linear via exp2(-stops)
// Dispatch sizing from the FSR sample `FSR_Filter.cpp` (MIT, (c) AMD 2021):
//   thread-group work region 16x16, dispatch = ceil(display/16).
// Fetched code copies live at scratch/code/fsr1/ffx-fsr/ffx_fsr1.h and
// scratch/code/fsr1/sample/src/DX12/FSR_Filter.cpp.
//
// This library only builds the constants; it compiles no shaders and runs
// no GPU work. See THIRD_PARTY / README for the MIT attribution.

#include <cstdint>

#include "sb/result.h"

namespace sb::fsr1 {

struct Extent {
  std::uint32_t width = 0;
  std::uint32_t height = 0;
};

struct EasuConstants {
  float con0[4] = {};
  float con1[4] = {};
  float con2[4] = {};
  float con3[4] = {};
};

struct RcasConstants {
  float con[4] = {};
};

// All extents must be 1..16384; viewport must fit inside the input resource.
[[nodiscard]] ValueOr<EasuConstants> easu_constants(Extent input_viewport, Extent input_size,
                                                    Extent output_size);

// sharpness_stops: 0 = maximum sharpness; N stops halves it N times.
// Range 0..8 (generous; the sample exposes a small slider).
[[nodiscard]] ValueOr<RcasConstants> rcas_constants(float sharpness_stops);

// EASU input requirements from ffx_fsr1.h header docs: 3-channel RGB in
// [0,1], sRGB/gamma-2.0 after tonemapping, no banding, no high-amplitude
// noise, 32bpp formats preferred, applied after tonemap before film grain/UI.
struct EasuInputDesc {
  bool rgb_three_channel = false;
  bool range_zero_one = false;
  bool tonemapped_srgb_or_gamma20 = false;
  bool no_banding = false;
  bool no_high_amplitude_noise = false;
};

[[nodiscard]] Status validate_easu_input(const EasuInputDesc& desc);

// Work-region dispatch count for a display extent (one thread group covers
// 16x16 output pixels in the sample).
[[nodiscard]] ValueOr<Extent> dispatch_groups(Extent display);

}  // namespace sb::fsr1
