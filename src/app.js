// SeriesBridge web prototype — M1 launcher shell + synthetic vertical slice.
// All parsing/analysis here is read-only and local. No game files are uploaded.
// Synthetic fixtures only; nothing here proves title compatibility.

const $ = (s, r = document) => r.querySelector(s);
const $$ = (s, r = document) => [...r.querySelectorAll(s)];

const state = {
  tab: "home",
  status: "not started",
  files: [],          // {name, size}
  peReport: null,
  hw: {},
  display: { mode: "borderless", renderW: 1280, renderH: 720, outputW: 1920, outputH: 1080, aspect: "preserve", upscaler: "bilinear", vsync: true },
  mem: { pageSize: 4096, committed: [], aliases: [], host: "discrete", transferBytes: 0, fenceWaits: 0 },
  shaders: { queue: [], done: 0, failed: 0, skipped: 0, cancelled: false, running: false, cacheHits: 0 },
  logs: [],
};

function log(tag, msg) {
  const t = new Date().toISOString().slice(11, 19);
  const line = `[${t}] [${tag}] ${msg}`;
  state.logs.push(line);
  const el = $("#logEl");
  if (el) { el.textContent += line + "\n"; el.scrollTop = el.scrollHeight; }
  console.log(line);
}
function setStatus(s) {
  state.status = s;
  $$("#statusText").forEach(e => e.textContent = s);
  const d = $("#statusDot");
  if (d) d.className = "statusDot" + (["running", "compiling", "preparing"].includes(s) ? " on" : "");
}

// ---- Tabs ----
function showTab(name) {
  state.tab = name;
  $$(".navBtn").forEach(b => b.classList.toggle("active", b.dataset.tab === name));
  $$(".tabpage").forEach(p => p.classList.toggle("active", p.id === "tab-" + name));
  if (name === "docs") loadDocs();
  if (name === "home") refreshHome();
}
window.showTab = showTab;

// ---- Hardware detection (browser-safe, no native GPU budget access) ----
async function detectHardware() {
  const hw = {};
  hw.cores = navigator.hardwareConcurrency || "unknown";
  hw.deviceMemoryGB = navigator.deviceMemory || "unknown";
  hw.screen = `${screen.width}x${screen.height} @${screen.colorDepth}bit DPR=${devicePixelRatio}`;
  hw.ua = navigator.userAgent.slice(0, 120);
  try {
    const c = document.createElement("canvas");
    const gl = c.getContext("webgl2") || c.getContext("webgl");
    if (gl) {
      const dbg = gl.getExtension("WEBGL_debug_renderer_info");
      hw.glRenderer = dbg ? gl.getParameter(dbg.UNMASKED_RENDERER_WEBGL) : gl.getParameter(gl.RENDERER);
      hw.glVendor = dbg ? gl.getParameter(dbg.UNMASKED_VENDOR_WEBGL) : gl.getParameter(gl.VENDOR);
    } else hw.glRenderer = "WebGL unavailable";
  } catch { hw.glRenderer = "WebGL unavailable"; }
  hw.webGPU = ("gpu" in navigator) ? "available (navigator.gpu present)" : "not exposed";
  if (performance.memory) {
    hw.jsHeap = `${(performance.memory.usedJSHeapSize / 1048576).toFixed(1)} MB used / ${(performance.memory.jsHeapSizeLimit / 1048576).toFixed(0)} MB limit`;
  } else hw.jsHeap = "performance.memory unavailable (browser-dependent)";
  state.hw = hw;
  const kv = $("#hwKv");
  if (kv) kv.innerHTML = `
    <dt>CPU threads</dt><dd>${hw.cores}</dd>
    <dt>Device RAM hint</dt><dd>${hw.deviceMemoryGB}</dd>
    <dt>Screen</dt><dd>${hw.screen}</dd>
    <dt>GL renderer</dt><dd>${String(hw.glRenderer).slice(0, 90)}</dd>
    <dt>WebGPU</dt><dd>${hw.webGPU}</dd>
    <dt>JS heap</dt><dd>${hw.jsHeap}</dd>`;
  log("hw", "detection complete: " + JSON.stringify({ cores: hw.cores, gl: String(hw.glRenderer).slice(0, 60) }));
}

