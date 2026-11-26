// SeriesBridge runtime shell (M1). Read-only title inspection + synthetic
// subsystem smoke tests + session report. This shell never executes guest
// code: it parses headers, exercises the guest page model, runs the synthetic
// shader pipeline, and writes report.json to --out (default: current dir).
// Game folders are never modified.

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "sb/budget.h"
#include "sb/dxgi_budget.h"
#include "sb/guest_memory.h"
#include "sb/json.h"
#include "sb/log.h"
#include "sb/pe.h"
#include "sb/present.h"
#include "sb/report.h"
#include "sb/shader_cache.h"
#include "sb/shader_pipe.h"
#include "sb/upscale.h"
#include "sb/vfs.h"

namespace fs = std::filesystem;

namespace {

sb::Logger g_log;

std::vector<std::uint8_t> read_file_capped(const fs::path& p, std::size_t cap,
                                           std::string& err) {
  std::error_code ec;
  const auto size = fs::file_size(p, ec);
  if (ec) {
    err = "cannot stat file";
    return {};
  }
  if (size > cap) {
    err = "file exceeds cap";
    return {};
  }
  std::ifstream f(p, std::ios::binary);
  if (!f) {
    err = "cannot open file";
    return {};
  }
  std::vector<std::uint8_t> out(static_cast<std::size_t>(size));
  if (!out.empty() && !f.read(reinterpret_cast<char*>(out.data()),
                              static_cast<std::streamsize>(out.size()))) {
    err = "short read";
    return {};
  }
  return out;
}

// Synthetic SBSC stage -> PAL hardware stage for the report inventory only
// (4=VS 5=PS 6=CS per the XCL handoff). This labels the *synthetic* demo
// pipeline; it is not a claim about console data.
unsigned pal_for_stage(sb::shader::Stage s) {
  switch (s) {
    case sb::shader::Stage::Vertex:
      return 4;
    case sb::shader::Stage::Pixel:
      return 5;
    case sb::shader::Stage::Compute:
      return 6;
  }
  return 0;
}

bool mem_smoke(sb::report::Builder& rep, std::string& mem_line) {
  auto mem = sb::guest::GuestMemory::create({16ull << 20, 4096});  // 16 MiB smoke space
  if (!mem.ok()) {
    rep.add_note("mem: " + mem.status().message());
    return false;
  }
  auto& m = mem.value();
  std::vector<std::uint8_t> pattern(256, 0);
  for (std::size_t i = 0; i < pattern.size(); ++i) {
    pattern[i] = static_cast<std::uint8_t>(i * 7 + 1);
  }
  if (!m.write(0x1000, pattern)) {
    rep.add_note("mem: write failed");
    return false;
  }
  if (!m.alias(0x100000, 0x1000, 4096).ok()) {
    rep.add_note("mem: alias failed");
    return false;
  }
  auto back = m.read(0x100000, pattern.size());
  if (!back.ok() || back.value() != pattern) {
    rep.add_note("mem: alias readback mismatch");
    return false;
  }
  if (m.read(0x8000, 16).ok()) {
    rep.add_note("mem: uncommitted read unexpectedly succeeded");
    return false;
  }
  const auto s = m.stats();
  char buf[256] = {};
  std::snprintf(buf, sizeof(buf), "pages=%llu committed=%lluB aliases=%llu wr=%lluB rd=%lluB",
                (unsigned long long)s.pages, (unsigned long long)s.committed_bytes,
                (unsigned long long)s.aliases, (unsigned long long)s.bytes_written,
                (unsigned long long)s.bytes_read);
  mem_line = buf;
  return true;
}

void inspect_title(const fs::path& dir, sb::report::Builder& rep, bool verbose) {
  std::error_code ec;
  std::size_t entries = 0;
  for (auto it = fs::recursive_directory_iterator(dir, fs::directory_options::skip_permission_denied,
                                                  ec);
       it != fs::recursive_directory_iterator(); it.increment(ec)) {
    if (ec) {
      continue;
    }
    if (++entries > 200000) {
      rep.add_note("title walk hit entry cap");
      break;
    }
    if (!it->is_regular_file(ec) || ec) {
      continue;
    }
    const auto ext = it->path().extension().string();
    if (ext != ".exe" && ext != ".dll" && ext != ".EXE" && ext != ".DLL" &&
        ext != ".sbsc" && ext != ".SBSC") {
      continue;
    }
    std::string err;
    auto bytes = read_file_capped(it->path(), 512u * 1024u * 1024u, err);
    if (!err.empty()) {
      continue;
    }
    if (ext == ".sbsc" || ext == ".SBSC") {
      auto progs = sb::shader::decode_container(bytes);
      if (!progs.ok()) {
        rep.add_shader_bad();
        rep.record_shader_error("sbsc decode: " + progs.status().message());
        if (verbose) {
          std::cout << "  shader container REJECTED: " << it->path().filename().string()
                    << ": " << progs.status().message() << "\n";
        }
        continue;
      }
      for (const auto& p : progs.value()) {
        auto t = sb::shader::translate(p);
        if (!t.ok()) {
          rep.add_shader_bad();
          rep.record_shader_error("translate: " + t.status().message());
        } else {
          rep.add_shader_ok();
          rep.record_hw_stage(pal_for_stage(p.stage));
          for (const auto& ins : t.value().ir.instrs) {
            rep.record_mnemonic(ins.op);
          }
        }
      }
      continue;
    }
    auto summary = sb::pe::parse(bytes);
    rep.add_pe(summary.ok());
    if (verbose) {
      std::cout << "  " << it->path().filename().string() << ": "
                << (summary.ok() ? summary.value().machine_name + " ok"
                                  : "REJECTED " + summary.status().message())
                << "\n";
    }
  }
}

// Portable budget/present/upscale smoke: exercises the new decision logic on
// synthetic samples (no GPU, no OS queries). Returns a one-line summary.
std::string subsystem_smoke(sb::report::Builder& rep) {
  // DXGI sample -> BudgetPolicy.
  sb::dxgi::VideoMemoryInfo info{8ull << 30, 4ull << 30, 4ull << 30, 2ull << 30};
  sb::budget::BudgetPolicy policy;
  auto decision = policy.evaluate(sb::dxgi::to_sample(info));
  if (decision.pressure != sb::budget::Pressure::Ok) {
    rep.add_note("budget smoke: unexpected pressure");
    return "FAIL (policy)";
  }
  if (!sb::dxgi::validate_reservation(info, 2ull << 30).ok()) {
    rep.add_note("budget smoke: reservation rejected");
    return "FAIL (reservation)";
  }
  // Flip-model present validation.
  const sb::present::SwapDesc desc{1920, 1080, 3, sb::present::SwapEffect::FlipDiscard,
                                   false};
  if (!sb::present::validate_create(desc, false).ok()) {
    rep.add_note("present smoke: desc rejected");
    return "FAIL (present)";
  }
  sb::present::FramePacer pacer(desc.buffer_count);
  if (!pacer.try_begin_frame()) {
    rep.add_note("present smoke: pacer refused first frame");
    return "FAIL (pacer)";
  }
  pacer.end_frame(1);
  // FSR preset math: 1080p Performance -> 960x540.
  auto in = sb::upscale::input_for_output({1920, 1080}, sb::upscale::FsrPreset::Performance);
  if (!in.ok() || in.value().width != 960 || in.value().height != 540) {
    rep.add_note("upscale smoke: FSR preset math mismatch");
    return "FAIL (upscale)";
  }
  return "pass (budget ok, flip desc ok, FSR 1080p->540p ok)";
}

void usage() {
  std::cout << "sb_runtime --title <dir> [--out <report.json>] [--verbose] [--vfs-smoke]\n"
               "  Read-only smoke run. Never executes guest code.\n"
               "  --vfs-smoke runs the overlay smoke test (S:/T:, copy-up, whiteout)\n"
               "  against the title using a temp data dir.\n";
}

}  // namespace

