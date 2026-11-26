#pragma once
// Portable GUI core: tabs, titles, scans, logs, settings (no Qt here).
//
// UX contract mirrors the M1 web launcher shell (index.html: 8 tabs — Home,
// Library, Graphics, Memory, Shaders, Compat, Logs, Docs) and the launcher
// rules in sb_title. This model holds all state and transitions; the Qt
// Widgets shell in apps/gui renders it. Fully unit-tested; no framework.
//
// Panel facts mirrored from the portable libraries (independent small copies
// so this model stays dependency-free; authoritative logic lives there):
//   graphics presets: sb_upscale FsrPreset factors 1.30/1.50/1.70/2.00
//     (AMD FSR page) + Off (bilinear fallback, no ratio check).
//   memory windows: sb_uma 4/8/16 rule (8/16 need heap-backed windows).
//   memory pressure: sb_budget BudgetPolicy thresholds (stateless reading;
//     the sticky Over latch lives in sb_budget).
//   uma layout: sb_uma validate_base/validate_layout (4 GiB base alignment,
//     64 KiB grain, windows * MAX_SIZE capacity).
//   budget feed: sb_dxgi VideoMemoryInfo pools (UMA one pool, discrete two;
//     worst-pool combine) via sb_dxgi::to_sample shapes.
//   shader blobs: sb_dxbc classify order (DXIL+XDAT+NOBC, SHEX/SHDR, RTS0,
//     ELF, S_ENDPGM scan) + sb_rdna program split at S_ENDPGM.
//   shader discovery: suffix + 16 MiB read-cap rule shared by the Qt scan
//     worker and the manual Shaders-tab import.
//   shader keys: sb_shader_pipe FNV-1a64 demo hash (16 hex chars, non-crypto).
//   shader summary: per-kind counts + cached rows + total bytes.
//   prepare progress: chunked prepare_shader_job_step (max rows/tick) +
//     pause/resume gates (intake stays open) + measured
//     shader_prepare_fraction (labeled / max(total, rows)), for the shell's
//     timer-driven progress bar (AGENTS measured-progress rule).
//   frame lines: sb_frame effective_clock_interval_us (min + 1000 floor) +
//     interval_valid title roundings (120/40 Hz note the display need).
//   compat actions: sb_hle Router Action names (Hle/System/Stub/Unsupported).
//   settings validation: data root non-empty, present on/off.
//   dstorage queues: sb_dstorage create-queue facts (capacity >= 2, pri
//     -1..2, memory queues pri 2).
//   display: Resolution_Scaling_and_Display_Modes.md sections 9/14 —
//     render/output/window are distinct; 0 means symbolic auto/native and is
//     resolved before resources are created; exclusive fullscreen is an
//     optional fallible path; timed revert + fallback mode; dynamic
//     resolution is a later milestone (validated as an issue, not silent).
//   per-title profiles: README/AGENTS per-title profile rules (global
//     defaults + optional per-title graphics/display overrides).
//   reset: AGENTS launcher reset-to-default without touching game files.
//   config snapshot: versioned line-based text of settings + graphics +
//     display + profiles (schema kGuiConfigSchema, unknown keys tolerated
//     with warnings, values revalidated on load; file I/O stays in the
//     shell).

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "sb/result.h"