// ---- Library / read-only folder scan ----
function bindLibrary() {
  const picks = [$("#folderInput"), $("#fileInput")].filter(Boolean);
  const drop = $("#dropEl");
  if (!picks.length) return;
  picks.forEach(p => p.addEventListener("change", () => { handleFiles([...p.files]); p.value = ""; }));
  if (!drop) return;
  ["dragover", "dragenter"].forEach(e => drop.addEventListener(e, ev => { ev.preventDefault(); drop.style.borderColor = "#8b5cf6"; }));
  ["dragleave", "drop"].forEach(e => drop.addEventListener(e, ev => { ev.preventDefault(); drop.style.borderColor = ""; }));
  drop.addEventListener("drop", ev => handleFiles([...ev.dataTransfer.files]));
}
function handleFiles(files) {
  setStatus("scanning");
  state.files = files.map(f => ({ name: f.name.split("/").pop(), size: f.size, _f: f }));
  renderFiles();
  log("scan", `${files.length} file(s) listed (read-only, names+sizes only). Game directory is never modified.`);
  // auto-inspect first .exe/.dll
  const exe = files.find(f => /\.(exe|dll)$/i.test(f.name));
  if (exe) inspectPE(exe).finally(() => setStatus("ready"));
  else setStatus("ready");
}
function renderFiles() {
  const tb = $("#fileTb");
  if (!tb) return;
  tb.innerHTML = state.files.slice(0, 200).map(f =>
    `<tr><td class="mono">${escapeHtml(f.name)}</td><td>${(f.size / 1024).toFixed(1)} KB</td><td><button data-inspect="${escapeHtml(f.name)}">Inspect</button></td></tr>`).join("")
    || `<tr><td colspan="3">No files yet. Add a folder or drop files above.</td></tr>`;
  $$("#fileTb [data-inspect]").forEach(b => b.onclick = () => {
    const f = state.files.find(x => x.name === b.dataset.inspect)?._f;
    if (f) inspectPE(f);
  });
}
function escapeHtml(s) { return String(s).replace(/[&<>"]/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" }[c])); }