int main(int argc, char** argv) {
  std::string title, out = "seriesbridge_report.json";
  bool verbose = false, run_vfs_smoke = false;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--title" && i + 1 < argc) {
      title = argv[++i];
    } else if (a == "--out" && i + 1 < argc) {
      out = argv[++i];
    } else if (a == "--verbose") {
      verbose = true;
    } else if (a == "--vfs-smoke") {
      run_vfs_smoke = true;
    } else {
      usage();
      return 2;
    }
  }
  if (title.empty()) {
    usage();
    return 2;
  }
  std::error_code ec;
  if (!fs::is_directory(title, ec) || ec) {
    g_log.error("not a directory: " + title);
    return 2;
  }

  sb::report::Builder rep;
  rep.set_title(title);
  const auto t0 = std::chrono::steady_clock::now();
  inspect_title(title, rep, verbose);
  std::string mem_line = "not run", vfs_line = "not run";
  const bool mem_ok = mem_smoke(rep, mem_line);
  rep.set_mem_line(std::string(mem_ok ? "pass (" : "FAIL (") + mem_line + ")");
  if (run_vfs_smoke) {
    std::error_code vfs_ec;
    const fs::path vfs_data = fs::temp_directory_path(vfs_ec) / "sb_vfs_smoke";
    fs::remove_all(vfs_data, vfs_ec);
    auto ov = sb::vfs::OverlayFS::open(title, vfs_data.string());
    if (!ov.ok()) {
      vfs_line = "FAIL (" + ov.status().message() + ")";
    } else {
      std::vector<std::string> vlog;
      vfs_line = sb::vfs::vfs_smoke(ov.value(), vlog).ok() ? "pass" : "FAIL";
      for (const auto& line : vlog) {
        std::cout << "  [vfs] " << line << "\n";
      }
    }
    fs::remove_all(vfs_data, vfs_ec);
  }
  rep.set_vfs_line(vfs_line);
  rep.set_audio_line("not run (no audio backend in scaffold)");
  rep.set_budget_line(subsystem_smoke(rep));
  const auto ms =
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0)
          .count();
  rep.set_elapsed_ms(static_cast<long long>(ms));

  std::ofstream f(out, std::ios::trunc);
  if (!f) {
    g_log.error("cannot write report: " + out);
    return 1;
  }
  f << rep.serialize_pretty() << "\n";
  std::cout << "report: " << out << " " << ms << "ms\n";
  return mem_ok ? 0 : 1;
}
