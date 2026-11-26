#pragma once
// Flip-model swapchain + presentation rules (portable validation, no D3D12).
//
// Sources (fetched to scratch/refs/):
//   ms-swap-chains.html       -> D3D12 supports ONLY DXGI_SWAP_EFFECT_FLIP_*
//                                (buffer count > 1); buffers never change
//                                except via ResizeBuffers/ResizeTarget; order
//                                from GetBuffer never changes; back buffer must
//                                be in PRESENT state or Present fails with
//                                INVALID_CALL; tearing path needs
//                                ALLOW_TEARING + Present(0, ALLOW_TEARING) +
//                                CheckFeatureSupport(TEARING) verification;
//                                limit CPU frames in flight (fence) to avoid
//                                input-latency queue growth.
//   ms-dxgi-best-practices.html + ms-setfullscreenstate.html
//                             -> windowed<->fullscreen goes through
//                                SetFullscreenState + ResizeBuffers; FSO, not
//                                exclusive fullscreen; SetFullscreenState(FALSE)
//                                before final release.
//
// This library validates descriptions, present calls, and fullscreen
// transitions, and paces CPU frames. It draws nothing.

#include <cstdint>

#include "sb/result.h"

namespace sb::present {

enum class SwapEffect {
  FlipSequential,  // DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL
  FlipDiscard,     // DXGI_SWAP_EFFECT_FLIP_DISCARD
  Other,           // bitblt / legacy: rejected on D3D12
};

struct SwapDesc {
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::uint32_t buffer_count = 0;  // must be > 1 for flip
  SwapEffect effect = SwapEffect::FlipDiscard;
  bool allow_tearing = false;  // DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING
};

struct PresentArgs {
  std::uint32_t sync_interval = 1;  // 0 = immediate; 1..4 = vsync chain
  bool allow_tearing = false;       // DXGI_PRESENT_ALLOW_TEARING
};

// Description validation. tearing_supported is the runtime
// CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING) answer.
[[nodiscard]] Status validate_create(const SwapDesc& desc, bool tearing_supported);

// Present-call validation. back_buffer_in_present_state mirrors the
// D3D12_RESOURCE_STATE_PRESENT requirement.
[[nodiscard]] Status validate_present(const SwapDesc& desc, const PresentArgs& args,
                                      bool tearing_supported,
                                      bool back_buffer_in_present_state);

// CPU frame-flight pacer: at most (buffer_count - 1) frames ahead of the
// GPU fence, per the frame-pacing tip. Pure counter, no OS waits.
class FramePacer {
 public:
  explicit FramePacer(std::uint32_t buffer_count);
  // Returns false when the CPU must wait for the GPU fence first.
  bool try_begin_frame();
  void end_frame(std::uint64_t fence_value);
  [[nodiscard]] std::uint32_t in_flight() const { return in_flight_; }
  [[nodiscard]] std::uint32_t max_in_flight() const { return max_in_flight_; }

 private:
  std::uint32_t max_in_flight_ = 1;
  std::uint32_t in_flight_ = 0;
};

// Fullscreen-transition state machine: SetFullscreenState arms a pending
// ResizeBuffers; release() refuses while fullscreen is still active.
class Swapchain {
 public:
  explicit Swapchain(SwapDesc desc);
  [[nodiscard]] Status set_fullscreen(bool fullscreen);
  [[nodiscard]] Status resize_buffers(std::uint32_t width, std::uint32_t height,
                                      std::uint32_t count);
  [[nodiscard]] Status release();
  [[nodiscard]] bool needs_resize() const { return needs_resize_; }
  [[nodiscard]] bool fullscreen() const { return fullscreen_; }
  [[nodiscard]] const SwapDesc& desc() const { return desc_; }

 private:
  SwapDesc desc_;
  bool fullscreen_ = false;
  bool needs_resize_ = false;
};

}  // namespace sb::present
