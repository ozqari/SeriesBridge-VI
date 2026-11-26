#pragma once
// Portable mirror of the DXGI video-memory budgeting query.
//
// Source: fetched MS docs in scratch/refs/:
//   ms-dxgi-budget.html      -> DXGI_QUERY_VIDEO_MEMORY_INFO { Budget,
//                                CurrentUsage, AvailableForReservation,
//                                CurrentReservation }
//   ms-d3d12-residency.html  -> budget fluctuates, poll + budget-change event,
//                                reservation is a low-settings hint that never
//                                raises the budget and is not guaranteed while
//                                backgrounded; over budget -> freeze / creation
//                                failure; UMA = one pool, discrete = two pools.
//
// No Windows headers here: this is the portable shape + validation + a fake
// sampler for tests. The real IDXGIAdapter3::QueryVideoMemoryInfo sampler
// lands with the D3D12 backend and feeds these structs unchanged.

#include <cstdint>
#include <string>
#include <vector>

#include "sb/budget.h"
#include "sb/result.h"

namespace sb::dxgi {

// Byte-exact field set of DXGI_QUERY_VIDEO_MEMORY_INFO (dxgi1_4.h).
struct VideoMemoryInfo {
  std::uint64_t budget_bytes = 0;  // OS-provided target; usage above it risks
                                   // stutter / freeze / creation failure.
  std::uint64_t usage_bytes = 0;   // this process' current video-memory use.
  std::uint64_t available_for_reservation_bytes = 0;  // still reservable via
                                                      // SetVideoMemoryReservation.
  std::uint64_t current_reservation_bytes = 0;  // our minimum-working-set hint.
};

// Which memory pool a sample belongs to. UMA adapters have one pool (local);
// discrete adapters budget local (video) and non-local (system) separately.
// The kernel may spill discrete over-budget heaps to system memory only as a
// last resort, so both pools must be budgeted, never relied on for overflow.
enum class SegmentGroup { Local, NonLocal };

// One adapter's view: UMA ignores non_local (has_non_local == false).
struct AdapterMemory {
  bool uma = true;
  VideoMemoryInfo local;
  VideoMemoryInfo non_local;
  bool has_non_local = false;
};

// Reservation request validation. A request is honoured only when it fits
// inside the OS allowance (available + already-reserved) and inside the
// current budget. It never raises the budget; backgrounded apps may lose
// even the reservation, so callers must still handle trim/freeze.
[[nodiscard]] Status validate_reservation(const VideoMemoryInfo& info,
                                          std::uint64_t request_bytes);

// Convert a query result into the input of the residency pressure policy.
[[nodiscard]] inline budget::Sample to_sample(const VideoMemoryInfo& info) {
  return budget::Sample{info.budget_bytes, info.usage_bytes,
                        info.current_reservation_bytes};
}

// Portable sampler seam. The D3D12 backend implements this with
// IDXGIAdapter3::QueryVideoMemoryInfo +
// RegisterVideoMemoryBudgetChangeNotificationEvent; tests and headless
// runs use FakeSampler below.
class IBudgetSampler {
 public:
  virtual ~IBudgetSampler() = default;
  virtual ValueOr<AdapterMemory> poll() = 0;
  // True since the last poll when the OS signalled a budget change.
  // Mirrors the budget-change notification event; purely advisory.
  [[nodiscard]] virtual bool budget_changed() const = 0;
};

// Deterministic scripted sampler for unit tests and the --budget-smoke path.
class FakeSampler final : public IBudgetSampler {
 public:
  explicit FakeSampler(std::vector<AdapterMemory> script);

  ValueOr<AdapterMemory> poll() override;
  [[nodiscard]] bool budget_changed() const override { return changed_; }
  void signal_budget_change() { changed_ = true; }

 private:
  std::vector<AdapterMemory> script_;
  std::size_t cursor_ = 0;
  bool changed_ = false;
};

}  // namespace sb::dxgi
