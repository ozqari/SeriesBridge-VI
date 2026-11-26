// Flip-model present validation + frame pacing + fullscreen state machine.

#include "sb/present.h"

namespace sb::present {

namespace {
constexpr std::uint32_t kMaxExtent = 16384;
constexpr std::uint32_t kMaxBuffers = 16;
}  // namespace

Status validate_create(const SwapDesc& desc, bool tearing_supported) {
  if (desc.effect != SwapEffect::FlipSequential && desc.effect != SwapEffect::FlipDiscard) {
    return Status::Fail("D3D12 requires FLIP_SEQUENTIAL or FLIP_DISCARD");
  }
  if (desc.buffer_count < 2 || desc.buffer_count > kMaxBuffers) {
    return Status::Fail("flip-model buffer count must be 2..16");
  }
  if (desc.width == 0 || desc.height == 0 || desc.width > kMaxExtent ||
      desc.height > kMaxExtent) {
    return Status::Fail("swapchain extent out of range");
  }
  if (desc.allow_tearing && !tearing_supported) {
    return Status::Fail("ALLOW_TEARING set but tearing not supported");
  }
  return Status::Ok();
}

Status validate_present(const SwapDesc& desc, const PresentArgs& args, bool tearing_supported,
                        bool back_buffer_in_present_state) {
  if (!back_buffer_in_present_state) {
    return Status::Fail("back buffer must be in PRESENT state (else INVALID_CALL)");
  }
  if (args.sync_interval > 4) {
    return Status::Fail("sync interval out of range 0..4");
  }
  if (args.allow_tearing) {
    if (args.sync_interval != 0) {
      return Status::Fail("tearing present requires sync interval 0");
    }
    if (!desc.allow_tearing || !tearing_supported) {
      return Status::Fail("tearing present without ALLOW_TEARING + support");
    }
  }
  return Status::Ok();
}

FramePacer::FramePacer(std::uint32_t buffer_count) {
  max_in_flight_ = buffer_count > 1 ? buffer_count - 1 : 1;
}

bool FramePacer::try_begin_frame() {
  if (in_flight_ >= max_in_flight_) {
    return false;
  }
  ++in_flight_;
  return true;
}

void FramePacer::end_frame(std::uint64_t /*fence_value*/) {
  if (in_flight_ > 0) {
    --in_flight_;
  }
}

Swapchain::Swapchain(SwapDesc desc) : desc_(desc) {}

Status Swapchain::set_fullscreen(bool fullscreen) {
  if (fullscreen_ == fullscreen) {
    return Status::Ok();
  }
  fullscreen_ = fullscreen;
  needs_resize_ = true;  // ResizeBuffers must follow the transition.
  return Status::Ok();
}

Status Swapchain::resize_buffers(std::uint32_t width, std::uint32_t height,
                                 std::uint32_t count) {
  SwapDesc next = desc_;
  next.width = width;
  next.height = height;
  if (count != 0) {
    next.buffer_count = count;
  }
  // Tearing support is a device property; assume still supported if it was
  // set. Real CheckFeatureSupport re-query happens in the D3D12 backend.
  Status st = validate_create(next, /*tearing_supported=*/true);
  if (!st.ok()) {
    return st;
  }
  desc_ = next;
  needs_resize_ = false;
  return Status::Ok();
}

Status Swapchain::release() {
  if (fullscreen_) {
    return Status::Fail("SetFullscreenState(FALSE) required before release");
  }
  return Status::Ok();
}

}  // namespace sb::present
