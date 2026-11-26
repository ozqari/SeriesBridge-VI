// UMA window math: alignment, caps, index/offset, no-straddle rule.

#include "sb/uma.h"

namespace sb::uma {

Status validate_window_count(unsigned windows, bool heap_windows) {
  if (windows != kMaxWindowsLegacy && windows != 8u && windows != kMaxWindowsHeap) {
    return Status::Fail("windows must be 4, 8, or 16");
  }
  if (windows > kMaxWindowsLegacy && !heap_windows) {
    return Status::Fail("8/16 windows need heap windows enabled");
  }
  return Status::Ok();
}

Status validate_base(std::uint64_t base) {
  if (base % kWindow != 0) {
    return Status::Fail("UMA base must be 4 GiB aligned");
  }
  return Status::Ok();
}

Status validate_layout(std::uint64_t base, std::size_t total_bytes, unsigned windows,
                       bool heap_windows) {
  if (!validate_window_count(windows, heap_windows).ok()) {
    return Status::Fail("bad window count");
  }
  if (!validate_base(base).ok()) {
    return Status::Fail("bad base alignment");
  }
  if (total_bytes == 0 || total_bytes % kGrain != 0) {
    return Status::Fail("size must be a non-zero multiple of 64 KiB");
  }
  const std::size_t cap = static_cast<std::size_t>(windows) * kMaxSize;
  if (total_bytes > cap) {
    return Status::Fail("size exceeds windows * MAX_SIZE");
  }
  return Status::Ok();
}

ValueOr<unsigned> window_index(std::uint64_t address, std::uint64_t base, unsigned windows) {
  if (!validate_base(base).ok()) {
    return ValueOr<unsigned>::Err("bad base alignment");
  }
  if (address < base) {
    return ValueOr<unsigned>::Err("address below aperture");
  }
  const std::uint64_t idx = (address >> 32u) - (base >> 32u);
  if (idx >= windows) {
    return ValueOr<unsigned>::Err("address outside aperture");
  }
  return ValueOr<unsigned>::Of(static_cast<unsigned>(idx));
}

Status check_no_straddle(std::uint32_t offset, std::size_t size) {
  if (size == 0 || size > kWindow) {
    return Status::Fail("bad allocation size");
  }
  const std::uint64_t end = static_cast<std::uint64_t>(offset) + size;
  if (end > kWindow) {
    return Status::Fail("allocation straddles windows");
  }
  return Status::Ok();
}

}  // namespace sb::uma