namespace sb::gui {

enum class Tab {
  Home,
  Library,
  Graphics,
  Memory,
  Shaders,
  Compat,
  Logs,
  Docs,
};

[[nodiscard]] const char* tab_name(Tab t);
[[nodiscard]] const Tab* all_tabs(std::size_t* count);

enum class Level { Info, Warn, Error };

struct LogEntry {
  Level level = Level::Info;
  std::string text;
};

struct LogFilter {
  bool show_info = true;
  bool show_warn = true;
  bool show_error = true;
  std::string query;  // case-insensitive substring; empty = match all
};

enum class TitleStatus { Unscanned, Scanning, Ready, Failed };

struct TitleEntry {
  std::string name;          // sanitized title
  std::string root;          // package folder (display form)
  std::string exe;           // chosen exe (relative or absolute display)
  std::string identity;      // Identity Name, may be empty
  std::string display_name;  // DefaultDisplayName, may be empty
  std::uint64_t files = 0;
  std::uint64_t bytes = 0;
  TitleStatus status = TitleStatus::Unscanned;
  std::string note;
};

struct ScanTask {
  std::string title_root;
  std::uint64_t processed = 0;
  std::uint64_t total = 0;
  bool done = false;
  bool failed = false;
  std::string error;
};

struct Settings {
  std::string data_root;  // %SERIESBRIDGE_DATA_ROOT% or %LOCALAPPDATA%/SeriesBridge
  std::string present = "on";
  std::uint32_t frame_cap_us = 0;  // 0 = uncapped
};

// Empty = valid; data root must be non-empty, present must be "on"/"off".
[[nodiscard]] std::vector<std::string> validate_settings(const Settings& s);
// Single-line library label: "name [root] (exe) \u2014 note [N files, X]" with
// only the non-empty parts (files/bytes shown when either is non-zero).
[[nodiscard]] std::string title_label(const TitleEntry& t);

// ---- Graphics panel (sb_upscale mirror) ----

enum class FsrPreset { Off, UltraQuality, Quality, Balanced, Performance };

[[nodiscard]] const char* preset_name(FsrPreset p);
[[nodiscard]] double preset_scale(FsrPreset p);  // per-dimension factor
[[nodiscard]] std::optional<FsrPreset> parse_preset(const std::string& s);

struct GraphicsConfig {
  std::uint32_t render_w = 1280;
  std::uint32_t render_h = 720;
  std::uint32_t output_w = 1920;
  std::uint32_t output_h = 1080;
  FsrPreset preset = FsrPreset::Quality;
};

// Empty = valid; otherwise human-readable problems (shell shows them).
[[nodiscard]] std::vector<std::string> validate_graphics(const GraphicsConfig& c);
[[nodiscard]] double effective_scale(const GraphicsConfig& c);
[[nodiscard]] std::string graphics_summary(const GraphicsConfig& c);
[[nodiscard]] GraphicsConfig default_graphics();

// ---- Display panel (Resolution_Scaling_and_Display_Modes.md sections 9/14) ----

enum class WindowMode { Windowed, Borderless, Exclusive };
enum class AspectPolicy { Preserve, Stretch, Center };
enum class Upscaler { Auto, Off, Spatial };

[[nodiscard]] const char* window_mode_name(WindowMode m);
[[nodiscard]] const char* aspect_name(AspectPolicy a);
[[nodiscard]] const char* upscaler_name(Upscaler u);
[[nodiscard]] std::optional<WindowMode> parse_window_mode(const std::string& s);
[[nodiscard]] std::optional<AspectPolicy> parse_aspect(const std::string& s);
[[nodiscard]] std::optional<Upscaler> parse_upscaler(const std::string& s);

struct DisplayConfig {
  std::string monitor = "primary";
  WindowMode mode = WindowMode::Borderless;
  // 0 = symbolic: window follows the resolved output, output follows the
  // native monitor mode. Non-zero dims are validated 1..16384.
  std::uint32_t window_w = 0;
  std::uint32_t window_h = 0;
  std::uint32_t output_w = 0;
  std::uint32_t output_h = 0;
  // 0/0 = auto refresh; else num/den Hz in 1..480.
  std::uint32_t refresh_num = 0;
  std::uint32_t refresh_den = 0;
  bool vsync = true;
  // Risky display changes need a timed revert + a safe fallback mode.
  bool confirm_change = true;
  std::uint32_t revert_seconds = 15;
  std::string fallback = "borderless_native";
  Upscaler upscaler = Upscaler::Auto;
  AspectPolicy aspect = AspectPolicy::Preserve;
  double ui_scale = 1.0;  // 0.5..4.0
  bool dynamic_res = false;  // later milestone: validated as an issue
};

[[nodiscard]] DisplayConfig default_display();
// Empty = valid. Dynamic resolution always yields an issue (later
// milestone, fixed modes only); exclusive mode is valid but noted via
// display_notes (fallible path, not a silent default).
[[nodiscard]] std::vector<std::string> validate_display(const DisplayConfig& c);
// Non-blocking notes for the shell hint line (exclusive fallibility,
// stretch distortion). Empty = nothing to warn about.
[[nodiscard]] std::vector<std::string> display_notes(const DisplayConfig& c);
// Resolve symbolic zeros against the native monitor mode.
[[nodiscard]] std::pair<std::uint32_t, std::uint32_t> resolve_output(
    const DisplayConfig& c, std::uint32_t native_w, std::uint32_t native_h);
[[nodiscard]] std::pair<std::uint32_t, std::uint32_t> resolve_window(
    const DisplayConfig& c, std::uint32_t out_w, std::uint32_t out_h);
// Requested-vs-effective line for the launcher layout (doc section 14),
// e.g. "render 1280x720 -> output 1920x1080, window Borderless 1920x1080,
// auto refresh, vsync on, upscaler Auto, aspect Preserve, ui 1.00x".
// Native dims come from monitor enumeration (the shell passes its assumed
// values and labels them as such until the backend enumerates).
[[nodiscard]] std::string effective_display_line(
    const GraphicsConfig& g, const DisplayConfig& d,
    std::uint32_t native_w, std::uint32_t native_h);

// ---- Memory panel (sb_uma / sb_budget / sb_guest shapes) ----

struct MemoryView {
  std::uint64_t committed_bytes = 0;
  std::uint64_t total_bytes = 16ull << 30;  // 16 GiB logical guest space
  unsigned windows = 4;
  bool heap_windows = false;
  std::uint64_t budget_bytes = 0;  // 0 = unknown (DXGI sampler not run)
  std::uint64_t usage_bytes = 0;
  std::string pressure = "Ok";  // Ok | Tight | Over (from sb_budget)
  std::uint64_t uma_base = 0;   // UMA aperture base (must be 4 GiB aligned)
};

[[nodiscard]] std::vector<std::string> validate_memory(const MemoryView& m);
[[nodiscard]] std::string format_bytes(std::uint64_t bytes);
[[nodiscard]] std::string memory_summary(const MemoryView& m);

// ---- Memory backing (sb_budget / sb_uma mirrors) ----

struct BudgetSample {
  std::uint64_t budget_bytes = 0;      // 0 = unknown (DXGI sampler not run)
  std::uint64_t usage_bytes = 0;
  std::uint64_t reservation_bytes = 0;  // low-settings floor (trim target only)
};

// Stateless pressure reading with the sb_budget thresholds: unknown budget
// -> Tight; usage over budget -> Over; usage within hysteresis of budget ->
// Tight; else Ok. Hysteresis outside [0, 0.25] falls back to 0.05, mirroring
// the BudgetPolicy constructor. The sticky Over latch (needs usage well
// under budget to clear) lives in sb_budget and is not modeled here.
[[nodiscard]] std::string pressure_for(const BudgetSample& s,
                                       double hysteresis = 0.05);
// MemoryView with budget/usage/pressure filled from a sampler reading;
// windows/heap/total/committed/uma_base are kept from base.
[[nodiscard]] MemoryView memory_from_sample(const MemoryView& base,
                                            const BudgetSample& s);
// Portable sb_uma validate_layout mirror (base alignment, 64 KiB grain,
// windows * MAX_SIZE capacity). MAX_SIZE = 4096 MiB - 64 KiB.
[[nodiscard]] std::vector<std::string> validate_uma_layout(
    unsigned windows, bool heap_windows, std::uint64_t base,
    std::uint64_t total_bytes);

// ---- DXGI budget feed seam (sb_dxgi / sb_budget shapes) ----

struct AdapterFeed {
  bool uma = true;  // UMA adapters budget one pool (local only)
  BudgetSample local;
  BudgetSample non_local;
  bool has_non_local = false;  // discrete second pool (system memory)
};

// Worst-pool combine for the single-pool MemoryView: UMA (or no second
// pool) yields local; discrete yields the worse pressure (Over > Tight >
// Ok via pressure_for, ties keep the larger usage). The D3D12 backend
// feeds this from IBudgetSampler::poll (local/non-local VideoMemoryInfo
// via sb_dxgi::to_sample); the shell spins are the manual fallback.
[[nodiscard]] BudgetSample feed_sample_for(const AdapterFeed& f);
[[nodiscard]] MemoryView memory_from_feed(const MemoryView& base,
                                          const AdapterFeed& f);
// One-line human summary of the feed for the Memory tab, e.g.
// "UMA local Ok (usage 100.0 MiB / budget 1.0 GiB)" or
// "discrete worst=Over [local Ok (...), non-local Over (...)]".
[[nodiscard]] std::string feed_summary(const AdapterFeed& feed);

// ---- Shaders panel (sb_dxbc / sb_rdna shapes) ----

struct ShaderRow {
  std::string id;
  std::string stage;   // VS/PS/GS/CS/MS/...
  std::string status;  // ok | bad | queued (...) | cached (demo key) | ...
  std::string key;     // cache key (hex), may be empty until prepared
  std::uint64_t ms = 0;
  std::string kind;    // blob kind from analyze_blob; synthetic rows empty
  std::uint64_t bytes = 0;  // source blob size; synthetic rows leave it 0
};

// Portable sb_dxbc::classify mirror over a raw blob. kind is one of
// dxil/dxbc/xbox-native/container-unknown/elf/rdna2-raw/unknown/empty;
// stage echoes stage_hint (or "?" when empty); status is "queued (<kind>)"
// for understood blobs, "bad (empty)" for empty input, "unknown-kind"
// otherwise. programs counts S_ENDPGM terminators (rdna2-raw only).
struct BlobView {
  std::string id;
  std::string kind;
  std::string stage;
  std::string status;
  std::uint64_t programs = 0;
  std::uint64_t bytes = 0;
};

[[nodiscard]] BlobView analyze_blob(const std::string& id,
                                    const std::uint8_t* bytes,
                                    std::size_t count,
                                    const std::string& stage_hint);
// S_ENDPGM (0xBF810000 LE) dword terminator count; the sb_rdna program
// split cuts one program per terminator.
[[nodiscard]] std::uint64_t count_rdna_programs(const std::uint8_t* bytes,
                                                std::size_t count);
// ShaderRow for an analyzed blob (key empty until prepare_shader_job).
[[nodiscard]] ShaderRow row_from_blob(const BlobView& v);

// FNV-1a64 with the sb_shader_pipe constants (offset 14695981039346656037,
// prime 1099511628211) + 16-lowercase-hex encoding. Demo identifier only:
// production cache keys need a cryptographic hash over (source bytes,
// translator, DXC version) — same warning as sb_shader_pipe.
[[nodiscard]] std::uint64_t fnv1a64(const std::uint8_t* bytes,
                                    std::size_t count);
[[nodiscard]] std::string demo_key16(const std::uint8_t* bytes,
                                     std::size_t count);
[[nodiscard]] std::string demo_key16(const std::string& text);

struct ShaderJob {
  std::string title_root;
  std::uint64_t total = 0;
  std::uint64_t processed = 0;
  bool done = false;
  bool cancelled = false;
  bool paused = false;  // preparation paused (row intake still allowed)
  std::vector<ShaderRow> rows;
};

// ---- Compat panel (sb_hle / sb_stubdb / sb_frame / sb_dstorage shapes) ----

struct StubHit {
  std::string module;
  std::string function;
  std::string action;  // Hle | System | Stub | Unsupported
  std::uint64_t hits = 1;
};

// One measured module-presence record (shell: embedded "*.dll" string routed
// through sb_hle::Router). Function is "" for module-level routing.
struct StubRecord {
  std::string module;
  std::string function;
  std::string action;  // Hle | System | Stub | Unsupported
  std::uint64_t hits = 1;
};

// Human DirectStorage queue line, e.g. "queue file cap 128 pri 0".
// Mirrors the upstream create-queue rules (sb_dstorage::parse_queue_desc
// shapes + factory_create_queue checks): capacity < 2 is refused
// (E_QUEUE_CAPACITY), priority lives in -1..2 and memory queues need
// exactly 2 (E_QUEUE_PRIORITY), and the capacity field is u16 wide.
// Violations are reported inline ("... [invalid: ...]") so the Compat tab
// never shows a queue the backend would refuse to create.
struct DstorageSpec {
  std::uint32_t capacity = 128;
  std::int8_t priority = 0;
  bool memory_queue = false;
};

// Structured validation behind dstorage_line_for (same sb_dstorage
// create-queue facts). Empty = the backend would accept the queue.
[[nodiscard]] std::vector<std::string> validate_dstorage_spec(
    std::uint32_t capacity, std::int8_t priority, bool memory_queue);
// True when a queue line carries no "[invalid:" suffix.
[[nodiscard]] bool dstorage_line_valid(const std::string& line);
// Portable Compat-tab issue list over the two free-text lines: a
// "non-standard interval" frame line and a "needs >=120 Hz" frame line each
// yield one issue; an invalid dstorage line yields one issue. Empty = clean.
[[nodiscard]] std::vector<std::string> validate_compat_lines(
    const std::string& frame_line, const std::string& dstorage_line);
[[nodiscard]] std::string dstorage_line_for(std::uint32_t capacity,
                                            std::int8_t priority,
                                            bool memory_queue);

// ASCII "*.dll" names embedded in a binary (e.g. the picked exe), for
// module-presence routing. Scans raw bytes for runs of [A-Za-z0-9_.-]
// ending in ".dll" (case-insensitive), 5..64 chars, deduped
// case-insensitively (first case kept), capped at 64 names. A hint, never
// proof — same language as the web shell's "Seen?" column.
[[nodiscard]] std::vector<std::string> extract_dll_names(
    const std::uint8_t* bytes, std::size_t count);

// ---- Shader discovery seam (scan worker -> ShaderJob) ----

// True when a walk entry is worth importing as a shader blob: one of the
// small container-ish suffixes (.cso/.dxil/.dxbc/.bin/.sbcs, ASCII
// case-insensitive) and at most 16 MiB (the shell reads even less).
[[nodiscard]] bool is_shader_candidate_name(const std::string& path,
                                            std::uint64_t size_bytes);
// Display id for an imported row: backslashes become '/', upper becomes
// lower (matches the shell's old inline normalization).
[[nodiscard]] std::string shader_id_from_relative(const std::string& rel);
// Header summary for a shader job: "<n> row(s), <cached> cached, <bytes>
// total" plus a per-kind breakdown (" [dxbc x2, rdna2-raw x1]", kinds sorted
// A-Z, empty kinds grouped as "synthetic"). "0 rows" for an empty job.
[[nodiscard]] std::string shader_job_summary(const ShaderJob& job);
// Measured prepare progress over a job snapshot: labeled (non-empty-key)
// rows over max(total, rows); nullopt when there is nothing to measure
// (no rows and total 0). The shell drives the progress bar from this per
// prepare tick — never an estimate.
[[nodiscard]] std::optional<double> shader_prepare_fraction(
    const ShaderJob& job);

// ---- Frame-clock line (sb_frame mirror) ----

// Portable sb_frame::effective_clock_interval_us mirror: requested_us == 0
// -> nullopt (no clock); no override -> requested; override 0 -> nullopt
// (uncapped); else min(override, requested), at least 1000 us.
[[nodiscard]] std::optional<std::uint32_t> effective_frame_interval_us(
    std::uint32_t requested_us, bool has_override, std::uint32_t override_us);
// Portable sb_frame::interval_valid mirror (8333/25000 need high_refresh;
// else the 16667/33333/50000/66667 title roundings with their spans).
[[nodiscard]] bool frame_interval_valid(std::uint32_t len_us,
                                        bool high_refresh);
// Human line for a measured interval, e.g. "60 Hz (16667 us)" plus a
// bracketed note when the interval is non-standard on the assumed display
// (high_refresh = false in the shell; 120/40 Hz notes need >=119/120 Hz).
[[nodiscard]] std::string frame_line_for_interval(std::uint32_t len_us,
                                                 bool high_refresh = false);
// Human line for the Home-tab frame cap (microseconds, 0 = uncapped):
// uncapped notes itself, else the effective interval against the 60 Hz
// default request (16667 us) via effective_frame_interval_us.
[[nodiscard]] std::string frame_line_for_cap(std::uint32_t cap_us);

// ---- Docs panel (mirrors the web Docs tab topics) ----

struct DocPage {
  std::string slug;
  std::string title;
  std::string body;
};

[[nodiscard]] const std::vector<DocPage>& all_docs();
[[nodiscard]] std::optional<std::string> doc_body(const std::string& slug);

// ---- Versioned config snapshot (line-based, dependency-free) ----

// Snapshot schema version + magic header line ("seriesbridge-gui-config 1").
// Unknown keys are tolerated with warnings; malformed values and failed
// validation are errors. File dialogs + read/write stay in the Qt shell.
inline constexpr int kGuiConfigSchema = 1;
inline constexpr const char* kGuiConfigMagic = "seriesbridge-gui-config";
// Backslash escaping for snapshot values (`\`, LF, CR, `=`).
[[nodiscard]] std::string escape_config_value(const std::string& v);

class AppModel {
 public:
  AppModel();