// ---- Minimal checked PE parser (synthetic-test capable, bounds-checked) ----
async function inspectPE(file) {
  log("pe", `inspecting ${file.name} (${file.size} bytes, read-only)…`);
  try {
    const buf = new Uint8Array(await file.slice(0, 4 * 1024 * 1024).arrayBuffer());
    const r = parsePE(buf);
    state.peReport = { file: file.name, ...r };
    $("#peOut").innerHTML = `
      <div class="kv">
        <dt>File</dt><dd class="mono">${escapeHtml(file.name)}</dd>
        <dt>Format</dt><dd>${r.format}</dd>
        <dt>Machine</dt><dd>${r.machine}</dd>
        <dt>Sections</dt><dd>${r.numSections}</dd>
        <dt>Imports</dt><dd>${r.importNames.length ? escapeHtml(r.importNames.slice(0, 12).join(", ")) + (r.importNames.length > 12 ? ` (+${r.importNames.length - 12} more)` : "") : "none found in headers"}</dd>
        <dt>Xbox/GDK signs</dt><dd>${r.notes}</dd>
      </div>
      <p class="sub" style="margin-top:8px">Checked parse: all offsets/sizes validated before read. Malformed inputs rejected, never executed. Import names below are informational only.</p>`;
    log("pe", `ok: ${r.format}, machine=${r.machine}, sections=${r.numSections}, imports=${r.importNames.length}`);
    renderCompat(r.importNames);
  } catch (e) {
    state.peReport = null;
    $("#peOut").innerHTML = `<span class="pill unsupported">rejected</span> <span class="mono">${escapeHtml(e.message)}</span><p class="sub">Parser refused this input safely. If this is a synthetic fixture, check the DOS/NT magic and header bounds.</p>`;
    log("pe", "REJECTED: " + e.message);
  }
}
function parsePE(b) {
  const u16 = o => { if (o + 2 > b.length) throw new Error("truncated u16 at " + o); return b[o] | (b[o + 1] << 8); };
  const u32 = o => { if (o + 4 > b.length) throw new Error("truncated u32 at " + o); return (b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | (b[o + 3] << 24)) >>> 0; };
  if (b.length < 64) throw new Error("too small for DOS header");
  if (b[0] !== 0x4D || b[1] !== 0x5A) throw new Error("missing MZ magic — not a PE file");
  const e_lfanew = u32(0x3C);
  if (e_lfanew > b.length - 6 || e_lfanew > 1024 * 1024) throw new Error("bad e_lfanew offset");
  if (b[e_lfanew] !== 0x50 || b[e_lfanew + 1] !== 0x45) throw new Error("missing PE\\0\\0 signature");
  const machine = u16(e_lfanew + 4);
  const numSections = u16(e_lfanew + 6);
  if (numSections > 96) throw new Error("unreasonable section count: " + numSections);
  const magic = u16(e_lfanew + 24);
  const machineName = machine === 0x8664 ? "x64" : machine === 0x386 ? "x86" : "machine=0x" + machine.toString(16);
  const format = magic === 0x20b ? "PE32+ (64-bit)" : magic === 0x10b ? "PE32 (32-bit)" : "unknown opt magic 0x" + magic.toString(16);
  // Best-effort import DLL names: scan ASCII strings for *.dll within first MB (bounded)
  const text = new TextDecoder("ascii").decode(b.slice(0, Math.min(b.length, 1 << 20)));
  const dlls = [...new Set([...text.matchAll(/([A-Za-z0-9_\-]{2,40}\.dll)/gi)].map(m => m[1].toLowerCase()))].slice(0, 40);
  const xboxHints = ["xgame", "xgameruntime", "d3d12_x", "directstorage", "xbox"].filter(h => text.toLowerCase().includes(h));
  return {
    format, machine: machineName, numSections, importNames: dlls,
    notes: xboxHints.length ? "contains strings: " + xboxHints.join(", ") + " (unverified — strings ≠ API proof)" : "no Xbox/GDK marker strings in scanned range (expected for synthetic fixtures)"
  };
}

// ---- Compatibility table ----
// Compatibility table — subsystem states from the live XCL README (fetched
// 2026-11-26 into scratch/refs/xcl-README.md), shown for orientation only.
// "Upstream" = XCL Rust project. SeriesBridge (C++20 proposal) has no
// implementation yet — its column would be uniformly "planned".
const COMPAT_ROWS = [
  ["PE loader", "implemented", "Upstream ✅: relocs, name/ordinal/delay imports, TLS, game DLLs, HLE/Windows/stub routing. SB: planned (M2)."],
  ["kernelx + title memory", "implemented", "Upstream ✅: budget from MicrosoftGame.Config, 16 GB via 4 GiB windows, CPU/GPU shared. SB: planned (M3)."],
  ["Filesystem / VFS overlay", "implemented", "Upstream ✅: GAME:/G:/D:, S:\\ PLS, T:\\ temp, COW+whiteouts, folder byte-identical. SB: planned (M6)."],
  ["DirectStorage", "partial", "Upstream ✅ file+memory, zlib+BCPack BC1/3/4/5/6H/7 (BC2, HW swizzle refused). SB: planned."],
  ["XGameRuntime (GDK thunks)", "partial", "Upstream ✅ offline: 396-fn table, XUser/XSave/PLS/XPackage/XSystem. SB: planned (M6)."],
  ["Input (GameInput)", "partial", "Upstream ✅: XInput pad, DualShock, kb/m-as-gamepad map. SB: planned."],
  ["Audio (XAudio2)", "partial", "Upstream ✅: →system 2.9, Opus 0x704F, XMA1/2 in Rust. SB: planned."],
  ["Shader recompiler", "implemented", "Upstream ✅: RDNA2→HLSL→DXIL VS/PS/CS/MS(NGG)/GS; 26,698/26,698, 0 DXC errors. SB: planned (M4)."],
  ["Pipelines / PSO", "partial", "Upstream ✅: non-blocking create + stand-in, background build. SB: planned (M5)."],
  ["D3D12.X compute/graphics", "partial", "Upstream ✅ replay + PresentX pacing; newer queues (#35, #139) in progress. SB: planned."],
  ["Textures (GFX10 tiling)", "partial", "Upstream ✅ 909/912 byte-exact (3 vol LUTs smooth). SB: planned."],
  ["Ray tracing (BVH)", "partial", "Upstream ✅ via game's own XboxBvhBuilder on PC GPU. SB: planned."],
  ["Upscaling (FSR 4 DLL)", "partial", "Upstream ✅ 1280×720→1920×1080 on RX 9070 via title DLL. SB: design only (see Graphics)."],
  ["Video (Bink 2 DLL)", "partial", "Upstream ✅ via game's own decoder + translated YUV shaders. SB: not started."],
  ["Tools: inspect/run/disasm", "implemented", "Upstream ✅ + report.json + per-title data dir. This page mirrors inspect/disasm synthetically."],
];
function renderCompat(foundImports = null) {
  const tb = $("#compatTb");
  if (!tb) return;
  tb.innerHTML = COMPAT_ROWS.map(([api, st, note]) => {
    const seen = foundImports ? (foundImports.join(" ").toLowerCase().includes(api.slice(0, 6).toLowerCase()) ? " · seen?" : "") : "";
    return `<tr><td class="mono">${api}</td><td><span class="pill ${st === "not observed" ? "not" : st}">${st}</span></td><td>${note}${seen}</td></tr>`;
  }).join("");
}

