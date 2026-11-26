# Web prototype notes (Perchance M1 shell)

This generator page is the **M1 launcher shell mock + synthetic test harness** for SeriesBridge.
It is not the native C++/Qt launcher and not the compatibility runtime.

What it does (all local, read-only, synthetic):
- Home: session status, browser-visible hardware, roadmap.
- Game Library: folder/file listing (names+sizes), checked in-memory PE header parse (MZ/PE magic, machine, section count, embedded `*.dll` strings). Rejects malformed input; never executes it.
- Graphics: render-resolution vs output-resolution separation demo on 2D canvas (e.g. 1280×720 scene → 1920×1080 present, letterboxed, desktop mode unchanged).
- Memory: lazy guest-page simulator (commit/alias/reset, discrete vs UMA backing, transfer accounting, map viz).
- Shaders: synthetic container → IR → HLSL → SHA-256 cache-key pipeline with bounded async workers, progress, cancel.
- Compatibility: synthetic API inventory (implemented/partial/stubbed/unsupported/not observed).
- Logs & Diagnostics: session log + redacted JSON export (names only). No telemetry sent.
- Docs: previews `src/*.md`.

What it does NOT do:
- No title loading, no RDNA2 decode, no DXC, no D3D12, no DRM/package handling.
- Never claims a game works. Strings in a binary are hints, not API proof.

## Fetched upstream references (2026-11-26, in scratch/refs/)

All outbound links from the three docs were fetched (22 files). Findings applied:
- `xcl-README.md` — live XCL status is far ahead of our docs' snapshot: Minecraft Preview + Unicorn
  Overlord playable; Fortnite/XDefiant work within their server limits; one newer retail title ~60%
  (menu 30 fps, world ~5 fps on RTX 5090, minimap/mesh refused). Stack: Rust, GPL-2.0-only,
  D3D12 SM 6.6 + mesh shaders required, DXC 1.8+, Agility SDK on Win10. Compatibility tab now
  mirrors these subsystem states labeled "Upstream".
- `xcl-HANDOFF.md` (195 KB) — bring-up measurements: 28.7 GB commit → sparse windows + lazy
  commit → 16–17 GB; tiled reserved VRAM with aliasing; format remaps; Zen-2-only instruction
  emulation; `XCL_NETWORK=0` discipline; memory-window `switch` doubling DXC+driver time.
  Memory tab now cites classify/budget/stream + the commit figures as upstream measurements.
- `xcl-SECURITY.md` — only `main` supported, private Discord reports, "not a sandbox", no game
  files in reports. Launcher already follows the same rules (local-only, redacted export).
- MS D3D12/DXGI docs — flip-model only, fixed buffer set, ResizeBuffers discipline, windowed-first
  fullscreen with fallible SetFullscreenState, fence-capped frames in flight, atomic
  viewport/scissor state, QueryVideoMemoryInfo reservation-as-hint, over-budget freezes.
  Graphics + Memory tabs now state these as native rules.
- AMD FSR upscaler doc — Quality 1.5× / Balanced 1.7× / Performance 2.0× / Ultra 3.0× presets;
  temporal path needs motion vectors, depth, exposure, reactivity, jitter, history, mipmap bias.
  Graphics tab states bilinear-fallback-first for this reason.
- Note: `raw.githubusercontent.com` is blocked by the fetch proxy; the
  `github.com/<repo>/raw/<branch>/<path>` form works for GitHub-hosted files.


Native work (per `Xbox_Series_to_Windows_Development_Plan.md`) starts with the C++20/CMake
workspace, `SECURITY.md`, versioned IPC, then M2 synthetic PE/memory/shader units.