  // Navigation.
  void select_tab(Tab t);
  [[nodiscard]] Tab active_tab() const { return tab_; }

  // Library.
  bool add_title(TitleEntry e);  // false when root already listed
  bool remove_title(const std::string& root);
  bool select_title(const std::string& root);
  [[nodiscard]] const std::vector<TitleEntry>& titles() const {
    return titles_;
  }
  [[nodiscard]] std::optional<std::string> selected_title() const {
    return selected_;
  }
  // Read-only scan bookkeeping (the shell fills files/bytes).
  bool set_title_scan_result(const std::string& root, std::uint64_t files,
                             std::uint64_t bytes, const std::string& exe,
                             const std::string& note);
  // Resolved identity/display/exe from MicrosoftGame.config + exe pick.
  bool set_title_identity(const std::string& root, const std::string& exe,
                          const std::string& display_name,
                          const std::string& identity);

  // Session status line.
  void set_session_status(std::string s);
  [[nodiscard]] const std::string& session_status() const { return status_; }

  // Bounded log feed (oldest entries drop past the cap).
  void append_log(Level level, std::string text);
  void clear_logs();
  [[nodiscard]] const std::vector<LogEntry>& logs() const { return logs_; }
  [[nodiscard]] std::vector<LogEntry> filtered_logs(const LogFilter& f) const;

