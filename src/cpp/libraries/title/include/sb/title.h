#pragma once
// Title resolution from MicrosoftGame.config (portable, read-only).
//
// Rules from the fetched XCL code
// (scratch/code/xcl/crates/xcl/src/launcher.rs, GPL-2.0-only —
// independent implementation of the observed algorithms, no code copied):
//   decode_text: BOM FF FE -> UTF-16LE, FE FF -> UTF-16BE (odd body fails),
//     else UTF-8 (invalid fails); decode_game_config strips <!-- --> comments
//     (unterminated swallows the rest) so commented-out elements are ignored.
//   xml_attrs(xml, tag, attr): every `<tag` with a tag-boundary next char
//     (whitespace, '/', '>'), attr matched as `attr="` at a whitespace
//     boundary, value to the next `"`.
//   xml_unescape: &amp; &lt; &gt; &quot; &apos;, numeric &#39; / &#x27;;
//     anything else stays written (unknown entities keep the '&').
//   display_name: ShellVisuals DefaultDisplayName, dropped when empty or an
//     `ms-resource:` reference. read_game_config: Executable Names +
//     Identity Name. sanitize: non [alnum._-] -> '_', empty -> "title".
//   pick rule: config-listed exes first (missing file -> error naming the
//     list + folder); else top-level exes, else depth-2; exactly 1 wins,
//     0 -> "no game .exe file in ...", N -> "several .exe files (...)".
//   The launcher binary itself (by name/canonical/bytes) is never a
//     candidate; the package root is the nearest ancestor (<= 4 up) whose
//     config names the exe. FS walking stays in the Qt shell; this library
//     holds the pure parsing + decision core.

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "sb/result.h"

namespace sb::title {

[[nodiscard]] std::optional<std::string> decode_text(const std::uint8_t* bytes,
                                                     std::size_t count);
[[nodiscard]] std::string without_comments(const std::string& xml);
[[nodiscard]] std::optional<std::string> decode_game_config(
    const std::uint8_t* bytes, std::size_t count);

[[nodiscard]] std::vector<std::string> xml_attrs(const std::string& xml,
                                                const std::string& tag,
                                                const std::string& attr);
[[nodiscard]] std::string xml_unescape(const std::string& v);

// ShellVisuals DefaultDisplayName from decoded config text (no ms-resource).
[[nodiscard]] std::optional<std::string> display_name_from_config(
    const std::string& xml);
// (Executable Names, Identity Name) from decoded config text.
[[nodiscard]] std::pair<std::vector<std::string>, std::optional<std::string>>
read_game_config(const std::string& xml);

[[nodiscard]] std::string sanitize_title(const std::string& raw);

// Pure pick decision over already-listed candidates (relative names).
struct Pick {
  bool ok = false;
  std::string exe;    // winner when ok
  std::string error;  // message when !ok
};

[[nodiscard]] Pick decide_pick(const std::string& root_display,
                               const std::vector<std::string>& top,
                               const std::vector<std::string>& deep);

// Config-listed exe choice: first existing candidate wins; all missing is
// an error naming the list and the folder.
[[nodiscard]] Pick decide_config_exe(
    const std::string& root_display,
    const std::vector<std::string>& listed,
    const std::vector<std::string>& existing);

}  // namespace sb::title
