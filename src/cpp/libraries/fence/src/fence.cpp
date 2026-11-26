// Fence completion checks: sentinel, target compare, message shapes.

#include "sb/fence.h"

#include <cstdio>

namespace sb::fence {

State check(std::uint64_t completed, std::uint64_t target) {
  // Removal precedes completion, even for target 0.
  if (completed == kRemovedSentinel) return State::Removed;
  return completed >= target ? State::Ready : State::Pending;
}

State resample(std::uint64_t fresh_completed, std::uint64_t target) {
  // Every wake/timeout resamples: a reused event may have fired early.
  return check(fresh_completed, target);
}

std::string timeout_message(std::uint32_t timeout_ms) {
  char buf[96];
  std::snprintf(buf, sizeof(buf), "GPU fence still pending after %u ms",
                timeout_ms);
  return buf;
}

std::string unexpected_wait_message(std::uint32_t status) {
  char buf[96];
  std::snprintf(buf, sizeof(buf), "WaitForSingleObject returned %#x",
                status);
  return buf;
}

}  // namespace sb::fence