  // Scan lifecycle drives the title's TitleStatus too.
  bool start_scan(const std::string& root, std::uint64_t total);
  // Two-pass walk support: set the real total once pass 1 counted it.
  // False when there is no live (unfinished) scan for the root.
  bool retotal_scan(const std::string& root, std::uint64_t total);
  bool update_scan(const std::string& root, std::uint64_t processed);
  bool finish_scan(const std::string& root, bool ok, std::string error);
  [[nodiscard]] std::optional<ScanTask> scan_for(const std::string& root) const;

  // Graphics panel.
  void set_graphics(const GraphicsConfig& c) { graphics_ = c; }
  [[nodiscard]] const GraphicsConfig& graphics() const { return graphics_; }

  // Display panel (Resolution doc sections 9/14).
  void set_display(const DisplayConfig& c) { display_ = c; }
  [[nodiscard]] const DisplayConfig& display() const { return display_; }

  // Per-title graphics/display overrides (README/AGENTS per-title
  // profiles). False when the title root is unknown. Clearing when none
  // exists is a no-op true. Effective configs fall back to the globals.
  struct TitleProfile {
    std::string root;
    GraphicsConfig graphics;
    DisplayConfig display;
  };
  bool set_title_profile(const std::string& root, const GraphicsConfig& g,
                         const DisplayConfig& d);
  bool clear_title_profile(const std::string& root);
  [[nodiscard]] std::optional<TitleProfile> profile_for(
      const std::string& root) const;
  [[nodiscard]] GraphicsConfig effective_graphics_for(
      const std::string& root) const;
  [[nodiscard]] DisplayConfig effective_display_for(
      const std::string& root) const;
  // AGENTS reset-to-default: graphics/memory/display/settings (incl. frame
  // and dstorage lines) back to defaults. Library titles, scans, shader
  // jobs, stub hits and logs are kept — game files are never touched.
  void reset_panels_to_defaults();

