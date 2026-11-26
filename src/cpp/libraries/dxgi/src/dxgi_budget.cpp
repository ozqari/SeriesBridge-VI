// DXGI budget mirror: validation + fake sampler. Integer-only; no OS calls.

#include "sb/dxgi_budget.h"

#include <utility>

namespace sb::dxgi {

Status validate_reservation(const VideoMemoryInfo& info, std::uint64_t request_bytes) {
  // Saturating allowance: what the OS still lets us reserve plus what we
  // already hold. available_for_reservation is the *remaining* allowance.
  const std::uint64_t allowance =
      info.available_for_reservation_bytes + info.current_reservation_bytes >=
              info.available_for_reservation_bytes
          ? info.available_for_reservation_bytes + info.current_reservation_bytes
          : ~std::uint64_t{0};
  if (request_bytes > allowance) {
    return Status::Fail("reservation exceeds OS allowance (available + current)");
  }
  if (info.budget_bytes != 0 && request_bytes > info.budget_bytes) {
    return Status::Fail("reservation exceeds current budget");
  }
  return Status::Ok();
}

FakeSampler::FakeSampler(std::vector<AdapterMemory> script)
    : script_(std::move(script)) {
  if (script_.empty()) {
    script_.push_back(AdapterMemory{});
  }
}

ValueOr<AdapterMemory> FakeSampler::poll() {
  changed_ = false;
  if (cursor_ < script_.size()) {
    return ValueOr<AdapterMemory>::Of(script_[cursor_++]);
  }
  return ValueOr<AdapterMemory>::Of(script_.back());
}

}  // namespace sb::dxgi