// ---- Guest memory simulator ----
function memAlloc(kind) {
  const ps = state.mem.pageSize;
  const sizes = { code: 65536, data: 262144, gpu: 1048576, alias: 65536 };
  const size = sizes[kind] || 65536;
  const pages = Math.ceil(size / ps);
  // find free guest base (bump allocator in 16GB logical space)
  const used = state.mem.committed.reduce((m, a) => Math.max(m, a.base + a.size), 0x10000);
  const base = (used + ps - 1) & ~(ps - 1);
  const backing = state.mem.host === "discrete" ? (kind === "gpu" ? "GPU-local" : "CPU-visible + staged") : "shared UMA";
  state.mem.committed.push({ base, size, pages, kind, backing, dirty: kind !== "code" });
  state.mem.transferBytes += kind === "gpu" ? size : size / 4;
  log("mem", `commit ${kind} base=0x${base.toString(16)} size=${(size / 1024).toFixed(0)}KB pages=${pages} backing=${backing}`);
  renderMem();
}
function memAlias() {
  if (!state.mem.committed.length) return log("mem", "nothing to alias yet — commit first");
  const src = state.mem.committed[state.mem.committed.length - 1];
  state.mem.aliases.push({ srcBase: src.base, viewBase: src.base + 0x100000000, size: src.size });
  log("mem", `alias: view 0x${(src.base + 0x100000000).toString(16)} -> backing of 0x${src.base.toString(16)} (${(src.size / 1024).toFixed(0)}KB). Guest-visible identity preserved.`);
  renderMem();
}
function memReset() { state.mem.committed = []; state.mem.aliases = []; state.mem.transferBytes = 0; state.mem.fenceWaits = 0; renderMem(); }
window.memAlloc = memAlloc; window.memAlias = memAlias; window.memReset = memReset;
function renderMem() {
  const tb = $("#memTb");
  if (!tb) return;
  const committedBytes = state.mem.committed.reduce((s, a) => s + a.size, 0);
  tb.innerHTML = state.mem.committed.map(a =>
    `<tr><td class="mono">0x${a.base.toString(16)}</td><td>${a.kind}</td><td>${a.pages}</td><td>${(a.size / 1024).toFixed(0)} KB</td><td>${a.backing}</td></tr>`).join("")
    || `<tr><td colspan="5">No guest pages committed. Lazy commitment: nothing reserved up front.</td></tr>`;
  $("#memStats").innerHTML = `
    <dt>Guest committed</dt><dd>${(committedBytes / 1048576).toFixed(2)} MB (logical 16 GB space, lazy)</dd>
    <dt>Aliases</dt><dd>${state.mem.aliases.length}</dd>
    <dt>Host strategy</dt><dd>${state.mem.host === "discrete" ? "discrete GPU: GPU-local + staging" : "UMA/integrated: shared"}</dd>
    <dt>Transfer volume</dt><dd>${(state.mem.transferBytes / 1048576).toFixed(2)} MB cumulative</dd>
    <dt>Duplication ratio</dt><dd>${committedBytes ? (state.mem.transferBytes / committedBytes).toFixed(2) + "× (transfer/commit)" : "—"}</dd>`;
  // map viz
  const cv = $("#memMap");
  if (cv) {
    const ctx = cv.getContext("2d");
    ctx.clearRect(0, 0, cv.width, cv.height);
    let x = 4;
    for (const a of state.mem.committed) {
      const w = Math.max(6, Math.min(120, a.size / 16384));
      ctx.fillStyle = a.kind === "gpu" ? "#22d3ee" : a.kind === "code" ? "#8b5cf6" : "#34d399";
      ctx.fillRect(x, 18, w, 54); x += w + 4;
    }
    ctx.fillStyle = "#a79fc4"; ctx.font = "11px sans-serif";
    ctx.fillText(`guest pages: ${state.mem.committed.length}  aliases: ${state.mem.aliases.length}  page=${state.mem.pageSize}`, 6, 12);
  }
}