  // Memory panel.
  void set_memory(const MemoryView& m) { memory_ = m; }
  [[nodiscard]] const MemoryView& memory() const { return memory_; }

  // Shaders panel.
  bool start_shader_job(const std::string& root, std::uint64_t total);
  // Live-stream support: grow the job total as the scan worker finds
  // candidates. False when there is no live (unfinished, uncancelled) job.
  bool retotal_shader_job(const std::string& root, std::uint64_t total);
  bool push_shader_row(const std::string& root, ShaderRow row);
  // Analyze a raw blob (sb_dxbc/sb_rdna mirror) and queue its row.
  // False when there is no live job for the root.
  bool queue_blob_row(const std::string& root, const std::string& id,
                      const std::uint8_t* bytes, std::size_t count,
                      const std::string& stage_hint);
  // Fill empty row keys with demo_key16(id|stage) content labels, mark rows
  // "cached (demo key)", and finish the job. Returns rows labeled, or
  // nullopt when there is no live job. Keys are demo identifiers, not
  // content hashes (see demo_key16).
  [[nodiscard]] std::optional<std::uint64_t> prepare_shader_job(
      const std::string& root);
  // Chunked variant of prepare_shader_job for measured progress (AGENTS
  // responsive-worker rule: the shell drives this from a timer and shows
  // shader_prepare_fraction per tick). Labels at most max_rows unlabeled
  // rows; finished is true only when no unlabeled rows remain (which also
  // finishes the job with processed = total). nullopt when there is no
  // live, unpaused job (missing/done/cancelled/paused) or max_rows is 0.
  // Row intake (push/queue/retotal) stays allowed while paused — pause
  // gates preparation only.
  struct PrepareStep {
    std::uint64_t labeled = 0;
    bool finished = false;
  };
  [[nodiscard]] std::optional<PrepareStep> prepare_shader_job_step(
      const std::string& root, std::uint64_t max_rows);
  // Pause/resume chunked preparation. pause is true only for a live,
  // unpaused job; resume only for a live, paused job.
  bool pause_shader_job(const std::string& root);
  bool resume_shader_job(const std::string& root);
  bool cancel_shader_job(const std::string& root);
  bool finish_shader_job(const std::string& root);
  [[nodiscard]] std::optional<ShaderJob> shader_job_for(
      const std::string& root) const;
  [[nodiscard]] const std::vector<ShaderJob>& shader_jobs() const {
    return shader_jobs_;
  }

