#pragma once
// Title filesystem overlay (M6 storage slice).
//
// Console drives map to host directories:
//   GAME: / G: / D:  -> title root (READ ONLY; the game folder is never modified)
//   S:              -> data/pls   (persistent local storage, writable)
//   T:              -> data/temp  (scratch, writable)
// Writes aimed at the title root are redirected into data/overlay with
// copy-up (first write copies the title's file, if any) and whiteouts
// (deletes hide the title's file without touching it).
//
// Every console path is normalized (separators, ".", "..") and resolved
// against its root with canonicalization + prefix containment, so "..",
// absolute host paths, device paths, and symlinks/junctions escaping the
// root are rejected. TOCTOU between check and use is documented and is why
// the runtime opens files with the resolved path immediately and never
// re-resolves by string.

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "sb/result.h"

namespace sb::vfs {

class OverlayFS {
 public:
  // title_root: unpacked title dir (read only). data_root: writable dir
  // holding overlay/, pls/, temp/.
  static ValueOr<OverlayFS> open(std::string title_root, std::string data_root);

  OverlayFS(OverlayFS&&) = default;
  OverlayFS& operator=(OverlayFS&&) = delete;
  OverlayFS(const OverlayFS&) = delete;
  OverlayFS& operator=(const OverlayFS&) = delete;

  // Resolve a console path ("GAME:foo\\bar", "S:\\save.dat", ...) for
  // reading. Follows overlay/pls/temp/whiteout/title precedence.
  // Fails when nothing is visible there ("not found") or the path escapes.
  ValueOr<std::filesystem::path> resolve_read(std::string_view console_path) const;

  // Resolve for writing. GAME/G/D paths redirect into the overlay
  // (copying up the title's file first); S:/T: map straight into data dirs.
  // Never returns a path inside the title root.
  ValueOr<std::filesystem::path> resolve_write(std::string_view console_path);

  // Hide a title-rooted path (whiteout in the overlay). S:/T: files are
  // deleted directly. Fails for paths that are not visible.
  Status remove(std::string_view console_path);

  [[nodiscard]] const std::filesystem::path& title_root() const { return title_root_; }
  [[nodiscard]] const std::filesystem::path& data_root() const { return data_root_; }

 private:
  OverlayFS() = default;
  struct Split {
    char drive = 0;  // 'G' (game incl. GAME:/D:), 'S', 'T'
    std::string rel;  // normalized relative path, forward slashes
  };
  static ValueOr<Split> split(std::string_view console_path);
  [[nodiscard]] std::filesystem::path drive_root(char drive) const;
  [[nodiscard]] bool contained(const std::filesystem::path& p,
                               const std::filesystem::path& root) const;
  // Canonicalize an existing path (or its nearest existing parent) and
  // verify it stays under root. Returns the canonical path.
  ValueOr<std::filesystem::path> confine(const std::filesystem::path& p,
                                         const std::filesystem::path& root) const;
  [[nodiscard]] std::filesystem::path whiteout_path(const std::string& rel) const;

  std::filesystem::path title_root_;
  std::filesystem::path data_root_;
  std::filesystem::path overlay_root_;
  std::filesystem::path pls_root_;
  std::filesystem::path temp_root_;
};

// Shared smoke test used by the runtime CLI, the launcher CLI, and unit
// tests: read-only game drive, S:/T: round-trip, copy-up, whiteout.
Status vfs_smoke(OverlayFS& fs, std::vector<std::string>& log);

}  // namespace sb::vfs
