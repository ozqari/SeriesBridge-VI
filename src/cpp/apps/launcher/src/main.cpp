// SeriesBridge launcher shell (M1). Owns the game-library list, read-only
// title scans, and runtime process supervision. Never loads game modules
// into itself; never writes into game folders.
//
// Commands:
//   sb_launcher add <path>      register a title folder (canonicalized)
//   sb_launcher list            show registered titles
//   sb_launcher remove <path>   unregister
//   sb_launcher scan <path>     read-only scan: list .exe/.dll + PE summaries
//   sb_launcher run <path> [-- <runtime args...>]
//   sb_launcher stop            terminate the supervised runtime (pid file)
//   sb_launcher status

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <signal.h>
#include <spawn.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

#include "sb/config.h"
#include "sb/log.h"
#include "sb/pe.h"
#include "sb/vfs.h"

namespace fs = std::filesystem;

namespace {

sb::Logger g_log;

fs::path data_dir() { return fs::current_path() / "seriesbridge_data"; }
fs::path library_path() { return data_dir() / "library.json"; }
fs::path pid_path() { return data_dir() / "runtime.pid"; }

std::string json_escape(const std::string& s) {
  std::string out;
  for (char c : s) {
    if (c == '\\' || c == '"') {
      out.push_back('\\');
    }
    out.push_back(c);
  }
  return out;
}

// Minimal reader for files this tool wrote itself: {"paths": ["a", "b"]}.
std::vector<std::string> load_library() {
  std::vector<std::string> paths;
  std::ifstream f(library_path());
  if (!f) {
    return paths;
  }
  std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  bool in_str = false, esc = false;
  std::string cur;
  for (char c : text) {
    if (in_str) {
      if (esc) {
        cur.push_back(c);
        esc = false;
      } else if (c == '\\') {
        esc = true;
      } else if (c == '"') {
        in_str = false;
        if (cur != "paths") {
          paths.push_back(cur);
        }
        cur.clear();
      } else {
        cur.push_back(c);
      }
    } else if (c == '"') {
      in_str = true;
    }
  }
  return paths;
}

bool save_library(const std::vector<std::string>& paths) {
  std::error_code ec;
  fs::create_directories(data_dir(), ec);
  if (ec) {
    return false;
  }
  std::ofstream f(library_path(), std::ios::trunc);
  if (!f) {
    return false;
  }
  f << "{\"paths\": [";
  for (std::size_t i = 0; i < paths.size(); ++i) {
    if (i) {
      f << ", ";
    }
    f << "\"" << json_escape(paths[i]) << "\"";
  }
  f << "]}\n";
  return !!f;
}

std::string canonical(const std::string& p) {
  std::error_code ec;
  auto c = fs::weakly_canonical(fs::path(p), ec);
  if (ec) {
    return {};
  }
  return c.string();
}

int cmd_scan(const std::string& dir) {
  std::error_code ec;
  if (!fs::is_directory(dir, ec) || ec) {
    g_log.error("scan: not a directory: " + dir);
    return 2;
  }
  std::size_t files = 0, parsed = 0, rejected = 0;
  for (auto it = fs::recursive_directory_iterator(dir,
                                                  fs::directory_options::skip_permission_denied, ec);
       it != fs::recursive_directory_iterator(); it.increment(ec)) {
    if (ec) {
      continue;
    }
    if (++files > 200000) {
      g_log.warning("scan: entry cap reached; stopping");
      break;
    }
    if (!it->is_regular_file(ec) || ec) {
      continue;
    }
    const auto ext = it->path().extension().string();
    if (ext != ".exe" && ext != ".dll" && ext != ".EXE" && ext != ".DLL") {
      continue;
    }
    std::ifstream f(it->path(), std::ios::binary);
    if (!f) {
      continue;
    }
    f.seekg(0, std::ios::end);
    const auto size = f.tellg();
    if (size <= 0 || size > 512 * 1024 * 1024) {
      continue;
    }
    f.seekg(0);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    if (!f.read(reinterpret_cast<char*>(bytes.data()), size)) {
      continue;
    }
    auto summary = sb::pe::parse(bytes);
    std::cout << it->path().filename().string() << "  ";
    if (!summary.ok()) {
      ++rejected;
      std::cout << "REJECTED: " << summary.status().message() << "\n";
    } else {
      ++parsed;
      const auto& s = summary.value();
      std::cout << (s.is_64_bit ? "PE32+ " : "PE32 ") << s.machine_name << " sections="
                << s.num_sections << " imports=" << s.import_dlls.size() << "\n";
    }
  }
  std::cout << "scan done: entries=" << files << " parsed=" << parsed
            << " rejected=" << rejected << " (game folder unmodified)\n";
  return 0;
}

int cmd_run(const std::string& dir, const std::vector<std::string>& extra) {
  std::error_code ec;
  if (!fs::is_directory(dir, ec) || ec) {
    g_log.error("run: not a directory: " + dir);
    return 2;
  }
  const fs::path exe = fs::current_path() / "sb_runtime";
#ifdef _WIN32
  const fs::path bin = exe.string() + ".exe";
#else
  const fs::path bin = exe;
#endif
  if (!fs::exists(bin, ec) || ec) {
    g_log.error("run: runtime binary not found next to launcher: " + bin.string());
    return 2;
  }
#ifdef _WIN32
  std::string cmd = "\"" + bin.string() + "\" --title \"" + dir + "\"";
  for (const auto& a : extra) {
    cmd += " \"" + a + "\"";
  }
  STARTUPINFOA si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  if (!CreateProcessA(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si,
                      &pi)) {
    g_log.error("run: CreateProcess failed");
    return 1;
  }
  CloseHandle(pi.hThread);
  {
    std::error_code dec;
    fs::create_directories(data_dir(), dec);
    std::ofstream pid(pid_path(), std::ios::trunc);
    pid << pi.dwProcessId << "\n";
  }
  std::cout << "runtime started, pid=" << pi.dwProcessId << "\n";
  CloseHandle(pi.hProcess);
  return 0;
#else
  std::vector<std::string> args = {bin.string(), "--title", dir};
  args.insert(args.end(), extra.begin(), extra.end());
  std::vector<char*> argv;
  for (auto& a : args) {
    argv.push_back(a.data());
  }
  argv.push_back(nullptr);
  pid_t pid = 0;
  if (posix_spawn(&pid, bin.c_str(), nullptr, nullptr, argv.data(), environ) != 0) {
    g_log.error("run: posix_spawn failed");
    return 1;
  }
  std::error_code dec;
  fs::create_directories(data_dir(), dec);
  std::ofstream pidf(pid_path(), std::ios::trunc);
  pidf << pid << "\n";
  std::cout << "runtime started, pid=" << pid << "\n";
  return 0;
#endif
}

int cmd_stop() {
  std::ifstream pidf(pid_path());
  if (!pidf) {
    g_log.error("stop: no supervised runtime (no pid file)");
    return 2;
  }
  long pid = 0;
  pidf >> pid;
  if (pid <= 0) {
    g_log.error("stop: bad pid file");
    return 2;
  }
#ifdef _WIN32
  HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, static_cast<DWORD>(pid));
  if (!h) {
    g_log.error("stop: no such process (stale pid file?)");
    std::error_code ec;
    fs::remove(pid_path(), ec);
    return 1;
  }
  const bool ok = TerminateProcess(h, 1) != 0;
  CloseHandle(h);
  if (!ok) {
    g_log.error("stop: TerminateProcess failed");
    return 1;
  }
#else
  if (kill(static_cast<pid_t>(pid), SIGTERM) != 0) {
    g_log.error("stop: no such process (stale pid file?)");
    std::error_code ec;
    fs::remove(pid_path(), ec);
    return 1;
  }
#endif
  std::error_code ec;
  fs::remove(pid_path(), ec);
  std::cout << "runtime stopped (pid " << pid << ")\n";
  return 0;
}