// ---- Synthetic shader pipeline ----
function synthShaders(n = 24) {
  const stages = ["vertex", "pixel", "compute"];
  state.shaders.queue = Array.from({ length: n }, (_, i) => ({
    id: "sh_" + (1000 + i), stage: stages[i % 3],
    bytes: new Uint8Array([i & 255, (i * 7) & 255, 0x52, 0x44, 0x4E, 0x41]),
    status: "queued", ms: 0,
  }));
  state.shaders.done = 0; state.shaders.failed = 0; state.shaders.cacheHits = 0;
  renderShaders();
  log("shader", `scan found ${n} synthetic shaders (NOT real RDNA2). Decode→IR→HLSL→cache pipeline ready.`);
}
async function sha256hex(bytes) {
  const d = await crypto.subtle.digest("SHA-256", bytes);
  return [...new Uint8Array(d)].map(x => x.toString(16).padStart(2, "0")).join("").slice(0, 16);
}
async function runShaders() {
  if (state.shaders.running) return;
  if (!state.shaders.queue.length) synthShaders(24);
  state.shaders.running = true; state.shaders.cancelled = false; setStatus("compiling");
  const bar = $("#shaderBar"), lbl = $("#shaderLbl");
  for (const s of state.shaders.queue) {
    if (state.shaders.cancelled) { s.status = "cancelled"; continue; }
    if (s.status === "ok") { continue; }
    const t0 = performance.now();
    // stage 1: validate bounds
    if (s.bytes.length < 4 || s.bytes.length > 1 << 20) { s.status = "failed (bounds)"; state.shaders.failed++; continue; }
    // stage 2: synthetic "decode" → IR (never executes input)
    const ir = `fn ${s.id}_${s.stage}(uv: vec2) -> vec4 { return vec4(uv, ${(s.bytes[0] % 100) / 100}, 1.0); }`;
    // stage 3: HLSL emission
    const hlsl = `float4 main_${s.id}(float2 uv : TEXCOORD0) : SV_Target { return float4(uv.x, uv.y, ${(s.bytes[1] % 100) / 100}f, 1.0f); }`;
    void ir;
    // stage 4: cache key = content hash + versions
    s.key = await sha256hex(new TextEncoder().encode(hlsl + "|translator=v0.1|dxc=sim|model=ps_6_0"));
    await new Promise(r => setTimeout(r, 30 + Math.random() * 60)); // bounded worker sim
    s.ms = performance.now() - t0; s.status = "ok"; state.shaders.done++;
    const pct = Math.round(100 * (state.shaders.done + state.shaders.failed) / state.shaders.queue.length);
    if (bar) bar.style.width = pct + "%";
    if (lbl) lbl.textContent = `Translated+HLSL ${state.shaders.done}/${state.shaders.queue.length} — last ${s.id} (${s.ms.toFixed(0)} ms, key ${s.key})`;
    renderShaders();
  }
  state.shaders.running = false;
  setStatus(state.shaders.cancelled ? "cancelled" : "ready");
  log("shader", `done: ok=${state.shaders.done} failed=${state.shaders.failed} hits=${state.shaders.cacheHits}. Cache is content-addressed + versioned (simulated).`);
}
function cancelShaders() { state.shaders.cancelled = true; log("shader", "cancellation requested — in-flight item finishes, queue stops, cache left valid."); }
window.synthShaders = synthShaders; window.runShaders = runShaders; window.cancelShaders = cancelShaders;
function renderShaders() {
  const tb = $("#shaderTb");
  if (!tb) return;
  tb.innerHTML = state.shaders.queue.slice(0, 60).map(s =>
    `<tr><td class="mono">${s.id}</td><td>${s.stage}</td><td><span class="pill ${s.status === "ok" ? "implemented" : s.status.startsWith("failed") ? "unsupported" : "not"}">${s.status}</span></td><td class="mono">${s.key || "—"}</td><td>${s.ms ? s.ms.toFixed(0) + " ms" : "—"}</td></tr>`).join("")
    || `<tr><td colspan="5">Queue empty — generate a synthetic set first.</td></tr>`;
}

