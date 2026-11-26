// Portable GUI core: navigation, library, scans, logs, settings + panels.

#include "sb/gui.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include <algorithm>
#include <utility>

namespace sb::gui {
namespace {

const Tab kTabs[] = {Tab::Home, Tab::Library, Tab::Graphics, Tab::Memory,
                     Tab::Shaders, Tab::Compat, Tab::Logs, Tab::Docs};

constexpr std::size_t kLogCap = 512;
constexpr std::uint32_t kMaxExtent = 16384;

bool contains_ci(const std::string& hay, const std::string& needle) {
  if (needle.empty()) return true;
  for (std::size_t i = 0; i + needle.size() <= hay.size(); ++i) {
    bool eq = true;
    for (std::size_t k = 0; k < needle.size(); ++k) {
      if (std::tolower(static_cast<unsigned char>(hay[i + k])) !=
          std::tolower(static_cast<unsigned char>(needle[k]))) {
        eq = false;
        break;
      }
    }
    if (eq) return true;
  }
  return false;
}

std::string lower_of(const std::string& s) {
  std::string o = s;
  for (auto& c : o) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return o;
}

// Strict snapshot scalars: no whitespace, no signs, no partial consumes.
bool parse_u32_strict(const std::string& s, std::uint32_t* out) {
  if (s.empty() || s.size() > 10) return false;
  std::uint64_t acc = 0;
  for (char c : s) {
    if (c < '0' || c > '9') return false;
    acc = acc * 10 + static_cast<std::uint64_t>(c - '0');
    if (acc > 0xFFFFFFFFull) return false;
  }
  *out = static_cast<std::uint32_t>(acc);
  return true;
}

bool parse_flag01(const std::string& s, bool* out) {
  if (s == "0") {
    *out = false;
    return true;
  }
  if (s == "1") {
    *out = true;
    return true;
  }
  return false;
}

bool parse_double_strict(const std::string& s, double* out) {
  if (s.empty()) return false;
  const char* beg = s.c_str();
  char* end = nullptr;
  const double v = std::strtod(beg, &end);
  if (end != beg + s.size() || !std::isfinite(v)) return false;
  *out = v;
  return true;
}

bool is_profile_key(const std::string& k, std::uint64_t* idx,
                    std::string* field) {
  const std::string pre = "profile.";
  if (k.compare(0, pre.size(), pre) != 0) return false;
  const std::size_t dot = k.find('.', pre.size());
  if (dot == std::string::npos || dot == pre.size()) return false;
  std::uint64_t n = 0;
  for (std::size_t i = pre.size(); i < dot; ++i) {
    if (k[i] < '0' || k[i] > '9') return false;
    n = n * 10 + static_cast<std::uint64_t>(k[i] - '0');
    if (n > 1000000) return false;
  }
  *idx = n;
  *field = k.substr(dot + 1);
  return true;
}

}  // namespace

const char* tab_name(Tab t) {
  switch (t) {
    case Tab::Home: return "Home";
    case Tab::Library: return "Library";
    case Tab::Graphics: return "Graphics";
    case Tab::Memory: return "Memory";
    case Tab::Shaders: return "Shaders";
    case Tab::Compat: return "Compat";
    case Tab::Logs: return "Logs";
    case Tab::Docs: return "Docs";
  }
  return "Home";
}

const Tab* all_tabs(std::size_t* count) {
  *count = sizeof(kTabs) / sizeof(kTabs[0]);
  return kTabs;
}

const char* preset_name(FsrPreset p) {
  switch (p) {
    case FsrPreset::Off: return "Off (bilinear fallback)";
    case FsrPreset::UltraQuality: return "Ultra Quality (1.30x)";
    case FsrPreset::Quality: return "Quality (1.50x)";
    case FsrPreset::Balanced: return "Balanced (1.70x)";
    case FsrPreset::Performance: return "Performance (2.00x)";
  }
  return "Quality (1.50x)";
}

double preset_scale(FsrPreset p) {
  switch (p) {
    case FsrPreset::Off: return 1.0;
    case FsrPreset::UltraQuality: return 1.30;
    case FsrPreset::Quality: return 1.50;
    case FsrPreset::Balanced: return 1.70;
    case FsrPreset::Performance: return 2.00;
  }
  return 1.50;
}

std::optional<FsrPreset> parse_preset(const std::string& s) {
  const std::string l = lower_of(s);
  if (l == "off" || l == "bilinear") return FsrPreset::Off;
  if (l == "ultraquality" || l == "ultra quality" || l == "ultra-quality" ||
      l == "uq")
    return FsrPreset::UltraQuality;
  if (l == "quality" || l == "q") return FsrPreset::Quality;
  if (l == "balanced" || l == "b") return FsrPreset::Balanced;
  if (l == "performance" || l == "p") return FsrPreset::Performance;
  return std::nullopt;
}

std::vector<std::string> validate_graphics(const GraphicsConfig& c) {
  std::vector<std::string> errs;
  if (c.render_w == 0 || c.render_h == 0 || c.output_w == 0 ||
      c.output_h == 0) {
    errs.push_back("extents must be non-zero");
    return errs;
  }
  if (c.render_w > kMaxExtent || c.render_h > kMaxExtent ||
      c.output_w > kMaxExtent || c.output_h > kMaxExtent) {
    errs.push_back("extents must be <= 16384");
  }
  if (c.preset == FsrPreset::Off) return errs;  // any upscale is the fallback
  const double sx = static_cast<double>(c.output_w) / c.render_w;
  const double sy = static_cast<double>(c.output_h) / c.render_h;
  // Render and output aspects must agree within ~2% (letterbox the rest).
  const double ar_r =
      static_cast<double>(c.render_w) / static_cast<double>(c.render_h);
  const double ar_o =
      static_cast<double>(c.output_w) / static_cast<double>(c.output_h);
  const double ar = ar_r > ar_o ? ar_r / ar_o : ar_o / ar_r;
  if (ar > 1.02) errs.push_back("render/output aspect mismatch (>2%)");
  const double want = preset_scale(c.preset);
  const double got = (sx + sy) * 0.5;
  double lo = want - 0.03, hi = want + 0.03;
  // Rounding up the render extent for odd outputs: allow one step down.
  if (got < lo || got > hi) {
    char b[160];
    std::snprintf(b, sizeof(b),
                  "ratio %.2fx does not match %s (want %.2fx)", got,
                  preset_name(c.preset), want);
    errs.push_back(b);
  }
  if (sx < 1.0 || sy < 1.0) errs.push_back("render larger than output (supersample)");
  return errs;
}

double effective_scale(const GraphicsConfig& c) {
  if (c.render_w == 0 || c.render_h == 0) return 0.0;
  const double sx = static_cast<double>(c.output_w) / c.render_w;
  const double sy = static_cast<double>(c.output_h) / c.render_h;
  return (sx + sy) * 0.5;
}

std::string graphics_summary(const GraphicsConfig& c) {
  char b[256];
  std::snprintf(b, sizeof(b), "%ux%u -> %ux%u (%s, eff %.2fx)", c.render_w,
                c.render_h, c.output_w, c.output_h, preset_name(c.preset),
                effective_scale(c));
  return b;
}

GraphicsConfig default_graphics() { return GraphicsConfig{}; }

const char* window_mode_name(WindowMode m) {
  switch (m) {
    case WindowMode::Windowed: return "Windowed";
    case WindowMode::Borderless: return "Borderless";
    case WindowMode::Exclusive: return "Exclusive";
  }
  return "Borderless";
}

const char* aspect_name(AspectPolicy a) {
  switch (a) {
    case AspectPolicy::Preserve: return "Preserve";
    case AspectPolicy::Stretch: return "Stretch";
    case AspectPolicy::Center: return "Center";
  }
  return "Preserve";
}

const char* upscaler_name(Upscaler u) {
  switch (u) {
    case Upscaler::Auto: return "Auto";
    case Upscaler::Off: return "Off";
    case Upscaler::Spatial: return "Spatial";
  }
  return "Auto";
}

std::optional<WindowMode> parse_window_mode(const std::string& s) {
  const std::string l = lower_of(s);
  if (l == "windowed") return WindowMode::Windowed;
  if (l == "borderless") return WindowMode::Borderless;
  if (l == "exclusive" || l == "fullscreen") return WindowMode::Exclusive;
  return std::nullopt;
}

std::optional<AspectPolicy> parse_aspect(const std::string& s) {
  const std::string l = lower_of(s);
  if (l == "preserve" || l == "letterbox") return AspectPolicy::Preserve;
  if (l == "stretch" || l == "fill") return AspectPolicy::Stretch;
  if (l == "center" || l == "integer") return AspectPolicy::Center;
  return std::nullopt;
}

std::optional<Upscaler> parse_upscaler(const std::string& s) {
  const std::string l = lower_of(s);
  if (l == "auto") return Upscaler::Auto;
  if (l == "off" || l == "direct") return Upscaler::Off;
  if (l == "spatial" || l == "linear" || l == "fallback")
    return Upscaler::Spatial;
  return std::nullopt;
}

DisplayConfig default_display() { return DisplayConfig{}; }

std::vector<std::string> validate_display(const DisplayConfig& c) {
  std::vector<std::string> errs;
  constexpr std::uint32_t kMaxDim = 16384;
  if (c.monitor.empty()) errs.push_back("monitor must be non-empty");
  auto dim_ok = [&](std::uint32_t v) { return v == 0 || (v >= 1 && v <= kMaxDim); };
  if (!dim_ok(c.window_w) || !dim_ok(c.window_h)) {
    errs.push_back("window dimensions must be 0 (auto) or 1..16384");
  }
  if (!dim_ok(c.output_w) || !dim_ok(c.output_h)) {
    errs.push_back("output dimensions must be 0 (native) or 1..16384");
  }
  if ((c.refresh_num == 0) != (c.refresh_den == 0)) {
    errs.push_back("refresh rate must be auto (0/0) or num/den");
  } else if (c.refresh_num != 0) {
    const double hz =
        static_cast<double>(c.refresh_num) / c.refresh_den;
    if (!(hz >= 1.0) || !(hz <= 480.0)) {
      errs.push_back("refresh rate must be 1..480 Hz");
    }
  }
  if (!(c.ui_scale >= 0.5) || !(c.ui_scale <= 4.0)) {
    errs.push_back("ui_scale must be 0.5..4.0");
  }
  if (c.fallback.empty()) errs.push_back("fallback mode must be non-empty");
  if (c.confirm_change &&
      !(c.revert_seconds >= 1 && c.revert_seconds <= 120)) {
    errs.push_back("revert window must be 1..120 s when confirmation is on");
  }
  // Resolution doc section 11: dynamic resolution is a later milestone.
  if (c.dynamic_res) {
    errs.push_back(
        "dynamic resolution is a later milestone (fixed modes only)");
  }
  return errs;
}

std::vector<std::string> display_notes(const DisplayConfig& c) {
  std::vector<std::string> notes;
  if (c.mode == WindowMode::Exclusive) {
    notes.push_back(
        "exclusive fullscreen is fallible (stay windowed and retry)");
  }
  if (c.aspect == AspectPolicy::Stretch) {
    notes.push_back("stretch may distort the image");
  }
  return notes;
}

std::pair<std::uint32_t, std::uint32_t> resolve_output(
    const DisplayConfig& c, std::uint32_t native_w,
    std::uint32_t native_h) {
  return {c.output_w == 0 ? native_w : c.output_w,
          c.output_h == 0 ? native_h : c.output_h};
}

std::pair<std::uint32_t, std::uint32_t> resolve_window(
    const DisplayConfig& c, std::uint32_t out_w, std::uint32_t out_h) {
  return {c.window_w == 0 ? out_w : c.window_w,
          c.window_h == 0 ? out_h : c.window_h};
}

std::string effective_display_line(const GraphicsConfig& g,
                                   const DisplayConfig& d,
                                   std::uint32_t native_w,
                                   std::uint32_t native_h) {
  const auto out = resolve_output(d, native_w, native_h);
  const auto win = resolve_window(d, out.first, out.second);
  char hz[64];
  if (d.refresh_num == 0) {
    std::snprintf(hz, sizeof(hz), "auto refresh");
  } else {
    std::snprintf(hz, sizeof(hz), "%.2f Hz (%u/%u)",
                  static_cast<double>(d.refresh_num) / d.refresh_den,
                  d.refresh_num, d.refresh_den);
  }
  char b[384];
  std::snprintf(b, sizeof(b),
                "render %ux%u -> output %ux%u, window %s %ux%u, %s, vsync %s, "
                "upscaler %s, aspect %s, ui %.2fx",
                g.render_w, g.render_h, out.first, out.second,
                window_mode_name(d.mode), win.first, win.second, hz,
                d.vsync ? "on" : "off", upscaler_name(d.upscaler),
                aspect_name(d.aspect), d.ui_scale);
  return b;
}

std::vector<std::string> validate_memory(const MemoryView& m) {
  std::vector<std::string> errs;
  if (m.windows != 4 && m.windows != 8 && m.windows != 16) {
    errs.push_back("windows must be 4, 8, or 16");
  } else if ((m.windows == 8 || m.windows == 16) && !m.heap_windows) {
    errs.push_back("8/16 windows need heap-backed windows");
  }
  if (m.total_bytes == 0) errs.push_back("total must be non-zero");
  if (m.committed_bytes > m.total_bytes && m.total_bytes != 0) {
    errs.push_back("committed exceeds total");
  }
  if (m.budget_bytes != 0 && m.usage_bytes > m.budget_bytes) {
    errs.push_back("usage over budget (refuse new work)");
  }
  if (m.pressure != "Ok" && m.pressure != "Tight" && m.pressure != "Over") {
    errs.push_back("pressure must be Ok, Tight, or Over");
  }
  return errs;
}

std::string format_bytes(std::uint64_t bytes) {
  char b[64];
  const double gib = static_cast<double>(bytes) / (1ull << 30);
  if (bytes >= (1ull << 30)) {
    std::snprintf(b, sizeof(b), "%.2f GiB", gib);
  } else if (bytes >= (1u << 20)) {
    std::snprintf(b, sizeof(b), "%.1f MiB",
                  static_cast<double>(bytes) / (1u << 20));
  } else if (bytes >= (1u << 10)) {
    std::snprintf(b, sizeof(b), "%.1f KiB",
                  static_cast<double>(bytes) / (1u << 10));
  } else {
    std::snprintf(b, sizeof(b), "%llu B",
                  static_cast<unsigned long long>(bytes));
  }
  return b;
}

std::string memory_summary(const MemoryView& m) {
  std::string s = format_bytes(m.committed_bytes) + " / " +
                  format_bytes(m.total_bytes) + " committed, " +
                  std::to_string(m.windows) + " window(s)";
  if (m.heap_windows) s += " (heap)";
  if (m.uma_base != 0) {
    char b[32];
    std::snprintf(b, sizeof(b), " base 0x%llX",
                  static_cast<unsigned long long>(m.uma_base));
    s += b;
  }
  s += ", pressure " + m.pressure;
  if (m.budget_bytes != 0) {
    s += " (usage " + format_bytes(m.usage_bytes) + " / budget " +
         format_bytes(m.budget_bytes) + ")";
  }
  return s;
}

std::string pressure_for(const BudgetSample& s, double hysteresis) {
  if (!(hysteresis >= 0.0) || !(hysteresis <= 0.25)) hysteresis = 0.05;
  if (s.budget_bytes == 0) return "Tight";  // no sampler data: hold work
  const double m = static_cast<double>(s.budget_bytes) * hysteresis;
  const std::uint64_t margin = (m >= 1.0) ? static_cast<std::uint64_t>(m) : 0;
  const std::uint64_t tight_line =
      s.budget_bytes >= margin ? s.budget_bytes - margin : 0;
  if (s.usage_bytes > s.budget_bytes) return "Over";
  if (s.usage_bytes >= tight_line) return "Tight";
  return "Ok";
}

MemoryView memory_from_sample(const MemoryView& base, const BudgetSample& s) {
  MemoryView m = base;
  m.budget_bytes = s.budget_bytes;
  m.usage_bytes = s.usage_bytes;
  m.pressure = pressure_for(s);
  return m;
}

std::vector<std::string> validate_uma_layout(unsigned windows,
                                             bool heap_windows,
                                             std::uint64_t base,
                                             std::uint64_t total_bytes) {
  std::vector<std::string> errs;
  // sb_uma constants: GRAIN 64 KiB, MAX_SIZE 4096 MiB - 64 KiB, WINDOW 4 GiB.
  constexpr std::uint64_t kGrain = 0x10000ull;
  constexpr std::uint64_t kMaxSize = (4096ull << 20u) - kGrain;
  constexpr std::uint64_t kWindow = 1ull << 32u;
  if (windows != 4 && windows != 8 && windows != 16) {
    errs.push_back("windows must be 4, 8, or 16");
  } else if ((windows == 8 || windows == 16) && !heap_windows) {
    errs.push_back("8/16 windows need heap-backed windows");
  }
  if (base % kWindow != 0) errs.push_back("base must be a multiple of 4 GiB");
  if (total_bytes == 0) {
    errs.push_back("total must be non-zero");
  } else {
    if (total_bytes % kGrain != 0)
      errs.push_back("total must be a multiple of 64 KiB");
    if (windows == 4 || windows == 8 || windows == 16) {
      const std::uint64_t cap =
          static_cast<std::uint64_t>(windows) * kMaxSize;
      if (total_bytes > cap) errs.push_back("total exceeds windows * MAX_SIZE");
    }
  }
  return errs;
}

namespace {

int pressure_rank(const std::string& p) {
  if (p == "Over") return 2;
  if (p == "Tight") return 1;
  return 0;
}

}  // namespace

BudgetSample feed_sample_for(const AdapterFeed& f) {
  if (f.uma || !f.has_non_local) return f.local;
  const int rl = pressure_rank(pressure_for(f.local));
  const int rn = pressure_rank(pressure_for(f.non_local));
  if (rn != rl) return rn > rl ? f.non_local : f.local;
  // Same pressure: keep the pool holding more usage (deterministic).
  return f.non_local.usage_bytes > f.local.usage_bytes ? f.non_local
                                                       : f.local;
}

MemoryView memory_from_feed(const MemoryView& base, const AdapterFeed& f) {
  return memory_from_sample(base, feed_sample_for(f));
}

std::string feed_summary(const AdapterFeed& f) {
  auto pool_text = [](const char* name, const BudgetSample& s) {
    std::string p = pressure_for(s);
    if (s.budget_bytes == 0) return std::string(name) + " " + p + " (budget unknown)";
    return std::string(name) + " " + p + " (usage " + format_bytes(s.usage_bytes) +
           " / budget " + format_bytes(s.budget_bytes) + ")";
  };
  if (f.uma || !f.has_non_local) return std::string("UMA ") + pool_text("local", f.local);
  const BudgetSample w = feed_sample_for(f);
  const std::string wp = pressure_for(w);
  return std::string("discrete worst=") + wp + " [" + pool_text("local", f.local) +
         ", " + pool_text("non-local", f.non_local) + "]";
}

// ---- Shader blobs (sb_dxbc / sb_rdna mirrors) ----

namespace {

std::uint32_t rd32le(const std::uint8_t* p) {
  return static_cast<std::uint32_t>(p[0]) |
         (static_cast<std::uint32_t>(p[1]) << 8u) |
         (static_cast<std::uint32_t>(p[2]) << 16u) |
         (static_cast<std::uint32_t>(p[3]) << 24u);
}

bool has_magic(const std::uint8_t* bytes, std::size_t n, const char* magic,
               std::size_t m) {
  if (m == 0 || n < m) return false;
  for (std::size_t i = 0; i + m <= n; ++i) {
    bool eq = true;
    for (std::size_t k = 0; k < m; ++k) {
      if (bytes[i + k] != static_cast<std::uint8_t>(magic[k])) {
        eq = false;
        break;
      }
    }
    if (eq) return true;
  }
  return false;
}

// sb_dxbc KNOWN_PARTS mirror (fourcc facts from the sb_dxbc header).
bool is_known_fourcc(const std::string& cc) {
  static const char* kKnown[] = {
      "DXIL", "SHEX", "SHDR", "ISGN", "OSGN", "ISG1", "OSG1", "PSG1",
      "PCSG", "PSV0", "RTS0", "STAT", "ILDB", "ILDN", "HASH", "SFI0",
      "RDEF", "SPDB", "PRIV", "VERS", "SRCI", "PDBI", "OSG5", "IFCE",
      "RDAT", "MESH"};
  for (const char* k : kKnown) {
    if (cc == k) return true;
  }
  return false;
}

struct DxbcPart {
  std::string fourcc;
  std::size_t offset = 0;  // payload offset
  std::size_t size = 0;
};

// sb_dxbc::parse_container mirror: magic, len >= 32, count 1..64, offset
// table inside the blob, per-part header + payload bounds.
bool parse_dxbc_parts(const std::uint8_t* bytes, std::size_t count,
                      std::vector<DxbcPart>* out) {
  if (bytes == nullptr && count != 0) return false;
  if (count < 32 || !(count >= 4 && bytes[0] == 'D' && bytes[1] == 'X' &&
                      bytes[2] == 'B' && bytes[3] == 'C'))
    return false;
  const std::size_t nparts = rd32le(bytes + 28);
  if (nparts == 0 || nparts > 64) return false;
  if (32 + nparts * 4 > count) return false;
  std::vector<DxbcPart> parts;
  for (std::size_t i = 0; i < nparts; ++i) {
    const std::size_t off = rd32le(bytes + 32 + i * 4);
    if (off + 8 > count) return false;
    const std::size_t size = rd32le(bytes + off + 4);
    if (off + 8 + size < off + 8 || off + 8 + size > count) return false;
    std::string cc;
    for (int k = 0; k < 4; ++k) {
      const unsigned char c = bytes[off + static_cast<std::size_t>(k)];
      cc.push_back((c >= 0x21 && c <= 0x7E) ? static_cast<char>(c) : '?');
    }
    parts.push_back(DxbcPart{cc, off + 8, size});
  }
  *out = std::move(parts);
  return true;
}

}  // namespace

std::uint64_t count_rdna_programs(const std::uint8_t* bytes,
                                  std::size_t count) {
  if (bytes == nullptr) return 0;
  constexpr std::uint32_t kEndPgm = 0xBF810000u;
  std::uint64_t n = 0;
  for (std::size_t i = 0; i + 4 <= count; ++i) {
    if (rd32le(bytes + i) == kEndPgm) ++n;
  }
  return n;
}

BlobView analyze_blob(const std::string& id, const std::uint8_t* bytes,
                      std::size_t count, const std::string& stage_hint) {
  BlobView v;
  v.id = id;
  v.stage = stage_hint.empty() ? "?" : stage_hint;
  v.bytes = (bytes == nullptr) ? 0 : count;
  if (bytes == nullptr || count == 0) {
    v.kind = "empty";
    v.status = "bad (empty)";
    return v;
  }
  std::vector<DxbcPart> parts;
  if (parse_dxbc_parts(bytes, count, &parts)) {
    bool has_dxil = false, has_shex = false, has_shdr = false,
         has_rts0 = false, all_known = true;
    const DxbcPart* dxil = nullptr;
    for (const auto& p : parts) {
      has_dxil |= (p.fourcc == "DXIL");
      has_shex |= (p.fourcc == "SHEX");
      has_shdr |= (p.fourcc == "SHDR");
      has_rts0 |= (p.fourcc == "RTS0");
      all_known &= is_known_fourcc(p.fourcc);
      if (dxil == nullptr && p.fourcc == "DXIL") dxil = &p;
    }
    if (has_dxil && dxil != nullptr) {
      const std::uint8_t* d = bytes + dxil->offset;
      v.kind = (has_magic(d, dxil->size, "XDAT", 4) &&
                has_magic(d, dxil->size, "NOBC", 4))
                   ? "xbox-native"
                   : "dxil";
    } else if (has_shex || has_shdr) {
      v.kind = "dxbc";
    } else if (has_rts0 && all_known) {
      v.kind = "dxbc";
    } else {
      v.kind = "container-unknown";
    }
    v.status = "queued (" + v.kind + ")";
    return v;
  }
  if (count >= 4 && bytes[0] == 0x7Fu && bytes[1] == 'E' &&
      bytes[2] == 'L' && bytes[3] == 'F') {
    v.kind = "elf";
    v.status = "queued (elf)";
    return v;
  }
  const std::uint64_t n = count_rdna_programs(bytes, count);
  if (n > 0) {
    v.kind = "rdna2-raw";
    v.programs = n;
    v.status = "queued (rdna2-raw)";
    return v;
  }
  v.kind = "unknown";
  v.status = "unknown-kind";
  return v;
}

ShaderRow row_from_blob(const BlobView& v) {
  ShaderRow r;
  r.id = v.id;
  r.stage = v.stage;
  r.status = v.status;
  r.ms = 0;
  r.kind = v.kind;
  r.bytes = v.bytes;
  return r;
}

std::uint64_t fnv1a64(const std::uint8_t* bytes, std::size_t count) {
  std::uint64_t hash = 14695981039346656037ull;
  if (bytes == nullptr) return hash;
  for (std::size_t i = 0; i < count; ++i) {
    hash ^= bytes[i];
    hash *= 1099511628211ull;
  }
  return hash;
}

std::string demo_key16(const std::uint8_t* bytes, std::size_t count) {
  static constexpr char kDigits[] = "0123456789abcdef";
  std::uint64_t v = fnv1a64(bytes, count);
  std::string out(16, '0');
  for (int i = 15; i >= 0; --i) {
    out[static_cast<std::size_t>(i)] = kDigits[v & 0xF];
    v >>= 4;
  }
  return out;
}

std::string demo_key16(const std::string& text) {
  return demo_key16(reinterpret_cast<const std::uint8_t*>(text.data()),
                    text.size());
}

std::vector<std::string> extract_dll_names(const std::uint8_t* bytes,
                                           std::size_t count) {
  std::vector<std::string> out;
  if (bytes == nullptr) return out;
  constexpr std::size_t kCap = 64;
  std::string cur;
  bool overlong = false;
  auto flush = [&]() {
    if (!overlong && cur.size() >= 5 && cur.size() <= 64) {
      const std::size_t n = cur.size();
      if (cur[n - 4] == '.' && (cur[n - 3] == 'd' || cur[n - 3] == 'D') &&
          (cur[n - 2] == 'l' || cur[n - 2] == 'L') &&
          (cur[n - 1] == 'l' || cur[n - 1] == 'L')) {
        for (const auto& e : out) {
          if (e.size() != cur.size()) continue;
          bool eq = true;
          for (std::size_t k = 0; k < e.size(); ++k) {
            if (std::tolower(static_cast<unsigned char>(e[k])) !=
                std::tolower(static_cast<unsigned char>(cur[k]))) {
              eq = false;
              break;
            }
          }
          if (eq) {
            cur.clear();
            return;
          }
        }
        out.push_back(cur);
      }
    }
    cur.clear();
    overlong = false;
  };
  auto allowed = [](unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
  };
  for (std::size_t i = 0; i < count && out.size() < kCap; ++i) {
    const unsigned char c = bytes[i];
    if (allowed(c)) {
      if (!overlong) {
        if (cur.size() < 64) {
          cur.push_back(static_cast<char>(c));
        } else {
          // Overlong token: cannot be a valid name; discard the whole run.
          overlong = true;
          cur.clear();
        }
      }
    } else {
      flush();
      if (out.size() >= kCap) break;
    }
  }
  flush();
  return out;
}

bool is_shader_candidate_name(const std::string& path,
                              std::uint64_t size_bytes) {
  // Shell read cap: entries larger than this are never opened.
  constexpr std::uint64_t kReadCap = 16ull << 20u;
  if (path.empty() || size_bytes > kReadCap) return false;
  std::size_t dot = std::string::npos;
  for (std::size_t i = path.size(); i > 0; --i) {
    const char c = path[i - 1];
    if (c == '/' || c == '\\') break;
    if (c == '.' && dot == std::string::npos) dot = i - 1;
  }
  if (dot == std::string::npos) return false;
  std::string ext;
  for (std::size_t i = dot; i < path.size(); ++i) {
    char c = path[i];
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    ext.push_back(c);
  }
  return ext == ".cso" || ext == ".dxil" || ext == ".dxbc" ||
         ext == ".bin" || ext == ".sbcs";
}

std::string shader_id_from_relative(const std::string& rel) {
  std::string o = rel;
  for (auto& c : o) {
    if (c == '\\') c = '/';
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return o;
}
std::string shader_job_summary(const ShaderJob& job) {
  if (job.rows.empty()) return "0 rows";
  std::uint64_t cached = 0;
  std::uint64_t total_bytes = 0;
  std::vector<std::pair<std::string, std::uint64_t>> kinds;
  for (const auto& r : job.rows) {
    if (!r.key.empty()) ++cached;
    total_bytes += r.bytes;
    const std::string k = r.kind.empty() ? "synthetic" : r.kind;
    bool found = false;
    for (auto& e : kinds) {
      if (e.first == k) {
        ++e.second;
        found = true;
        break;
      }
    }
    if (!found) kinds.push_back({k, 1});
  }
  for (std::size_t i = 0; i < kinds.size(); ++i) {
    for (std::size_t j = i + 1; j < kinds.size(); ++j) {
      if (kinds[j].first < kinds[i].first) {
        auto tmp = kinds[i];
        kinds[i] = kinds[j];
        kinds[j] = tmp;
      }
    }
  }
  char head[128];
  std::snprintf(head, sizeof(head), "%llu row(s), %llu cached, %s total",
                static_cast<unsigned long long>(job.rows.size()),
                static_cast<unsigned long long>(cached),
                format_bytes(total_bytes).c_str());
  std::string out = head;
  out += " [";
  for (std::size_t i = 0; i < kinds.size(); ++i) {
    if (i != 0) out += ", ";
    out += kinds[i].first;
    out += " x";
    char nb[32];
    std::snprintf(nb, sizeof(nb), "%llu", static_cast<unsigned long long>(kinds[i].second));
    out += nb;
  }
  out += "]";
  return out;
}

std::optional<double> shader_prepare_fraction(const ShaderJob& job) {
  const std::uint64_t denom =
      job.total > job.rows.size() ? job.total : job.rows.size();
  if (denom == 0) return std::nullopt;
  std::uint64_t labeled = 0;
  for (const auto& r : job.rows) {
    if (!r.key.empty()) ++labeled;
  }
  return static_cast<double>(labeled) / static_cast<double>(denom);
}

std::optional<std::uint32_t> effective_frame_interval_us(
    std::uint32_t requested_us, bool has_override, std::uint32_t override_us) {
  // sb_frame::effective_clock_interval_us mirror (min + 1000 us floor).
  if (requested_us == 0) return std::nullopt;
  if (!has_override) return requested_us;
  if (override_us == 0) return std::nullopt;
  const std::uint32_t v =
      override_us < requested_us ? override_us : requested_us;
  return v < 1000 ? 1000 : v;
}

bool frame_interval_valid(std::uint32_t len_us, bool high_refresh) {
  // sb_frame::interval_valid mirror.
  auto near = [&](std::uint32_t base, std::uint32_t span) {
    return (len_us > base ? len_us - base : base - len_us) <= span;
  };
  if (near(8333, 9) || near(25000, 25)) return high_refresh;
  return near(16667, 16) || near(33333, 34) || near(50000, 49) ||
         near(66667, 67);
}

std::string frame_line_for_interval(std::uint32_t len_us, bool high_refresh) {
  auto near = [&](std::uint32_t base, std::uint32_t span) {
    return (len_us > base ? len_us - base : base - len_us) <= span;
  };
  const char* hz = nullptr;
  if (near(8333, 9))
    hz = "120 Hz";
  else if (near(16667, 16))
    hz = "60 Hz";
  else if (near(25000, 25))
    hz = "40 Hz";
  else if (near(33333, 34))
    hz = "30 Hz";
  else if (near(50000, 49))
    hz = "20 Hz";
  else if (near(66667, 67))
    hz = "15 Hz";
  char b[128];
  if (hz != nullptr) {
    if (frame_interval_valid(len_us, high_refresh)) {
      std::snprintf(b, sizeof(b), "%s (%u us)", hz, len_us);
    } else {
      std::snprintf(b, sizeof(b), "%s (%u us) [needs >=120 Hz display]", hz,
                    len_us);
    }
    return b;
  }
  const double hz_f =
      len_us == 0 ? 0.0 : 1000000.0 / static_cast<double>(len_us);
  if (frame_interval_valid(len_us, high_refresh)) {
    std::snprintf(b, sizeof(b), "%.2f Hz (%u us)", hz_f, len_us);
  } else {
    std::snprintf(b, sizeof(b), "%.2f Hz (%u us) [non-standard interval]",
                    hz_f, len_us);
  }
  return b;
}

std::string frame_line_for_cap(std::uint32_t cap_us) {
  if (cap_us == 0) return "uncapped (no frame cap)";
  // The shell's frame cap overrides the 60 Hz default request.
  auto eff = effective_frame_interval_us(16667, true, cap_us);
  if (!eff.has_value()) return "uncapped (no frame cap)";
  return frame_line_for_interval(eff.value(), false);
}

const std::vector<DocPage>& all_docs() {
  static const std::vector<DocPage> kDocs = {
      {"readme", "README",
       "SeriesBridge is unofficial compatibility research. Game folders stay "
       "read-only; reports and caches go to the data root. No title boots "
       "in this scaffold; nothing here circumvents DRM or packages."},
      {"plan", "Development plan (M0-M8)",
       "M0 target manifest + legal boundary. M1 launcher shell, IPC, "
       "scanner (this page). M2+ loader, memory, shaders, services, "
       "polish. The native C++20 tree under src/cpp is the M1-M2 target."},
      {"legal", "Legal boundary",
       "Supply only files you lawfully own through an authorized process. "
       "No firmware, keys, SDK material, or game redistribution. Full "
       "paths and dumps never leave the machine; diagnostics export names "
       "only."},
      {"graphics", "Graphics rules",
       "Flip-model swap chains only; buffer set fixed for life; resize "
       "drains GPU work first. Windowed/borderless first; exclusive can "
       "fail (stay windowed and retry). Render vs output resolution are "
       "separate; temporal upscalers need motion/depth/exposure/jitter."},
      {"memory", "Memory rules",
       "Classify, budget and stream: the GPU cannot page-fault, so touch "
       "must be resident. Budget fluctuates (QueryVideoMemoryInfo); a "
       "reservation never raises it. Over budget: freeze or creation "
       "failure — refuse new work first. 16 GiB lazy guest space."},
      {"shaders", "Shader pipeline",
       "Validate, decode, IR, HLSL, cache key (SHA-256 of HLSL + "
       "translator/DXC versions). DXBC containers parsed checked; RDNA2 "
       "programs split at S_ENDPGM; console opcodes decoded per AMD ISA."},
  };
  return kDocs;
}

std::optional<std::string> doc_body(const std::string& slug) {
  for (const auto& d : all_docs()) {
    if (d.slug == slug) return d.body;
  }
  return std::nullopt;
}

std::vector<std::string> validate_settings(const Settings& s) {
  std::vector<std::string> errs;
  if (s.data_root.empty()) errs.push_back("data root must be non-empty");
  if (s.present != "on" && s.present != "off")
    errs.push_back("present must be on or off");
  return errs;
}

std::string title_label(const TitleEntry& t) {
  std::string out = t.name + "  [" + t.root + "]";
  if (!t.exe.empty()) {
    out += "  (" + t.exe + ")";
  }
  if (!t.note.empty()) {
    out += " \u2014 " + t.note;
  }
  if (t.files != 0 || t.bytes != 0) {
    out += "  [" + std::to_string(t.files) + " files, " +
           format_bytes(t.bytes) + "]";
  }
  return out;
}

AppModel::AppModel() {
  settings_.data_root = "%LOCALAPPDATA%/SeriesBridge";
}

void AppModel::select_tab(Tab t) { tab_ = t; }

bool AppModel::add_title(TitleEntry e) {
  if (find(e.root) != nullptr) return false;
  if (e.name.empty()) e.name = e.root;
  titles_.push_back(std::move(e));
  return true;
}

bool AppModel::remove_title(const std::string& root) {
  for (auto it = titles_.begin(); it != titles_.end(); ++it) {
    if (it->root == root) {
      titles_.erase(it);
      if (selected_.has_value() && selected_.value() == root) {
        selected_.reset();
      }
      for (auto s = scans_.begin(); s != scans_.end(); ++s) {
        if (s->title_root == root) {
          scans_.erase(s);
          break;
        }
      }
      for (auto j = shader_jobs_.begin(); j != shader_jobs_.end(); ++j) {
        if (j->title_root == root) {
          shader_jobs_.erase(j);
          break;
        }
      }
      return true;
    }
  }
  return false;
}

bool AppModel::select_title(const std::string& root) {
  if (find(root) == nullptr) return false;
  selected_ = root;
  return true;
}

bool AppModel::set_title_scan_result(const std::string& root,
                                     std::uint64_t files, std::uint64_t bytes,
                                     const std::string& exe,
                                     const std::string& note) {
  TitleEntry* t = find(root);
  if (t == nullptr) return false;
  t->files = files;
  t->bytes = bytes;
  if (!exe.empty()) t->exe = exe;
  if (!note.empty()) t->note = note;
  return true;
}

bool AppModel::set_title_identity(const std::string& root,
                                  const std::string& exe,
                                  const std::string& display_name,
                                  const std::string& identity) {
  TitleEntry* t = find(root);
  if (t == nullptr) return false;
  if (!exe.empty()) t->exe = exe;
  if (!display_name.empty()) t->display_name = display_name;
  if (!identity.empty()) t->identity = identity;
  return true;
}

bool AppModel::set_title_profile(const std::string& root,
                                 const GraphicsConfig& g,
                                 const DisplayConfig& d) {
  if (find(root) == nullptr) return false;
  for (auto& p : profiles_) {
    if (p.root == root) {
      p.graphics = g;
      p.display = d;
      return true;
    }
  }
  profiles_.push_back(TitleProfile{root, g, d});
  return true;
}

bool AppModel::clear_title_profile(const std::string& root) {
  for (auto it = profiles_.begin(); it != profiles_.end(); ++it) {
    if (it->root == root) {
      profiles_.erase(it);
      return true;
    }
  }
  return true;  // no override stored: already at globals
}

std::optional<AppModel::TitleProfile> AppModel::profile_for(
    const std::string& root) const {
  for (const auto& p : profiles_) {
    if (p.root == root) return p;
  }
  return std::nullopt;
}

GraphicsConfig AppModel::effective_graphics_for(
    const std::string& root) const {
  const auto p = profile_for(root);
  return p.has_value() ? p->graphics : graphics_;
}

DisplayConfig AppModel::effective_display_for(
    const std::string& root) const {
  const auto p = profile_for(root);
  return p.has_value() ? p->display : display_;
}

void AppModel::reset_panels_to_defaults() {
  graphics_ = default_graphics();
  display_ = default_display();
  memory_ = MemoryView{};
  settings_.data_root = "%LOCALAPPDATA%/SeriesBridge";
  settings_.present = "on";
  settings_.frame_cap_us = 0;
  frame_line_ = "not run";
  dstorage_line_ = "not run";
}

std::string escape_config_value(const std::string& v) {
  std::string o;
  for (char c : v) {
    switch (c) {
      case '\\': o += "\\\\"; break;
      case '\n': o += "\\n"; break;
      case '\r': o += "\\r"; break;
      case '=': o += "\\="; break;
      default: o += c; break;
    }
  }
  return o;
}

namespace {

// Unescape one snapshot value; nullopt on a dangling/trailing backslash or
// an unknown escape (strict: the writer only emits the four forms above).
std::optional<std::string> unescape_config_value(const std::string& v) {
  std::string o;
  for (std::size_t i = 0; i < v.size(); ++i) {
    if (v[i] != '\\') {
      o += v[i];
      continue;
    }
    if (i + 1 >= v.size()) return std::nullopt;
    switch (v[i + 1]) {
      case '\\': o += '\\'; break;
      case 'n': o += '\n'; break;
      case 'r': o += '\r'; break;
      case '=': o += '='; break;
      default: return std::nullopt;
    }
    ++i;
  }
  return o;
}

const char* preset_token(FsrPreset p) {
  switch (p) {
    case FsrPreset::Off: return "off";
    case FsrPreset::UltraQuality: return "ultraquality";
    case FsrPreset::Quality: return "quality";
    case FsrPreset::Balanced: return "balanced";
    case FsrPreset::Performance: return "performance";
  }
  return "quality";
}

bool is_known_global_key(const std::string& k) {
  static const char* kKeys[] = {
      "settings.data_root", "settings.present", "settings.frame_cap_us",
      "graphics.render_w", "graphics.render_h", "graphics.output_w",
      "graphics.output_h", "graphics.preset", "display.monitor",
      "display.mode", "display.window_w", "display.window_h",
      "display.output_w", "display.output_h", "display.refresh_num",
      "display.refresh_den", "display.vsync", "display.confirm_change",
      "display.revert_seconds", "display.fallback", "display.upscaler",
      "display.aspect", "display.ui_scale", "display.dynamic_res",
      "profile_count"};
  for (const char* known : kKeys) {
    if (k == known) return true;
  }
  return false;
}

bool is_known_profile_field(const std::string& f) {
  static const char* kFields[] = {"root",
                                  "graphics.render_w",
                                  "graphics.render_h",
                                  "graphics.output_w",
                                  "graphics.output_h",
                                  "graphics.preset",
                                  "display.monitor",
                                  "display.mode",
                                  "display.window_w",
                                  "display.window_h",
                                  "display.output_w",
                                  "display.output_h",
                                  "display.refresh_num",
                                  "display.refresh_den",
                                  "display.vsync",
                                  "display.confirm_change",
                                  "display.revert_seconds",
                                  "display.fallback",
                                  "display.upscaler",
                                  "display.aspect",
                                  "display.ui_scale",
                                  "display.dynamic_res"};
  for (const char* known : kFields) {
    if (f == known) return true;
  }
  return false;
}

void append_u32(std::string* out, const char* key, std::uint32_t v) {
  char b[64];
  std::snprintf(b, sizeof(b), "%s=%u\n", key, v);
  *out += b;
}

}  // namespace

std::string AppModel::export_config_text() const {
  std::string o = std::string(kGuiConfigMagic) + " 1\n";
  o += "settings.data_root=" + escape_config_value(settings_.data_root) + "\n";
  o += "settings.present=" + escape_config_value(settings_.present) + "\n";
  append_u32(&o, "settings.frame_cap_us", settings_.frame_cap_us);
  append_u32(&o, "graphics.render_w", graphics_.render_w);
  append_u32(&o, "graphics.render_h", graphics_.render_h);
  append_u32(&o, "graphics.output_w", graphics_.output_w);
  append_u32(&o, "graphics.output_h", graphics_.output_h);
  o += std::string("graphics.preset=") + preset_token(graphics_.preset) + "\n";
  o += "display.monitor=" + escape_config_value(display_.monitor) + "\n";
  o += std::string("display.mode=") + window_mode_name(display_.mode) + "\n";
  append_u32(&o, "display.window_w", display_.window_w);
  append_u32(&o, "display.window_h", display_.window_h);
  append_u32(&o, "display.output_w", display_.output_w);
  append_u32(&o, "display.output_h", display_.output_h);
  append_u32(&o, "display.refresh_num", display_.refresh_num);
  append_u32(&o, "display.refresh_den", display_.refresh_den);
  o += std::string("display.vsync=") + (display_.vsync ? "1" : "0") + "\n";
  o += std::string("display.confirm_change=") +
       (display_.confirm_change ? "1" : "0") + "\n";
  append_u32(&o, "display.revert_seconds", display_.revert_seconds);
  o += "display.fallback=" + escape_config_value(display_.fallback) + "\n";
  o += std::string("display.upscaler=") + upscaler_name(display_.upscaler) + "\n";
  o += std::string("display.aspect=") + aspect_name(display_.aspect) + "\n";
  {
    char b[64];
    std::snprintf(b, sizeof(b), "display.ui_scale=%.6g\n", display_.ui_scale);
    o += b;
  }
  o += std::string("display.dynamic_res=") +
       (display_.dynamic_res ? "1" : "0") + "\n";
  {
    char b[64];
    std::snprintf(b, sizeof(b), "profile_count=%llu\n",
                  static_cast<unsigned long long>(profiles_.size()));
    o += b;
  }
  for (std::size_t i = 0; i < profiles_.size(); ++i) {
    char pre[64];
    std::snprintf(pre, sizeof(pre), "profile.%llu.",
                  static_cast<unsigned long long>(i));
    const auto& p = profiles_[i];
    const auto& g = p.graphics;
    const auto& d = p.display;
    o += pre + std::string("root=") + escape_config_value(p.root) + "\n";
    o += pre + "graphics.render_w=" + std::to_string(g.render_w) + "\n";
    o += pre + "graphics.render_h=" + std::to_string(g.render_h) + "\n";
    o += pre + "graphics.output_w=" + std::to_string(g.output_w) + "\n";
    o += pre + "graphics.output_h=" + std::to_string(g.output_h) + "\n";
    o += pre + std::string("graphics.preset=") + preset_token(g.preset) + "\n";
    o += pre + std::string("display.monitor=") +
         escape_config_value(d.monitor) + "\n";
    o += pre + std::string("display.mode=") + window_mode_name(d.mode) + "\n";
    o += pre + "display.window_w=" + std::to_string(d.window_w) + "\n";
    o += pre + "display.window_h=" + std::to_string(d.window_h) + "\n";
    o += pre + "display.output_w=" + std::to_string(d.output_w) + "\n";
    o += pre + "display.output_h=" + std::to_string(d.output_h) + "\n";
    o += pre + "display.refresh_num=" + std::to_string(d.refresh_num) + "\n";
    o += pre + "display.refresh_den=" + std::to_string(d.refresh_den) + "\n";
    o += pre + std::string("display.vsync=") + (d.vsync ? "1" : "0") + "\n";
    o += pre + std::string("display.confirm_change=") +
         (d.confirm_change ? "1" : "0") + "\n";
    o += pre + "display.revert_seconds=" + std::to_string(d.revert_seconds) +
         "\n";
    o += pre + std::string("display.fallback=") +
         escape_config_value(d.fallback) + "\n";
    o += pre + std::string("display.upscaler=") + upscaler_name(d.upscaler) +
         "\n";
    o += pre + std::string("display.aspect=") + aspect_name(d.aspect) + "\n";
    {
      char b[64];
      std::snprintf(b, sizeof(b), "%.6g", d.ui_scale);
      o += pre + std::string("display.ui_scale=") + b + "\n";
    }
    o += pre + std::string("display.dynamic_res=") +
         (d.dynamic_res ? "1" : "0") + "\n";
  }
  return o;
}

ValueOr<AppModel::ConfigImport> AppModel::import_config_text(
    const std::string& text) {
  ConfigImport out;
  std::vector<std::string> lines;
  {
    std::string cur;
    for (char c : text) {
      if (c == '\n') {
        lines.push_back(cur);
        cur.clear();
      } else {
        cur += c;
      }
    }
    lines.push_back(cur);
    for (auto& l : lines) {
      if (!l.empty() && l.back() == '\r') l.pop_back();
    }
  }
  if (lines.size() == 1 && lines[0].empty()) {
    return ValueOr<ConfigImport>::Err("empty config text");
  }
  const std::size_t magic_len = std::string(kGuiConfigMagic).size();
  const std::string& head = lines[0];
  if (head.size() <= magic_len ||
      head.compare(0, magic_len, kGuiConfigMagic) != 0 ||
      head[magic_len] != ' ') {
    return ValueOr<ConfigImport>::Err(
        "not a SeriesBridge GUI config (bad magic line)");
  }
  std::uint32_t ver = 0;
  if (!parse_u32_strict(head.substr(magic_len + 1), &ver)) {
    return ValueOr<ConfigImport>::Err("bad schema version in magic line");
  }
  if (ver != static_cast<std::uint32_t>(kGuiConfigSchema)) {
    char b[128];
    std::snprintf(b, sizeof(b),
                  "unsupported config schema %u (this build reads %d)", ver,
                  kGuiConfigSchema);
    return ValueOr<ConfigImport>::Err(b);
  }
  std::vector<std::pair<std::string, std::string>> kv;
  for (std::size_t li = 1; li < lines.size(); ++li) {
    const std::string& ln = lines[li];
    if (ln.empty() || ln[0] == '#') continue;
    const std::size_t eq = ln.find('=');
    if (eq == std::string::npos) {
      out.warnings.push_back("ignored malformed line " +
                             std::to_string(li + 1));
      continue;
    }
    const std::string k = ln.substr(0, eq);
    const std::string v = ln.substr(eq + 1);
    bool dup = false;
    for (auto& e : kv) {
      if (e.first == k) {
        e.second = v;
        dup = true;
        break;
      }
    }
    if (dup) {
      out.warnings.push_back("duplicate key '" + k + "' (last wins)");
    } else {
      kv.push_back({k, v});
    }
  }
  auto lookup = [&](const std::string& k) -> const std::string* {
    for (const auto& e : kv) {
      if (e.first == k) return &e.second;
    }
    return nullptr;
  };
  Settings st;
  st.data_root = "%LOCALAPPDATA%/SeriesBridge";
  st.present = "on";
  st.frame_cap_us = 0;
  GraphicsConfig g = default_graphics();
  DisplayConfig d = default_display();
  std::string error;
  auto u32_field = [&](const char* key, std::uint32_t* dst) {
    if (!error.empty()) return;
    if (const std::string* v = lookup(key)) {
      if (!parse_u32_strict(*v, dst)) {
        error = "bad value for '" + std::string(key) + "': '" + *v + "'";
      }
    }
  };
  auto flag_field = [&](const char* key, bool* dst) {
    if (!error.empty()) return;
    if (const std::string* v = lookup(key)) {
      if (!parse_flag01(*v, dst)) {
        error = "bad value for '" + std::string(key) + "': '" + *v +
                "' (want 0/1)";
      }
    }
  };
  auto text_field = [&](const char* key, std::string* dst) {
    if (!error.empty()) return;
    if (const std::string* v = lookup(key)) {
      auto u = unescape_config_value(*v);
      if (!u.has_value()) {
        error = "bad escape in '" + std::string(key) + "'";
      } else {
        *dst = *u;
      }
    }
  };
  text_field("settings.data_root", &st.data_root);
  text_field("settings.present", &st.present);
  u32_field("settings.frame_cap_us", &st.frame_cap_us);
  u32_field("graphics.render_w", &g.render_w);
  u32_field("graphics.render_h", &g.render_h);
  u32_field("graphics.output_w", &g.output_w);
  u32_field("graphics.output_h", &g.output_h);
  if (error.empty()) {
    if (const std::string* v = lookup("graphics.preset")) {
      auto p = parse_preset(*v);
      if (!p.has_value()) {
        error = "bad value for 'graphics.preset': '" + *v + "'";
      } else {
        g.preset = *p;
      }
    }
  }
  text_field("display.monitor", &d.monitor);
  if (error.empty()) {
    if (const std::string* v = lookup("display.mode")) {
      auto m = parse_window_mode(*v);
      if (!m.has_value()) {
        error = "bad value for 'display.mode': '" + *v + "'";
      } else {
        d.mode = *m;
      }
    }
  }
  u32_field("display.window_w", &d.window_w);
  u32_field("display.window_h", &d.window_h);
  u32_field("display.output_w", &d.output_w);
  u32_field("display.output_h", &d.output_h);
  u32_field("display.refresh_num", &d.refresh_num);
  u32_field("display.refresh_den", &d.refresh_den);
  flag_field("display.vsync", &d.vsync);
  flag_field("display.confirm_change", &d.confirm_change);
  u32_field("display.revert_seconds", &d.revert_seconds);
  text_field("display.fallback", &d.fallback);
  if (error.empty()) {
    if (const std::string* v = lookup("display.upscaler")) {
      auto u = parse_upscaler(*v);
      if (!u.has_value()) {
        error = "bad value for 'display.upscaler': '" + *v + "'";
      } else {
        d.upscaler = *u;
      }
    }
  }
  if (error.empty()) {
    if (const std::string* v = lookup("display.aspect")) {
      auto a = parse_aspect(*v);
      if (!a.has_value()) {
        error = "bad value for 'display.aspect': '" + *v + "'";
      } else {
        d.aspect = *a;
      }
    }
  }
  if (error.empty()) {
    if (const std::string* v = lookup("display.ui_scale")) {
      double x = 0;
      if (!parse_double_strict(*v, &x)) {
        error = "bad value for 'display.ui_scale': '" + *v + "'";
      } else {
        d.ui_scale = x;
      }
    }
  }
  flag_field("display.dynamic_res", &d.dynamic_res);
  std::uint32_t profile_count = 0;
  if (error.empty()) {
    if (const std::string* v = lookup("profile_count")) {
      if (!parse_u32_strict(*v, &profile_count) || profile_count > 4096) {
        error = "bad value for 'profile_count': '" + *v + "'";
      }
    }
  }
  struct StagedProfile {
    std::string root;
    GraphicsConfig graphics = default_graphics();
    DisplayConfig display = default_display();
  };
  std::vector<StagedProfile> staged;
  for (std::uint32_t i = 0; i < profile_count && error.empty(); ++i) {
    StagedProfile p;
    const std::string pre =
        "profile." + std::to_string(i) + ".";
    auto pu32 = [&](const char* field, std::uint32_t* dst) {
      if (!error.empty()) return;
      const std::string key = pre + field;
      if (const std::string* v = lookup(key)) {
        if (!parse_u32_strict(*v, dst)) {
          error = "bad value for '" + key + "': '" + *v + "'";
        }
      }
    };
    auto pflag = [&](const char* field, bool* dst) {
      if (!error.empty()) return;
      const std::string key = pre + field;
      if (const std::string* v = lookup(key)) {
        if (!parse_flag01(*v, dst)) {
          error = "bad value for '" + key + "': '" + *v + "' (want 0/1)";
        }
      }
    };
    auto ptext = [&](const char* field, std::string* dst) {
      if (!error.empty()) return;
      const std::string key = pre + field;
      if (const std::string* v = lookup(key)) {
        auto u = unescape_config_value(*v);
        if (!u.has_value()) {
          error = "bad escape in '" + key + "'";
        } else {
          *dst = *u;
        }
      }
    };
    ptext("root", &p.root);
    pu32("graphics.render_w", &p.graphics.render_w);
    pu32("graphics.render_h", &p.graphics.render_h);
    pu32("graphics.output_w", &p.graphics.output_w);
    pu32("graphics.output_h", &p.graphics.output_h);
    if (error.empty()) {
      const std::string key = pre + "graphics.preset";
      if (const std::string* v = lookup(key)) {
        auto pp = parse_preset(*v);
        if (!pp.has_value()) {
          error = "bad value for '" + key + "': '" + *v + "'";
        } else {
          p.graphics.preset = *pp;
        }
      }
    }
    ptext("display.monitor", &p.display.monitor);
    if (error.empty()) {
      const std::string key = pre + "display.mode";
      if (const std::string* v = lookup(key)) {
        auto m = parse_window_mode(*v);
        if (!m.has_value()) {
          error = "bad value for '" + key + "': '" + *v + "'";
        } else {
          p.display.mode = *m;
        }
      }
    }
    pu32("display.window_w", &p.display.window_w);
    pu32("display.window_h", &p.display.window_h);
    pu32("display.output_w", &p.display.output_w);
    pu32("display.output_h", &p.display.output_h);
    pu32("display.refresh_num", &p.display.refresh_num);
    pu32("display.refresh_den", &p.display.refresh_den);
    pflag("display.vsync", &p.display.vsync);
    pflag("display.confirm_change", &p.display.confirm_change);
    pu32("display.revert_seconds", &p.display.revert_seconds);
    ptext("display.fallback", &p.display.fallback);
    if (error.empty()) {
      const std::string key = pre + "display.upscaler";
      if (const std::string* v = lookup(key)) {
        auto u = parse_upscaler(*v);
        if (!u.has_value()) {
          error = "bad value for '" + key + "': '" + *v + "'";
        } else {
          p.display.upscaler = *u;
        }
      }
    }
    if (error.empty()) {
      const std::string key = pre + "display.aspect";
      if (const std::string* v = lookup(key)) {
        auto a = parse_aspect(*v);
        if (!a.has_value()) {
          error = "bad value for '" + key + "': '" + *v + "'";
        } else {
          p.display.aspect = *a;
        }
      }
    }
    if (error.empty()) {
      const std::string key = pre + "display.ui_scale";
      if (const std::string* v = lookup(key)) {
        double x = 0;
        if (!parse_double_strict(*v, &x)) {
          error = "bad value for '" + key + "': '" + *v + "'";
        } else {
          p.display.ui_scale = x;
        }
      }
    }
    pflag("display.dynamic_res", &p.display.dynamic_res);
    staged.push_back(p);
  }
  if (!error.empty()) return ValueOr<ConfigImport>::Err(error);
  for (const auto& e : kv) {
    if (is_known_global_key(e.first)) continue;
    std::uint64_t idx = 0;
    std::string field;
    if (is_profile_key(e.first, &idx, &field) && idx < profile_count &&
        is_known_profile_field(field)) {
      continue;
    }
    out.warnings.push_back("ignored unknown key '" + e.first + "'");
  }
  auto join = [](const std::vector<std::string>& v) {
    std::string s;
    for (std::size_t i = 0; i < v.size(); ++i) {
      if (i != 0) s += "; ";
      s += v[i];
    }
    return s;
  };
  {
    const auto errs = validate_settings(st);
    if (!errs.empty()) {
      return ValueOr<ConfigImport>::Err("settings: " + join(errs));
    }
  }
  {
    const auto errs = validate_graphics(g);
    if (!errs.empty()) {
      return ValueOr<ConfigImport>::Err("graphics: " + join(errs));
    }
  }
  {
    const auto errs = validate_display(d);
    if (!errs.empty()) {
      return ValueOr<ConfigImport>::Err("display: " + join(errs));
    }
  }
  std::vector<TitleProfile> applied;
  for (std::size_t i = 0; i < staged.size(); ++i) {
    const auto& p = staged[i];
    if (p.root.empty()) {
      out.warnings.push_back("profile #" + std::to_string(i) +
                             " has no root (skipped)");
      ++out.profiles_skipped;
      continue;
    }
    if (find(p.root) == nullptr) {
      out.warnings.push_back("profile #" + std::to_string(i) + " ('" +
                             p.root + "') has no library title (skipped)");
      ++out.profiles_skipped;
      continue;
    }
    const auto gerrs = validate_graphics(p.graphics);
    if (!gerrs.empty()) {
      return ValueOr<ConfigImport>::Err("profile #" + std::to_string(i) +
                                        " ('" + p.root +
                                        "') graphics: " + join(gerrs));
    }
    const auto derrs = validate_display(p.display);
    if (!derrs.empty()) {
      return ValueOr<ConfigImport>::Err("profile #" + std::to_string(i) +
                                        " ('" + p.root +
                                        "') display: " + join(derrs));
    }
    applied.push_back(TitleProfile{p.root, p.graphics, p.display});
  }
  settings_ = st;
  graphics_ = g;
  display_ = d;
  profiles_ = applied;
  out.profiles_applied = applied.size();
  return ValueOr<ConfigImport>::Of(out);
}

void AppModel::set_session_status(std::string s) {
  status_ = std::move(s);
}

void AppModel::append_log(Level level, std::string text) {
  logs_.push_back(LogEntry{level, std::move(text)});
  while (logs_.size() > kLogCap) logs_.erase(logs_.begin());
}

void AppModel::clear_logs() { logs_.clear(); }

std::vector<LogEntry> AppModel::filtered_logs(const LogFilter& f) const {
  std::vector<LogEntry> out;
  for (const auto& e : logs_) {
    if (e.level == Level::Info && !f.show_info) continue;
    if (e.level == Level::Warn && !f.show_warn) continue;
    if (e.level == Level::Error && !f.show_error) continue;
    if (!contains_ci(e.text, f.query)) continue;
    out.push_back(e);
  }
  return out;
}

bool AppModel::start_scan(const std::string& root, std::uint64_t total) {
  TitleEntry* t = find(root);
  if (t == nullptr) return false;
  t->status = TitleStatus::Scanning;
  ScanTask* s = find_scan(root);
  if (s == nullptr) {
    scans_.push_back(ScanTask{root, 0, total, false, false, ""});
  } else {
    *s = ScanTask{root, 0, total, false, false, ""};
  }
  return true;
}

bool AppModel::update_scan(const std::string& root,
                           std::uint64_t processed) {
  ScanTask* s = find_scan(root);
  if (s == nullptr || s->done) return false;
  s->processed = processed > s->total ? s->total : processed;
  return true;
}

bool AppModel::retotal_scan(const std::string& root, std::uint64_t total) {
  ScanTask* s = find_scan(root);
  if (s == nullptr || s->done) return false;
  s->total = total;
  if (s->processed > s->total) s->processed = s->total;
  return true;
}

bool AppModel::finish_scan(const std::string& root, bool ok,
                           std::string error) {
  ScanTask* s = find_scan(root);
  TitleEntry* t = find(root);
  if (s == nullptr || t == nullptr || s->done) return false;
  s->done = true;
  s->failed = !ok;
  s->error = std::move(error);
  t->status = ok ? TitleStatus::Ready : TitleStatus::Failed;
  if (!ok) t->note = s->error;
  return true;
}

std::optional<ScanTask> AppModel::scan_for(const std::string& root) const {
  for (const auto& s : scans_) {
    if (s.title_root == root) return s;
  }
  return std::nullopt;
}

bool AppModel::start_shader_job(const std::string& root, std::uint64_t total) {
  ShaderJob* j = find_shader_job(root);
  if (j == nullptr) {
    shader_jobs_.push_back(ShaderJob{root, total, 0, false, false, false, {}});
  } else {
    *j = ShaderJob{root, total, 0, false, false, false, {}};
  }
  return true;
}

bool AppModel::retotal_shader_job(const std::string& root,
                                  std::uint64_t total) {
  ShaderJob* j = find_shader_job(root);
  if (j == nullptr || j->done || j->cancelled) return false;
  j->total = total;
  if (j->processed > j->total) j->processed = j->total;
  return true;
}

bool AppModel::push_shader_row(const std::string& root, ShaderRow row) {
  ShaderJob* j = find_shader_job(root);
  if (j == nullptr || j->done || j->cancelled) return false;
  j->rows.push_back(std::move(row));
  j->processed = j->rows.size() > j->total ? j->total : j->rows.size();
  return true;
}

bool AppModel::queue_blob_row(const std::string& root, const std::string& id,
                              const std::uint8_t* bytes, std::size_t count,
                              const std::string& stage_hint) {
  ShaderJob* j = find_shader_job(root);
  if (j == nullptr || j->done || j->cancelled) return false;
  j->rows.push_back(row_from_blob(analyze_blob(id, bytes, count, stage_hint)));
  j->processed = j->rows.size() > j->total ? j->total : j->rows.size();
  return true;
}

std::optional<std::uint64_t> AppModel::prepare_shader_job(
    const std::string& root) {
  ShaderJob* j = find_shader_job(root);
  if (j == nullptr || j->done || j->cancelled) return std::nullopt;
  std::uint64_t labeled = 0;
  for (auto& r : j->rows) {
    if (r.key.empty()) {
      r.key = demo_key16(r.id + "|" + r.stage);
      r.status = "cached (demo key)";
      ++labeled;
    }
  }
  j->done = true;
  j->processed = j->total;
  return labeled;
}

std::optional<AppModel::PrepareStep> AppModel::prepare_shader_job_step(
    const std::string& root, std::uint64_t max_rows) {
  ShaderJob* j = find_shader_job(root);
  if (j == nullptr || j->done || j->cancelled || j->paused || max_rows == 0) {
    return std::nullopt;
  }
  PrepareStep out;
  for (auto& r : j->rows) {
    if (out.labeled >= max_rows) break;
    if (r.key.empty()) {
      r.key = demo_key16(r.id + "|" + r.stage);
      r.status = "cached (demo key)";
      ++out.labeled;
    }
  }
  const bool remaining = std::any_of(
      j->rows.begin(), j->rows.end(),
      [](const ShaderRow& r) { return r.key.empty(); });
  if (!remaining) {
    j->done = true;
    j->processed = j->total;
  }
  out.finished = j->done;
  return out;
}

bool AppModel::pause_shader_job(const std::string& root) {
  ShaderJob* j = find_shader_job(root);
  if (j == nullptr || j->done || j->cancelled || j->paused) return false;
  j->paused = true;
  return true;
}

bool AppModel::resume_shader_job(const std::string& root) {
  ShaderJob* j = find_shader_job(root);
  if (j == nullptr || j->done || j->cancelled || !j->paused) return false;
  j->paused = false;
  return true;
}

bool AppModel::cancel_shader_job(const std::string& root) {
  ShaderJob* j = find_shader_job(root);
  if (j == nullptr || j->done) return false;
  j->cancelled = true;
  j->done = true;
  return true;
}

bool AppModel::finish_shader_job(const std::string& root) {
  ShaderJob* j = find_shader_job(root);
  if (j == nullptr || j->done) return false;
  j->done = true;
  j->processed = j->total;
  return true;
}

std::optional<ShaderJob> AppModel::shader_job_for(
    const std::string& root) const {
  for (const auto& j : shader_jobs_) {
    if (j.title_root == root) return j;
  }
  return std::nullopt;
}

void AppModel::record_stub_hit(const std::string& module,
                               const std::string& function,
                               const std::string& action,
                               std::uint64_t hits) {
  if (hits == 0) return;
  for (auto& h : stub_hits_) {
    if (h.module == module && h.function == function && h.action == action) {
      h.hits += hits;
      return;
    }
  }
  stub_hits_.push_back(StubHit{module, function, action, hits});
}

void AppModel::import_stub_records(const std::vector<StubRecord>& records) {
  for (const auto& r : records) {
    record_stub_hit(r.module, r.function, r.action, r.hits);
  }
}

std::vector<std::string> validate_dstorage_spec(std::uint32_t capacity, std::int8_t priority,
                                                 bool memory_queue) {
  std::vector<std::string> errs;
  if (capacity < 2) {
    errs.push_back("capacity < 2 (backend refuses the queue)");
  } else if (capacity > 0xFFFFu) {
    errs.push_back("capacity exceeds u16 desc field");
  } else if (priority < -1 || priority > 2) {
    errs.push_back("priority outside -1..2");
  } else if (memory_queue && priority != 2) {
    errs.push_back("memory queue needs priority 2");
  }
  return errs;
}

std::string dstorage_line_for(std::uint32_t capacity, std::int8_t priority,
                              bool memory_queue) {
  // Upstream create-queue facts (dstorage.rs factory_create_queue): the
  // desc field is u16, capacity < 2 is E_QUEUE_CAPACITY, priority outside
  // -1..2 (or != 2 on a memory queue) is E_QUEUE_PRIORITY.
  const char* kind = memory_queue ? "memory" : "file";
  char head[96];
  std::snprintf(head, sizeof(head), "queue %s cap %u pri %d", kind, capacity,
                static_cast<int>(priority));
  std::string line = head;
  const std::vector<std::string> errs = validate_dstorage_spec(capacity, priority, memory_queue);
  for (const auto& e : errs) {
    line += " [invalid: ";
    line += e;
    line += "]";
  }
  return line;
}

bool dstorage_line_valid(const std::string& line) {
  return line.find(" [invalid:") == std::string::npos;
}

std::vector<std::string> validate_compat_lines(const std::string& frame_line,
                                                const std::string& dstorage_line) {
  std::vector<std::string> errs;
  if (frame_line.find("non-standard") != std::string::npos) {
    errs.push_back("frame interval non-standard (see Compat line)");
  } else if (frame_line.find("needs >=120 Hz") != std::string::npos ||
             frame_line.find("needs >=119") != std::string::npos ||
             frame_line.find("120 Hz display") != std::string::npos) {
    errs.push_back("frame rate needs a >=120 Hz display");
  }
  if (!dstorage_line_valid(dstorage_line)) {
    errs.push_back("dstorage queue invalid (see Compat line)");
  }
  return errs;
}

std::string AppModel::compat_summary() const {
  char b[256];
  std::snprintf(b, sizeof(b), "%zu stub hit(s), frame: %s, dstorage: %s",
                stub_hits_.size(), frame_line_.c_str(),
                dstorage_line_.c_str());
  return b;
}

std::string AppModel::export_diag() const {
  char head[512];
  std::snprintf(head, sizeof(head),
                "SeriesBridge diag: %zu title(s), %zu log line(s), tab=%s, "
                "status=%s, data_root=%s, present=%s, frame_cap_us=%u | "
                "gfx=%s | disp=%s | mem=%s | shaders=%zu job(s) | compat=%s",
                titles_.size(), logs_.size(), tab_name(tab_), status_.c_str(),
                settings_.data_root.c_str(), settings_.present.c_str(),
                settings_.frame_cap_us, graphics_summary(graphics_).c_str(),
                effective_display_line(graphics_, display_, graphics_.output_w,
                                       graphics_.output_h)
                    .c_str(),
                memory_summary(memory_).c_str(), shader_jobs_.size(),
                compat_summary().c_str());
  std::string out = head;
  const std::size_t tail =
      logs_.size() < 5 ? logs_.size() : 5;
  for (std::size_t i = logs_.size() - tail; i < logs_.size(); ++i) {
    out += "\n[";
    out += logs_[i].level == Level::Info
               ? "info"
               : (logs_[i].level == Level::Warn ? "warn" : "error");
    out += "] ";
    out += logs_[i].text;
  }
  return out;
}

TitleEntry* AppModel::find(const std::string& root) {
  for (auto& t : titles_) {
    if (t.root == root) return &t;
  }
  return nullptr;
}

ScanTask* AppModel::find_scan(const std::string& root) {
  for (auto& s : scans_) {
    if (s.title_root == root) return &s;
  }
  return nullptr;
}

ShaderJob* AppModel::find_shader_job(const std::string& root) {
  for (auto& j : shader_jobs_) {
    if (j.title_root == root) return &j;
  }
  return nullptr;
}

}  // namespace sb::gui