void usage() {
  std::cout << "sb_launcher <add|list|remove|scan|run|stop|status|profile|vfs-check> [...]\n"
               "  Data (library.json, runtime.pid) lives in ./seriesbridge_data/.\n"
               "  Game folders are only ever read, never modified.\n"
               "  profile show <file>      validate + print a settings file\n"
               "  profile init <file>      write default settings\n"
               "  vfs-check <title-dir>    overlay smoke test on a temp data dir\n";
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    usage();
    return 2;
  }
  const std::string cmd = argv[1];
  if (cmd == "add") {
    if (argc < 3) {
      g_log.error("add: need a path");
      return 2;
    }
    const std::string c = canonical(argv[2]);
    if (c.empty()) {
      g_log.error("add: cannot canonicalize path");
      return 2;
    }
    auto paths = load_library();
    if (std::find(paths.begin(), paths.end(), c) == paths.end()) {
      paths.push_back(c);
    }
    if (!save_library(paths)) {
      g_log.error("add: cannot write library.json");
      return 1;
    }
    std::cout << "added: " << c << "\n";
    return 0;
  }
  if (cmd == "list") {
    for (const auto& p : load_library()) {
      std::cout << p << "\n";
    }
    return 0;
  }
  if (cmd == "remove") {
    if (argc < 3) {
      g_log.error("remove: need a path");
      return 2;
    }
    const std::string c = canonical(argv[2]);
    auto paths = load_library();
    paths.erase(std::remove(paths.begin(), paths.end(), c), paths.end());
    if (!save_library(paths)) {
      g_log.error("remove: cannot write library.json");
      return 1;
    }
    std::cout << "removed: " << c << "\n";
    return 0;
  }
  if (cmd == "scan") {
    if (argc < 3) {
      g_log.error("scan: need a directory");
      return 2;
    }
    return cmd_scan(canonical(argv[2]).empty() ? argv[2] : canonical(argv[2]));
  }
  if (cmd == "run") {
    if (argc < 3) {
      g_log.error("run: need a title directory");
      return 2;
    }
    std::vector<std::string> extra;
    for (int i = 3; i < argc; ++i) {
      if (std::string(argv[i]) == "--") {
        continue;
      }
      extra.push_back(argv[i]);
    }
    const std::string c = canonical(argv[2]);
    return cmd_run(c.empty() ? argv[2] : c, extra);
  }
  if (cmd == "stop") {
    return cmd_stop();
  }
  if (cmd == "status") {
    std::ifstream pidf(pid_path());
    long pid = 0;
    if (pidf && (pidf >> pid) && pid > 0) {
      std::cout << "status: running (pid " << pid << ")\n";
    } else {
      std::cout << "status: not running\n";
    }
    std::cout << "titles: " << load_library().size() << "\n";
    return 0;
  }
  if (cmd == "profile") {
    if (argc < 4) {
      g_log.error("profile: need 'show <file>' or 'init <file>'");
      return 2;
    }
    const std::string sub = argv[2], file = argv[3];
    if (sub == "init") {
      sb::config::Config c;
      if (!sb::config::save_file(file, c).ok()) {
        g_log.error("profile init: cannot write " + file);
        return 1;
      }
      std::cout << "wrote defaults: " << file << "\n";
      return 0;
    }
    if (sub == "show") {
      auto r = sb::config::load_file(file);
      if (!r.ok()) {
        g_log.error("profile show: " + r.status().message());
        return 1;
      }
      for (const auto& w : r.value().warnings) {
        std::cout << "warning: " << w << "\n";
      }
      std::cout << sb::json::serialize_pretty(sb::config::to_json(r.value().config)) << "\n";
      return 0;
    }
    g_log.error("profile: want 'show' or 'init'");
    return 2;
  }
  if (cmd == "vfs-check") {
    if (argc < 3) {
      g_log.error("vfs-check: need a title directory");
      return 2;
    }
    std::error_code ec;
    const fs::path vfs_data = fs::temp_directory_path(ec) / "sb_vfs_check";
    fs::remove_all(vfs_data, ec);
    auto ov = sb::vfs::OverlayFS::open(argv[2], vfs_data.string());
    if (!ov.ok()) {
      g_log.error("vfs-check: " + ov.status().message());
      return 1;
    }
    std::vector<std::string> log;
    const bool ok = sb::vfs::vfs_smoke(ov.value(), log).ok();
    for (const auto& line : log) {
      std::cout << "  [vfs] " << line << "\n";
    }
    fs::remove_all(vfs_data, ec);
    std::cout << (ok ? "vfs-check: PASS\n" : "vfs-check: FAIL\n");
    return ok ? 0 : 1;
  }
  usage();
  return 2;
}
