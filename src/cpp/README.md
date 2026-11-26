# SeriesBridge native workspace (M1 scaffold)

**Status: early scaffold — launcher/runtime shells, checked parsers, and unit tests only.
No title compatibility. No game code is executed.**

This is the C++20 starting point described in `src/README.md` and
`src/Xbox_Series_to_Windows_Development_Plan.md` (milestones M1–M2).
The web launcher mock lives in `index.html` + `src/app.js`; this tree is the
native code that the plan actually targets.

## Layout

```text
src/cpp/
├── CMakeLists.txt / CMakePresets.json
├── github/
│   ├── README.md                # workflow install/design/signing notes
│   └── workflows/
│       └── release.yml          # automatic release (installs to .github/workflows/)
├── tools/
│   ├── install_github_workflows.ps1/.sh  # github/workflows -> .github/workflows
│   ├── pe_inspect/    # `pe_inspect <file>` read-only report
│   └── shader_scan/   # batch synthetic-shader preparation into a cache
```
├── libraries/
│   ├── common/        # Status/ValueOr, bounds-checked SpanReader, logger
│   ├── ipc/           # versioned local message framing + Win32 pipe transport
│   ├── pe_loader/     # checked read-only PE parser (no execution)
│   ├── guest_memory/  # lazy guest page/alias model with accounting
│   ├── shader_pipe/   # synthetic container -> IR -> HLSL -> cache key
│   ├── shader_cache/  # content-addressed store, atomic writes
│   ├── config/        # JSON subset parser/writer + versioned settings
│   ├── storage/       # title overlay FS (GAME/G/D read-only, S:/T:, COW)
│   ├── hle/           # data-driven import router + stub-hit log
│   ├── console_format/# structural Xbox XDAT/XBCHv3/FSSMv0x101 walk
│   ├── budget/        # residency pressure policy (budget/hysteresis)
│   ├── dxgi/          # DXGI budget mirror + reservation validation
│   ├── present/       # flip-model swapchain validation + frame pacer
│   ├── report/        # XCL-shaped report.json builder
│   ├── upscale/       # FSR preset math + temporal checklist
│   ├── fsr1/          # FSR1 EASU/RCAS constants + dispatch (MIT, AMD)
│   ├── rdna/          # RDNA program scan (s_endpgm, literal, console ops)
│   ├── texdesc/       # GFX10 T# decode + format classes
│   ├── uma/           # UMA aperture window model
│   ├── dxc/           # DXC toolchain policy (-O0 rule, cache key)
│   ├── dxbc/          # DXBC container parse + classification
│   ├── gamesave/      # XGameSave path layout (offline)
│   ├── tiling/        # tiling geometry foundation
│   ├── phys/          # title physical pages in UMA
│   ├── stubdb/        # stub DB facts (defaults + ordinals)
│   ├── swizzle/       # GF(2) swizzle evaluator + std 2D patterns 5/9/10
│   ├── rpf/           # RPF9 record scan + stage sniff
│   ├── presentx/      # PresentX plane parse + UV + gate
│   ├── emit/          # recomp semantic facts (noops/literals/VOPC)
│   ├── bcpack/        # BCPack mode table + validation
│   ├── dstorage/      # DirectStorage request/queue shapes
│   ├── frame/         # frame-clock math (intervals/deadlines)
│   ├── fence/         # fence completion-check logic
│   ├── regs/          # SGPR-set math (mask liveness)
│   ├── bdd/           # bounded BDD core (lane conditions)
│   ├── xma/           # XMA table-descriptor facts (no data)
│   ├── upper/         # upper-lane value algebra (wave64 in 32 lanes)
│   ├── blanes/        # BCPack lane geometry + CDF init
│   ├── title/         # MicrosoftGame.config resolution (read-only)
│   └── gui_core/      # portable GUI model (8 tabs/panels/filters/docs)
├── apps/
│   ├── launcher/      # library refs, read-only scan, profiles, supervision
│   ├── runtime/       # inspect / mem-smoke / vfs-smoke / JSON report shell
│   └── gui/           # Qt6 shell (SERIESBRIDGE_WITH_QT=ON only)
└── tests/             # portable CTest suites (no external deps)
```

Qt 6 GUI, DXC, and D3D12 backend are **not** in this scaffold
(`SERIESBRIDGE_WITH_QT` is reserved for the future GUI target).

## Native tree (src/cpp, added 2026-11-26, extended round 9)

~192-file C++20/CMake scaffold, M1–M9 slice: `sb_common` (Status/ValueOr,
SpanReader, Logger), `sb_ipc` (versioned framing + checksums + Win32 named-pipe
transport), `sb_pe` (checked PE parser), `sb_guest` (lazy page/alias model),
`sb_shader_pipe` (synthetic SBSC container → IR → HLSL → key),
`sb_shader_cache` (atomic content-addressed store), `sb_config` (strict JSON +
versioned settings), `sb_storage` (overlay FS), `sb_hle` (router + stub log),
`sb_console` (XDAT/XBCH/FSSM walk), `sb_budget` (pressure policy),
`sb_dxgi` (DXGI budget mirror + reservation validation + fake sampler),
`sb_present` (flip-model validation + frame pacer + fullscreen machine),
`sb_report` (XCL-shaped report.json builder + reportx aggregation rules),
`sb_upscale` (FSR preset math + temporal checklist), `sb_fsr1` (EASU/RCAS
constants + dispatch, MIT), `sb_rdna` (program split, literal rule, console
opcodes, stage names), `sb_texdesc` (T# decode + format classes + shape
checks), `sb_uma` (aperture windows, no-straddle), `sb_dxc` (version policy,
-O0 rule, cache key), `sb_dxbc` (DXBC parse + classification),
`sb_gamesave` (offline save layout), `sb_tiling` (geometry foundation),
`sb_phys` (physical pages), `sb_stubdb` (DB facts), `sb_swizzle` (GF(2)
offset evaluator + standard 2D patterns 5/9/10), `sb_rpf` (RPF9 scan), `sb_presentx` (PresentX planes),
`sb_emit` (recomp semantic facts), `sb_bcpack` (BCPack front door),
`sb_dstorage` (request/queue shapes), `sb_frame` (clock math),
`sb_fence` (completion checks), `sb_regs` (SGPR sets), `sb_bdd` (BDD core),
`sb_xma` (XMA descriptors, no data), `sb_upper` (upper-lane algebra),
`sb_blanes` (BCPack lanes), `sb_title` (config resolution),
`sb_gui_core` (GUI model: graphics/memory/shader/compat panels, log
filter, docs bundle),
`sb_launcher` / `sb_runtime` shells, `pe_inspect` + `shader_scan` tools,
`sb_gui` Qt6 shell (SERIESBRIDGE_WITH_QT=ON only), and
41 CTest suites built from in-code synthetic fixtures (no game files, no
external test framework). Build:
`cmake -S src/cpp -B build/debug -G Ninja` + `cmake --build` + `ctest`.
Not yet compiled here — first build happens on a Windows 11 + MSVC machine.

## Build (Windows 11, MSVC)

```powershell
cmake -S src/cpp -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug --config Debug
ctest --test-dir build/debug --output-on-failure
```

Release: same with `build/release` + `Release`.

## Release workflow (automatic)

Push a semver tag (e.g. `v0.2.0`) and GitHub builds, tests, packages, and
publishes the Windows x64 Release automatically. Manual `workflow_dispatch`
runs stage the same artifacts without publishing (dry run).

- Workflow source (Perchance `src/` cannot hold `.github/` dot-paths):
  `src/cpp/github/workflows/release.yml` + design/signing notes in
  `src/cpp/github/README.md`.
- Install into a git checkout before pushing tags:
  `pwsh src/cpp/tools/install_github_workflows.ps1`
  (or `sh src/cpp/tools/install_github_workflows.sh`; handles both
  repo-root layouts). This writes `.github/workflows/release.yml` and
  `.gitignore` (from `gitignore.txt`) — review with `git status`.
- Jobs have separate permissions (build `contents: read` + `actions: write`;
  publish `contents: write` + `actions: read`), third-party actions are
  pinned by SHA, there is no `pull_request` trigger, and the publish job
  only hash-verifies (`sha256sum -c`) — it never executes artifacts.
- Artifacts per release: `SeriesBridge-<ver>-windows-x64.zip` (Release
  exes, Qt GUI excluded) + `sbom.spdx.json` + `SHA256SUMS.txt` +
  `version.txt` + generated notes. `0.*` releases are marked pre-release.
- Binaries are currently UNSIGNED; verify with `SHA256SUMS.txt` against
  the tag/commit. Signing plan and reproduce commands are in
  `src/cpp/github/README.md` and each release's notes.

## What is implemented vs planned

| Area | Scaffold state |
|---|---|
| PE inspection (headers, sections, imports) | implemented, fuzz-ready, tested |
| Guest page/alias model + accounting | implemented, tested (no GPU backing yet) |
| IPC message framing + validation | implemented, tested; Win32 pipes implemented, guarded by `_WIN32` |
| Shader container/IR/HLSL/key pipeline | synthetic format only (`SBSC`), tested |
| Shader disk cache (atomic, validated) | implemented, tested (stores HLSL; DXIL needs DXC) |
| JSON + versioned config (validate/migrate) | implemented, tested; launcher `profile` + runtime revalidation |
| Overlay FS (copy-up, whiteouts, S:/T:) | implemented, tested incl. traversal attacks; `vfs-check` / `--vfs-smoke` |
| Import router + stub-hit log | data-driven, tested; seed table = XCL-doc-observed names only |
| Xbox XDAT/XBCHv3/FSSMv0x101 structural walk | header/inventory/hash only, tested on synthetic fixtures; UNVERIFIED vs real captures |
| Residency pressure policy | pure logic, tested; DXGI sampler seam in `sb_dxgi` |
| DXGI budget mirror + reservation rules | portable struct/validation/fake sampler, tested; real IDXGIAdapter3 lands with D3D12 |
| Flip-model swapchain + present + pacer | validation/state-machine only, tested; no rendering |
| Session report (XCL shape) | `sb_report` builder (called_stubs, hw stages, mnemonics), runtime uses it |
| FSR preset math + temporal checklist | preset factors from AMD FSR page + DRS 1x..4x + FSR3 input topics, tested; no GPU code |
| FSR1 EASU/RCAS constants + dispatch | ported constant math from ffx_fsr1.h (MIT) + sample dispatch, tested; no GPU work |
| RDNA program scan (split/literal/ops) | s_endpgm split, VALU literal rule, console opcodes, stage names, wave32 flag + plausible-program 9/10 gate (find_programs); tested |
| GFX10 T# decode + format classes | bit-fact decode, IMG_FORMAT subset, DST_SEL mapping, shape checks; tested |
| UMA aperture windows | 4/8/16 windows, 4 GiB alignment, MAX_SIZE caps, index/offset, no-straddle; tested |
| DXC toolchain policy | version parse/order, 1.8 recommended, -O0 over 256 KiB, cache key; tested |
| DXBC container parse + classify | DXBC table, KNOWN_PARTS, NOBC/XDAT heuristic, ELF, s_endpgm scan; tested |
| XGameSave offline layout | enc/dec, device/trailing rules, provider/container/blob/display/tmp, 256 MiB quota; tested |
| Tiling geometry foundation | block sizes, micro-block growth, linear pitch/offsets, base_xor, pipe group, thick-3D extents (1 KiB micro block), 3D support set, IMG_FORMAT elements; XOR tables future; tested |
| Title physical pages in UMA | 64 KiB pages, contiguity (scattered refused), UMA map address; tested |
| Stub DB facts | module E_NOTIMPL defaults, GameInput/XAudio2/d3d12_x ordinals, GDK function defaults; tested |
| GF(2) swizzle evaluator | table/high/layout math, offsets, detile/tile; standard 2D masks 5/9/10 (MIT AMD data) + Layout::new-equivalent builder, retail-oracle tested; other modes caller-supplied |
| RPF9 record scan | 9FPR layout, len/name/csize/usize checks, alias-skip, stage sniff; stored + fixed-Huffman inflate (dynamic refused, usize must match); dynamic/full decode needs a deflate decoder; tested |
| PresentX planes + fallback guess | stride 0x48, max 8, count/list/rect words, UV fallback, off-gate, S_OK + RTV/list maps, rt0 lookup, backbuffer_like (Texture2D >=640x360, single-slice/MSAA/format) + swap_format families, reverse-order candidate + 500 ms rate gate (live D3D12 present itself stays backend); guest deref via sb_guest; tested |
| Recomp semantic facts | 26 NOOPS, scalar/literal maps + full scalar_text/reg_range/scalar_int/register_scale/branch_target/literal-type facts (rdna2 scalar_operand shapes) + SGPR range rule (sgpr_uses) + MIMG DMASK counts + image-store SRSRC cap 16 + SDWA/DPP source + modifier suffix text + compare-code + DPP control/suffix + label/hex + SMEM-null rule + VALU variant/SRC0 gating + 9-bit VGPR-or-scalar dispatch + literal-dword rule (VALU hidden-source) + mnemonic suffix + MIMG VADDR/VDATA widths + SMEM/MUBUF offset suffixes + LITERAL/variant-SRC0/VSRC1/imm-hex/SMEM-omission dispatch remainder + far-jump half/target/sequence (resolve_far_jumps) + padded-hex unknown-dword fallback (rdna2 decode/operand_text/mimg_text/disassemble formatting); full emission future; tested |
| BCPack front door | mode block sizes, whole-block validation, kind strings; rANS lanes future; tested |
| DirectStorage shapes | options bitfields, request/queue-desc parse, BC names, refusal counters, priority validation (memory queues pri 2); tested |
| Frame-clock math | override parse, effective interval, 60/30/20/15 + 120 Hz rules, deadlines; thread itself future; tested |
| Fence checks | sentinel/removal-first, fast path, resample rule, message shapes; D3D12 wait future; tested |
| SGPR-set math | range/code maps, VCC/M0/EXEC, lane-read + keep rules; liveness pass future; tested |
| BDD core | intern/apply/implies/disjoint/exists, STEP/MAX budgets, slots; reach fixpoint future; tested |
| XMA descriptors | table counts/MAXBITS, -60 scale rule, band map over caller edges; LGPL tables NOT copied; tested |
| Upper-lane algebra | Word/Hi rules, operand maps, per-lane ALU, DPP lanes, entry/set, read labels; wave fixpoint future; tested |
| BCPack lanes | per-format lane widths, header parse, CDF start/recip math, header/length control machine, rANS payload step (read/decode/hold/end, corrupt refused); schedule future; tested |
| Title resolution | BOM/comment/XML-attr/unescape/display-name/sanitize/pick rules; FS walk in shell; tested |
| GUI model | 8 tabs; graphics presets/validation, DISPLAY (window/output/refresh/vsync/upscaler/aspect/UI-scale/revert-fallback per Resolution doc sections 9/14, symbolic auto/native resolution, honest later-milestone dynamic flag) + requested-vs-effective line + per-title graphics/display profiles + reset-to-defaults + versioned config snapshot (settings/graphics/display/profiles text, schema v1, unknown-key/malformed-line/duplicate tolerance, strict revalidation, replace-wholesale import, unknown-title skips), memory snapshot/validation + budget-pressure + UMA-layout + DXGI-feed (worst-pool combine + one-line summary, UMA/discrete) mirrors, blob analysis (dxbc/rdna mirrors, kind+bytes rows) + scan-worker shader-discovery rule + live-stream retotal + demo-key prepare (one-shot + chunked step/pause/resume + measured labeled/total fraction) + per-kind/cached/bytes job summary, retotal scans, stub-record import, dll-name sniff, frame lines (sb_frame effective/valid mirrors) + dstorage queue spec/line + line validation + Compat issue list from scan defaults, settings validation + library title labels, log filter, 6-page docs, identity setter, extended diag (gfx+display); tested |
| Qt6 shell | 8 real tabs over the model (validated settings/diag + Save/Load config dialogs for the versioned snapshot with info/warn/error logging and full tab refresh on load, cancellable two-pass worker scan with files/bytes title labels + live-streamed shader rows + kind/bytes table + per-kind summary + config+exe pick + Router-routed dll hints, graphics/memory (UMA/discrete feed spins + summary)/compat (structured queue-spec editor + validated lines + issue label) forms with derived pressure via the feed seam + UMA check + derived frame/dstorage lines + DISPLAY section (window-mode/window/output/aspect/upscaler/vsync/refresh/revert/fallback/UI-scale/dynamic widgets + issues/notes/effective line) + per-title profile save/clear for the selected title + reset-to-defaults, real blob import + unlabeled synthetic queue, chunked timer-driven prepare (8 rows/30 ms) with measured bar + pause/resume, filtered logs, docs); guarded build |
| Report aggregation | source labels + system collapse, stub filter, calls sort, hex, 3 notes; tested |
| Launcher/runtime shells, report.json | shells only; JSON report; runtime never executes guest code |
| D3D12 backend, DXC, RDNA2 decoder, Qt GUI | planned (M3–M5), absent here |

## Rules (from AGENTS.md)

- Game folders are **read-only**; reports/caches go to `seriesbridge_data/` or `--out`.
- Title inputs are untrusted: every offset/length/count is validated before use.
- Never commit game files, keys, firmware, SDK material, or crash dumps.
- See `SECURITY.md` in this directory for the disclosure route.
