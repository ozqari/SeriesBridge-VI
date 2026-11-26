#pragma once
// D3D12 fence completion-check logic (portable core; no ID3D12Fence here).
//
// Check facts from the fetched XCL code
// (scratch/code/xcl/crates/xcl/src/gpu/fence.rs, GPL-2.0-only —
// independent implementation of the observed rules, no code copied):
//   A completed value of u64::MAX means the device was removed (monitored
//   fences are signaled to MAX on removal); removal precedes completion,
//   even for target 0, and the reason defaults to DEVICE_REMOVED.
//   Fast path: completed >= target answers without registering an event.
//   A reused event can wake for an earlier registration, so every wake or
//   timeout MUST resample the fence before concluding (stale wakes + a
//   racing signal both observed in the mock tests).
//   Error shapes: Timeout(ms) "GPU fence still pending after {ms} ms";
//     Api(op) "{op} failed: ..."; UnexpectedWait(status) wait-status hex;
//     Removed lists the removal code.

#include <cstdint>
#include <string>

namespace sb::fence {

inline constexpr std::uint64_t kRemovedSentinel = 0xFFFF'FFFF'FFFF'FFFFull;

enum class State { Ready, Pending, Removed };

// Pure completion sample: removal first, then the target comparison.
[[nodiscard]] State check(std::uint64_t completed, std::uint64_t target);

// After a wake/timeout with a fresh sample: the resample rule.
[[nodiscard]] State resample(std::uint64_t fresh_completed,
                             std::uint64_t target);

[[nodiscard]] std::string timeout_message(std::uint32_t timeout_ms);
[[nodiscard]] std::string unexpected_wait_message(std::uint32_t status);

}  // namespace sb::fence
