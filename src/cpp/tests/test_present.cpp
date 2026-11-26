// Unit tests: flip-model swapchain validation, present rules, frame pacer,
// fullscreen state machine.

#include <cstdio>

#include "sb/present.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  using sb::present::PresentArgs;
  using sb::present::SwapDesc;
  using sb::present::SwapEffect;

  const SwapDesc good{1920, 1080, 3, SwapEffect::FlipDiscard, false};
  CHECK(sb::present::validate_create(good, false).ok());

  // Legacy blit effects are rejected on D3D12.
  {
    SwapDesc blit{1920, 1080, 2, SwapEffect::Other, false};
    CHECK(!sb::present::validate_create(blit, false).ok());
  }
  // Flip needs at least 2 buffers.
  {
    SwapDesc one{1920, 1080, 1, SwapEffect::FlipDiscard, false};
    CHECK(!sb::present::validate_create(one, false).ok());
  }
  // Tearing flag requires runtime support.
  {
    SwapDesc tear{1920, 1080, 2, SwapEffect::FlipDiscard, true};
    CHECK(!sb::present::validate_create(tear, false).ok());
    CHECK(sb::present::validate_create(tear, true).ok());
  }
  // Present must be in PRESENT state; tearing needs sync 0 + flags.
  {
    PresentArgs vsync{1, false};
    CHECK(sb::present::validate_present(good, vsync, false, true).ok());
    CHECK(!sb::present::validate_present(good, vsync, false, false).ok());
    PresentArgs tear{0, true};
    CHECK(!sb::present::validate_present(good, tear, false, true).ok());
    SwapDesc tear_chain{1920, 1080, 2, SwapEffect::FlipDiscard, true};
    CHECK(sb::present::validate_present(tear_chain, tear, true, true).ok());
    PresentArgs bad_tear{1, true};
    CHECK(!sb::present::validate_present(tear_chain, bad_tear, true, true).ok());
  }
  // Frame pacer: triple-buffered allows 2 frames in flight.
  {
    sb::present::FramePacer pacer(3);
    CHECK(pacer.max_in_flight() == 2);
    CHECK(pacer.try_begin_frame());
    CHECK(pacer.try_begin_frame());
    CHECK(!pacer.try_begin_frame());
    pacer.end_frame(1);
    CHECK(pacer.try_begin_frame());
  }
  // Fullscreen transition arms resize; release refuses while fullscreen.
  {
    sb::present::Swapchain sc(good);
    CHECK(sc.set_fullscreen(true).ok() && sc.needs_resize());
    CHECK(!sc.release().ok());
    CHECK(sc.resize_buffers(1920, 1080, 0).ok() && !sc.needs_resize());
    CHECK(!sc.release().ok());  // still fullscreen
    CHECK(sc.set_fullscreen(false).ok());
    CHECK(sc.resize_buffers(1280, 720, 0).ok());
    CHECK(sc.release().ok());
  }

  std::printf("test_present: PASS\n");
  return 0;
}
