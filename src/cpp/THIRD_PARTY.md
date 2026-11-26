# Third-party components (MIT, BSD-style attribution)

This scaffold reimplements observed algorithms from fetched research code
(see `scratch/`), but two libraries embed small amounts of third-party
DATA or MATH under permissive licenses. Both are used under their MIT
terms with copyright preserved here and in the using file's header.

## AMD FidelityFX Super Resolution 1 (MIT, Copyright (c) AMD 2021)

- Used by: `src/cpp/libraries/fsr1/` (`sb_fsr1`: EASU/RCAS constant math,
  dispatch sizing).
- Source: `FidelityFX-FSR` repo (`ffx_fsr1.h`, `FSR_Filter.cpp` sample),
  fetched to `scratch/repos/FidelityFX-FSR-master.zip`.
- License: MIT. Only constant-setup math was ported (no shaders); the
  using header carries the AMD copyright line.

## AMD addrlib GFX10 swizzle patterns (MIT, Copyright (C) 2007-2026 Advanced Micro Devices, Inc.)

- Used by: `src/cpp/libraries/swizzle/src/swizzle_tables.cpp`
  (`sb_swizzle`: 2D patterns for SW_MODE 5/9/10, all elem sizes).
- Source: Mesa `src/amd/addrlib/src/gfx10/gfx10SwizzlePattern.h`, via XCL
  `scripts/gen_tiling.py` -> `tiling_tables.rs` (fetched to
  `scratch/code/xcl/`). The generated XCL file keeps the AMD copyright +
  MIT note; the subset here is used under the same MIT terms.
- License: MIT. Lookup math (row selection, block growth, table folding)
  is an independent implementation of the observed algorithm, not a copy.

## What is NOT embedded

- XCL (`xcl-main`, GPL-2.0-only) and AnyPS5 (`AnyPS5-main`, GPL-2.0-only):
  algorithms reimplemented from observed facts only; no GPL code pasted.
- XMA tables (LGPL, FFmpeg origin) and VIctory rANS tables (GPL-3.0):
  descriptor/shape facts only, coefficient data deliberately not copied.