  // Compat panel.
  void record_stub_hit(const std::string& module, const std::string& function,
                       const std::string& action, std::uint64_t hits = 1);
  // Batch import of measured records (shell: CallLog-equivalent entries).
  void import_stub_records(const std::vector<StubRecord>& records);
  void set_frame_line(std::string s) { frame_line_ = std::move(s); }
  void set_dstorage_line(std::string s) { dstorage_line_ = std::move(s); }
  [[nodiscard]] const std::vector<StubHit>& stub_hits() const {
    return stub_hits_;
  }
  [[nodiscard]] const std::string& frame_line() const { return frame_line_; }
  [[nodiscard]] const std::string& dstorage_line() const {
    return dstorage_line_;
  }
  [[nodiscard]] std::string compat_summary() const;

  // Settings.
  void set_data_root(std::string v) { settings_.data_root = std::move(v); }
  void set_present(std::string v) { settings_.present = std::move(v); }
  void set_frame_cap_us(std::uint32_t v) { settings_.frame_cap_us = v; }
  [[nodiscard]] const Settings& settings() const { return settings_; }

  // Versioned config snapshot: export settings + graphics + display + the
  // whole per-title profile list as kGuiConfigSchema text (magic header
  // first, one `key=value` per line; `#` lines ignored). Import replaces
  // all four wholesale on success; unknown keys, malformed lines,
  // duplicates and unknown-title profiles become warnings, never silent
  // drops. Values that fail to parse, or configs that fail validate_*,
  // are errors (nothing is applied). Profiles for unknown title roots are
  // skipped with a warning + skipped count (expected when a file moves
  // between machines); rootless profile slots are skipped the same way.
  [[nodiscard]] std::string export_config_text() const;
  struct ConfigImport {
    std::uint64_t profiles_applied = 0;
    std::uint64_t profiles_skipped = 0;
    std::vector<std::string> warnings;
  };
  [[nodiscard]] ValueOr<ConfigImport> import_config_text(
      const std::string& text);

  // One-paragraph diagnostics (log tail + titles + settings).
  [[nodiscard]] std::string export_diag() const;

 private:
  Tab tab_ = Tab::Home;
  std::vector<TitleEntry> titles_;
  std::optional<std::string> selected_;
  std::string status_ = "not started";
  std::vector<LogEntry> logs_;
  std::vector<ScanTask> scans_;
  Settings settings_;
  GraphicsConfig graphics_;
  DisplayConfig display_;
  MemoryView memory_;
  std::vector<ShaderJob> shader_jobs_;
  std::vector<StubHit> stub_hits_;
  std::vector<TitleProfile> profiles_;
  std::string frame_line_ = "not run";
  std::string dstorage_line_ = "not run";
  TitleEntry* find(const std::string& root);
  ScanTask* find_scan(const std::string& root);
  ShaderJob* find_shader_job(const std::string& root);
};

}  // namespace sb::gui
