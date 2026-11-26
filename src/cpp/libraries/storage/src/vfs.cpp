// Overlay filesystem: drive mapping, normalization, containment, copy-up,
// whiteouts. Host paths are only ever produced by joining a validated
// relative path onto a canonical root, then re-canonicalized and
// prefix-checked before use.

#include "sb/vfs.h"

#include <algorithm>
#include <cctype>
#include <fstream>

namespace sb::vfs {

namespace {

bool starts_with_root(const std::string& path, const std::string& root) {
  if (path.size() < root.size()) {
    return false;
  }
  if (path.compare(0, root.size(), root) != 0) {
    return false;
  }
  return path.size() == root.size() || path[root.size()] == '/' || path[root.size()] == '\\';
}

std::string upper(std::string s) {
  for (char& c : s) {
    c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  }
  return s;
}

}  // namespace

ValueOr<OverlayFS> OverlayFS::open(std::string title_root, std::string data_root) {
  std::error_code ec;
  auto title = std::filesystem::weakly_canonical(std::filesystem::path(title_root), ec);
  if (ec || !std::filesystem::is_directory(title, ec) || ec) {
    return ValueOr<OverlayFS>::Err("vfs: title root is not a directory");
  }
  auto data = std::filesystem::weakly_canonical(std::filesystem::path(data_root), ec);
  // Data root may not exist yet; canonicalize the parent instead.
  if (ec) {
    ec.clear();
    auto parent = std::filesystem::path(data_root).parent_path();
    auto canon_parent =
        parent.empty() ? std::filesystem::current_path(ec)
                       : std::filesystem::weakly_canonical(parent, ec);
    if (ec) {
      return ValueOr<OverlayFS>::Err("vfs: cannot canonicalize data root parent");
    }
    data = canon_parent / std::filesystem::path(data_root).filename();
  }
  OverlayFS fs;
  fs.title_root_ = title;
  fs.data_root_ = data;
  fs.overlay_root_ = data / "overlay";
  fs.pls_root_ = data / "pls";
  fs.temp_root_ = data / "temp";
  for (const auto* d : {&fs.overlay_root_, &fs.pls_root_, &fs.temp_root_}) {
    std::filesystem::create_directories(*d, ec);
    if (ec) {
      return ValueOr<OverlayFS>::Err("vfs: cannot create data directory");
    }
  }
  return ValueOr<OverlayFS>::Of(std::move(fs));
}

ValueOr<OverlayFS::Split> OverlayFS::split(std::string_view console_path) {
  const auto colon = console_path.find(':');
  if (colon == std::string_view::npos || colon == 0 || colon > 5) {
    return ValueOr<Split>::Err("vfs: need DRIVE:path (GAME:, G:, D:, S:, T:)");
  }
  const std::string drive = upper(std::string(console_path.substr(0, colon)));
  char d = 0;
  if (drive == "GAME" || drive == "G" || drive == "D") {
    d = 'G';
  } else if (drive == "S") {
    d = 'S';
  } else if (drive == "T") {
    d = 'T';
  } else {
    return ValueOr<Split>::Err("vfs: unknown drive (want GAME/G/D/S/T)");
  }
  std::string rest(console_path.substr(colon + 1));
  for (char& c : rest) {
    if (c == '\\') {
      c = '/';
    }
  }
  // Reject host-absolute forms, device paths, NUL, and wildcards outright.
  if (rest.find('\0') != std::string::npos || rest.find('*') != std::string::npos ||
      rest.find('?') != std::string::npos || rest.rfind("//", 0) == 0 ||
      rest.rfind("\\\\", 0) == 0 || rest.find("..\\") != std::string::npos) {
    return ValueOr<Split>::Err("vfs: bad path form");
  }
  // Normalize: split on '/', drop ".", resolve ".." against the stack so it
  // can never climb above the drive root. Leading '/' is just a separator.
  std::vector<std::string> stack;
  std::string cur;
  for (std::size_t i = 0; i <= rest.size(); ++i) {
    const char c = (i < rest.size()) ? rest[i] : '/';
    if (c == '/') {
      if (cur.empty() || cur == ".") {
        // skip
      } else if (cur == "..") {
        if (stack.empty()) {
          return ValueOr<Split>::Err("vfs: path escapes drive root");
        }
        stack.pop_back();
      } else {
        if (cur.size() > 128) {
          return ValueOr<Split>::Err("vfs: path segment too long");
        }
        stack.push_back(cur);
      }
      cur.clear();
    } else {
      if (static_cast<unsigned char>(c) < 0x20) {
        return ValueOr<Split>::Err("vfs: control character in path");
      }
      cur.push_back(c);
      if (cur.size() > 128) {
        return ValueOr<Split>::Err("vfs: path segment too long");
      }
    }
  }
  if (stack.size() > 64) {
    return ValueOr<Split>::Err("vfs: path too deep");
  }
  // Windows reserved device names (checked on the final segment form).
  for (const auto& seg : stack) {
    std::string up = upper(seg);
    const auto dot = up.find('.');
    const std::string base = (dot == std::string::npos) ? up : up.substr(0, dot);
    if (base == "CON" || base == "PRN" || base == "AUX" || base == "NUL" ||
        (base.size() == 4 && (base.rfind("COM", 0) == 0 || base.rfind("LPT", 0) == 0) &&
         base[3] >= '1' && base[3] <= '9')) {
      return ValueOr<Split>::Err("vfs: reserved device name");
    }
  }
  std::string rel;
  for (std::size_t i = 0; i < stack.size(); ++i) {
    if (i) {
      rel.push_back('/');
    }
    rel += stack[i];
  }
  Split s;
  s.drive = d;
  s.rel = std::move(rel);
  return ValueOr<Split>::Of(std::move(s));
}

std::filesystem::path OverlayFS::drive_root(char drive) const {
  if (drive == 'S') {
    return pls_root_;
  }
  if (drive == 'T') {
    return temp_root_;
  }
  return title_root_;
}

bool OverlayFS::contained(const std::filesystem::path& p,
                          const std::filesystem::path& root) const {
  return starts_with_root(p.generic_string(), root.generic_string());
}

ValueOr<std::filesystem::path> OverlayFS::confine(const std::filesystem::path& p,
                                                  const std::filesystem::path& root) const {
  std::error_code ec;
  // Canonicalize the nearest existing ancestor, then re-attach the rest, so
  // symlinks/junctions anywhere in the existing prefix cannot smuggle the
  // path outside the root.
  std::filesystem::path cur = p;
  std::vector<std::string> tail;
  while (!cur.empty() && !std::filesystem::exists(cur, ec)) {
    if (ec) {
      return ValueOr<std::filesystem::path>::Err("vfs: filesystem error");
    }
    tail.push_back(cur.filename().string());
    cur = cur.parent_path();
  }
  if (ec) {
    return ValueOr<std::filesystem::path>::Err("vfs: filesystem error");
  }
  auto canon = std::filesystem::canonical(cur, ec);
  if (ec) {
    return ValueOr<std::filesystem::path>::Err("vfs: cannot canonicalize path");
  }
  for (auto it = tail.rbegin(); it != tail.rend(); ++it) {
    canon /= *it;
  }
  if (!contained(canon, root)) {
    return ValueOr<std::filesystem::path>::Err("vfs: path escapes root");
  }
  return ValueOr<std::filesystem::path>::Of(canon);
}

std::filesystem::path OverlayFS::whiteout_path(const std::string& rel) const {
  // Unambiguous escape: '_' -> '__' first, then '/' -> '_'.
  std::string esc;
  esc.reserve(rel.size() + 4);
  for (char c : rel) {
    if (c == '_') {
      esc += "__";
    } else if (c == '/') {
      esc += '_';
    } else {
      esc += c;
    }
  }
  return overlay_root_ / "__whiteouts__" / (esc + ".whiteout");
}

ValueOr<std::filesystem::path> OverlayFS::resolve_read(std::string_view console_path) const {
  auto sp = split(console_path);
  if (!sp.ok()) {
    return ValueOr<std::filesystem::path>::Err(sp.status().message());
  }
  const Split& s = sp.value();
  if (s.rel.empty()) {
    return ValueOr<std::filesystem::path>::Err("vfs: drive root listing is not supported");
  }
  if (s.drive == 'G') {
    // Whiteout hides the title file.
    std::error_code ec;
    if (std::filesystem::exists(whiteout_path(s.rel), ec) && !ec) {
      return ValueOr<std::filesystem::path>::Err("vfs: not found (deleted)");
    }
    const std::filesystem::path over = overlay_root_ / s.rel;
    if (std::filesystem::exists(over, ec) && !ec) {
      return confine(over, overlay_root_);
    }
    const std::filesystem::path title = title_root_ / s.rel;
    if (!std::filesystem::exists(title, ec) || ec) {
      return ValueOr<std::filesystem::path>::Err("vfs: not found");
    }
    return confine(title, title_root_);
  }
  const std::filesystem::path p = drive_root(s.drive) / s.rel;
  std::error_code ec;
  if (!std::filesystem::exists(p, ec) || ec) {
    return ValueOr<std::filesystem::path>::Err("vfs: not found");
  }
  return confine(p, drive_root(s.drive));
}

ValueOr<std::filesystem::path> OverlayFS::resolve_write(std::string_view console_path) {
  auto sp = split(console_path);
  if (!sp.ok()) {
    return ValueOr<std::filesystem::path>::Err(sp.status().message());
  }
  const Split& s = sp.value();
  if (s.rel.empty()) {
    return ValueOr<std::filesystem::path>::Err("vfs: cannot write a drive root");
  }
  if (s.drive == 'S' || s.drive == 'T') {
    const std::filesystem::path root = drive_root(s.drive);
    const std::filesystem::path p = root / s.rel;
    auto ok = confine(p, root);
    if (!ok.ok()) {
      return ok;
    }
    std::error_code ec;
    std::filesystem::create_directories(ok.value().parent_path(), ec);
    if (ec) {
      return ValueOr<std::filesystem::path>::Err("vfs: cannot create parent directory");
    }
    return ok;
  }
  // Game drive: mirror into the overlay. Copy up the title's file on first
  // write so later reads see the modification; whiteout (if any) is dropped.
  const std::filesystem::path over = overlay_root_ / s.rel;
  auto ok = confine(over, overlay_root_);
  if (!ok.ok()) {
    return ok;
  }
  std::error_code ec;
  std::filesystem::create_directories(ok.value().parent_path(), ec);
  if (ec) {
    return ValueOr<std::filesystem::path>::Err("vfs: cannot create overlay parent");
  }
  if (!std::filesystem::exists(ok.value(), ec) || ec) {
    const std::filesystem::path title = title_root_ / s.rel;
    std::error_code ec2;
    if (std::filesystem::is_regular_file(title, ec2) && !ec2) {
      std::filesystem::copy_file(title, ok.value(), ec2);
      if (ec2) {
        return ValueOr<std::filesystem::path>::Err("vfs: copy-up failed");
      }
    }
    std::filesystem::remove(whiteout_path(s.rel), ec2);
  }
  return ok;
}

Status OverlayFS::remove(std::string_view console_path) {
  auto sp = split(console_path);
  if (!sp.ok()) {
    return Status::Fail(sp.status().message());
  }
  const Split& s = sp.value();
  if (s.rel.empty()) {
    return Status::Fail("vfs: cannot remove a drive root");
  }
  std::error_code ec;
  if (s.drive == 'S' || s.drive == 'T') {
    const std::filesystem::path root = drive_root(s.drive);
    auto ok = confine(root / s.rel, root);
    if (!ok.ok()) {
      return ok.status();
    }
    if (!std::filesystem::exists(ok.value(), ec) || ec) {
      return Status::Fail("vfs: not found");
    }
    std::filesystem::remove_all(ok.value(), ec);
    return ec ? Status::Fail("vfs: remove failed") : Status::Ok();
  }
  // Game drive: whiteout. Only valid when something is visible.
  auto vis = resolve_read(console_path);
  if (!vis.ok()) {
    return Status::Fail("vfs: not found");
  }
  const std::filesystem::path w = whiteout_path(s.rel);
  std::filesystem::create_directories(w.parent_path(), ec);
  if (ec) {
    return Status::Fail("vfs: cannot create whiteout dir");
  }
  std::ofstream marker(w, std::ios::trunc);
  if (!marker) {
    return Status::Fail("vfs: cannot write whiteout");
  }
  std::filesystem::remove(overlay_root_ / s.rel, ec);
  return Status::Ok();
}

Status vfs_smoke(OverlayFS& fs, std::vector<std::string>& log) {
  auto step = [&](const std::string& name, bool ok, const std::string& detail) {
    log.push_back((ok ? "ok " : "FAIL ") + name + (detail.empty() ? "" : ": " + detail));
    return ok;
  };
  bool all = true;
  // 1. Game drive is read-only for writes: resolve_write must NOT return a
  //    title-rooted path (it returns the overlay mirror instead).
  {
    auto w = fs.resolve_write("GAME:smoke_probe.txt");
    const bool ok = w.ok() && w.value().string().find(fs.title_root().string()) == std::string::npos;
    all &= step("game-drive-write-redirects-to-overlay", ok, w.ok() ? w.value().string() : "rejected");
  }
  // 2. S: round-trip.
  {
    auto w = fs.resolve_write("S:\\smoke.dat");
    bool ok = false;
    if (w.ok()) {
      std::ofstream f(w.value(), std::ios::binary | std::ios::trunc);
      f << "pls-bytes";
      f.close();
      auto r = fs.resolve_read("S:smoke.dat");
      std::ifstream in(r.ok() ? r.value() : std::filesystem::path());
      std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
      ok = r.ok() && content == "pls-bytes";
    }
    all &= step("s-drive-roundtrip", ok, "");
  }
  // 3. Traversal rejected.
  {
    auto r = fs.resolve_read("GAME:..\\..\\evil.txt");
    all &= step("traversal-rejected", !r.ok(), r.ok() ? "ESCAPED" : r.status().message());
  }
  {
    auto r = fs.resolve_read("S:\\..\\evil.txt");
    all &= step("s-traversal-rejected", !r.ok(), "");
  }
  // 4. Copy-up + whiteout on a scratch overlay entry.
  {
    auto w = fs.resolve_write("GAME:scratch_note.txt");
    bool ok = false;
    if (w.ok()) {
      std::ofstream f(w.value(), std::ios::trunc);
      f << "overlay";
      f.close();
      auto r = fs.resolve_read("GAME:scratch_note.txt");
      std::ifstream in(r.ok() ? r.value() : std::filesystem::path());
      std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
      ok = r.ok() && content == "overlay" && fs.remove("GAME:scratch_note.txt").ok() &&
           !fs.resolve_read("GAME:scratch_note.txt").ok();
    }
    all &= step("copyup-whiteout", ok, "");
  }
  return all ? Status::Ok() : Status::Fail("vfs smoke failed");
}

}  // namespace sb::vfs