// ---- Graphics: render-res vs output-res separation demo ----
let gfxRAF = 0;
function gfxTest() {
  const { renderW, renderH, outputW, outputH, upscaler } = state.display;
  const off = document.createElement("canvas");
  off.width = renderW; off.height = renderH;
  const octx = off.getContext("2d");
  // synthetic scene at RENDER res
  const g = octx.createLinearGradient(0, 0, renderW, renderH);
  g.addColorStop(0, "#2b1b5e"); g.addColorStop(.5, "#7c3aed"); g.addColorStop(1, "#f472b6");
  octx.fillStyle = g; octx.fillRect(0, 0, renderW, renderH);
  octx.fillStyle = "#0008";
  for (let i = 0; i < 40; i++) { octx.fillRect(Math.random() * renderW, Math.random() * renderH, renderW / 40, renderH / 30); }
  octx.fillStyle = "#fff"; octx.font = `${Math.max(12, renderH / 20)}px sans-serif`;
  octx.fillText(`SCENE ${renderW}x${renderH}`, 16, 32);
  // present at OUTPUT res
  const cv = $("#testCanvas");
  cv.width = outputW; cv.height = outputH;
  const ctx = cv.getContext("2d");
  ctx.imageSmoothingEnabled = true;
  ctx.imageSmoothingQuality = upscaler === "nearest" ? "low" : "high";
  if (upscaler === "nearest") ctx.imageSmoothingEnabled = false;
  const t0 = performance.now();
  ctx.fillStyle = "#000"; ctx.fillRect(0, 0, outputW, outputH);
  // aspect preserve: letterbox
  let dw = outputW, dh = outputH, dx = 0, dy = 0;
  if (state.display.aspect === "preserve") {
    const s = Math.min(outputW / renderW, outputH / renderH);
    dw = Math.round(renderW * s); dh = Math.round(renderH * s);
    dx = Math.round((outputW - dw) / 2); dy = Math.round((outputH - dh) / 2);
  }
  ctx.drawImage(off, dx, dy, dw, dh);
  const ms = performance.now() - t0;
  ctx.fillStyle = "#fff"; ctx.font = "13px sans-serif";
  ctx.fillText(`present ${outputW}x${outputH} via ${upscaler} (${ms.toFixed(1)} ms upscale)`, 12, outputH - 12);
  $("#gfxEff").innerHTML = `
    <dt>Requested render</dt><dd>${renderW}×${renderH}</dd>
    <dt>Effective render</dt><dd>${renderW}×${renderH} (verified: scene targets are ${renderW}×${renderH})</dd>
    <dt>Presentation</dt><dd>${outputW}×${outputH} ${state.display.mode}</dd>
    <dt>Desktop mode</dt><dd>unchanged (borderless; never changes OS resolution)</dd>`;
  log("gfx", `render ${renderW}x${renderH} → present ${outputW}x${outputH} (${upscaler}, ${ms.toFixed(1)}ms). Swap-chain-only resize would NOT change scene cost; this demo reallocates scene targets.`);
}
window.gfxTest = gfxTest;

