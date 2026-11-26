#pragma once
// XGameSave offline layout (portable path math only, no filesystem writes).
//
// Layout facts from the fetched XCL code
// (scratch/code/xcl/crates/xcl/src/hle/xgameruntime/gamesave.rs):
//   <data>/gamesave/<config id>/<container>/b/<blob> + `display` file.
//   Offline: no cloud sync. QUOTA = 256 MiB (GDK default) reported via
//   XGameSaveGetRemainingQuota (used - committed, clamped at 0).
//   enc(): alnum + "._- " kept, others as %XX; device names (CON/PRN/AUX/
//   NUL/COMn/LPTn, any extension), all-dots names, and trailing dot/space
//   get one more char escaped. `~` always encodes as %7E so no encoded
//   blob name starts with TMP_PREFIX. dec() reverses %XX.
//   TMP_PREFIX = "~xcltmp." for atomic-write temp files next to blobs;
//   writes go through a temp file (no partial blobs on crash).
//   Container names: non-empty, <= 256 bytes (else E_GS_INVALID_CONTAINER_NAME).
// No I/O here: pure name/layout computation + quota math for tests and the
// future save backend.

#include <cstdint>
#include <string>

#include "sb/result.h"

namespace sb::gamesave {

inline constexpr long long kQuotaBytes = 256ll << 20;
inline constexpr const char* kTmpPrefix = "~xcltmp.";
inline constexpr std::size_t kMaxContainerName = 256;

// Percent-encode a container/blob/config name per XCL enc().
[[nodiscard]] std::string encode_name(const std::string& name);
// Reverse %XX encoding (invalid sequences pass through literally).
[[nodiscard]] std::string decode_name(const std::string& file);
[[nodiscard]] Status validate_container_name(const std::string& name);

// <data>/gamesave/<enc(config or "default")>
[[nodiscard]] std::string provider_dir(const std::string& data_dir, const std::string& config);
// <provider>/<enc(container)>
[[nodiscard]] ValueOr<std::string> container_dir(const std::string& provider,
                                                 const std::string& container);
// <container>/b/<enc(blob)> and <container>/display
[[nodiscard]] std::string blob_path(const std::string& container, const std::string& blob);
[[nodiscard]] std::string display_path(const std::string& container);
// Temp file next to the final path (atomic write then rename).
[[nodiscard]] std::string tmp_for(const std::string& final_path, std::uint64_t counter);
// Remaining quota (never negative).
[[nodiscard]] long long remaining_quota(long long used_bytes);

}  // namespace sb::gamesave
