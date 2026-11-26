// Unit tests: fence completion checks (synthetic samples).

#include <cstdio>

#include "sb/fence.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  using sb::fence::State;
  // Fast path: completed >= target needs no event registration.
  CHECK(sb::fence::check(7, 7) == State::Ready);
  CHECK(sb::fence::check(9, 7) == State::Ready);
  CHECK(sb::fence::check(6, 7) == State::Pending);
  // Removal precedes completion, even for target 0.
  CHECK(sb::fence::check(sb::fence::kRemovedSentinel, 0) == State::Removed);
  CHECK(sb::fence::check(sb::fence::kRemovedSentinel, 7) == State::Removed);
  // Resample rule: stale wakes re-read before concluding.
  CHECK(sb::fence::resample(7, 7) == State::Ready);
  CHECK(sb::fence::resample(6, 7) == State::Pending);
  CHECK(sb::fence::resample(sb::fence::kRemovedSentinel, 7) ==
        State::Removed);
  // Message shapes.
  CHECK(sb::fence::timeout_message(0) ==
        "GPU fence still pending after 0 ms");
  CHECK(sb::fence::unexpected_wait_message(0x102).find("0x102") !=
        std::string::npos);
  std::printf("test_fence: PASS\n");
  return 0;
}