// ---- Diagnostics export (redacted) ----
function exportDiag() {
  const report = {
    tool: "SeriesBridge web prototype", status: "planning — synthetic only",
    time: new Date().toISOString(),
    hw: { cores: state.hw.cores, screen: state.hw.screen, gl: String(state.hw.glRenderer || "").slice(0, 80) },
    display_requested: state.display,
    files_listed: state.files.map(f => ({ name: f.name, size: f.size })), // names only, no paths
    pe: state.peReport ? { file: state.peReport.file, format: state.peReport.format, machine: state.peReport.machine } : null,
    mem: { pages: state.mem.committed.length, aliases: state.mem.aliases.length, transferMB: +(state.mem.transferBytes / 1048576).toFixed(2) },
    shaders: { done: state.shaders.done, failed: state.shaders.failed },
    compat: COMPAT_ROWS.map(([api, st]) => ({ api, state: st })),
    logTail: state.logs.slice(-40),
  };
  const blob = new Blob([JSON.stringify(report, null, 2)], { type: "application/json" });
  const a = document.createElement("a");
  a.href = URL.createObjectURL(blob); a.download = "seriesbridge-diagnostics.json"; a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 5000);
  log("diag", "diagnostic bundle exported (previewable JSON, paths redacted, no telemetry sent).");
}
window.exportDiag = exportDiag;

// ---- Docs viewer ----
async function loadDocs() {
  const el = $("#docsEl");
  if (!el || el.dataset.loaded) return;
  const files = ["src/README.md", "src/AGENTS.md", "src/Xbox_Series_to_Windows_Development_Plan.md", "src/Resolution_Scaling_and_Display_Modes.md", "src/cpp/README.md"];
  el.innerHTML = "<p class='sub'>Loading project docs…</p>";
  let out = "";
  for (const f of files) {
    try {
      const t = await fetch(f).then(r => { if (!r.ok) throw new Error(r.status); return r.text(); });
      out += `<details ${f.includes("README") ? "open" : ""}><summary class="mono">${f} — ${(t.length / 1024).toFixed(1)} KB</summary><pre class="mono" style="white-space:pre-wrap">${escapeHtml(t.slice(0, 12000))}${t.length > 12000 ? "\n…(truncated preview)" : ""}</pre></details>`;
    } catch (e) { out += `<p>Could not load ${f}: ${e.message}</p>`; }
  }
  el.innerHTML = out;
  el.dataset.loaded = "1";
}

// ---- Home ----
function refreshHome() {
  const el = $("#homeStatus");
  if (el) el.innerHTML = `Status: <b>${state.status}</b> · files listed: ${state.files.length} · guest pages: ${state.mem.committed.length} · shaders ok: ${state.shaders.done}`;
}

// ---- Boot ----
document.addEventListener("DOMContentLoaded", () => {
  detectHardware(); bindLibrary(); renderCompat(); renderMem(); renderShaders(); refreshHome();
  setStatus("not started");
  log("boot", "SeriesBridge prototype ready. Unofficial research project — not affiliated with Microsoft/Xbox or Rockstar Games.");
  const rn = $("#renderSel"), on = $("#outputSel");
  if (rn) rn.onchange = () => { const [w, h] = rn.value.split("x").map(Number); state.display.renderW = w; state.display.renderH = h; };
  if (on) on.onchange = () => { const [w, h] = on.value.split("x").map(Number); state.display.outputW = w; state.display.outputH = h; };
});
