#pragma once
// Residency pressure policy from the D3D12 memory-management docs
// (fetched to scratch/refs/): "classify, budget and stream".
//
// The GPU cannot page-fault, so everything it may touch must be resident;
// the OS budget fluctuates (background apps, app switching) and is observed
// through QueryVideoMemoryInfo + budget-change notifications. A reservation
// is only a low-settings hint: it never raises the budget and is not
// guaranteed while backgrounded. Over budget, the process is frozen or
// creation fails -- so the policy refuses new work BEFORE that happens.
//
// This is pure decision logic over injected samples (fully testable). The
// Windows sampler that feeds it (IDXGIAdapter3) lands with the D3D12 work.

#include <cstdint>

namespace sb::budget {

struct Sample {
  std::uint64_t budget_bytes = 0;
  std::uint64_t usage_bytes = 0;
  std::uint64_t reservation_bytes = 0;  // our low-settings floor
};

enum class Pressure { Ok, Tight, Over };

struct Decision {
  Pressure pressure = Pressure::Ok;
  bool refuse_new = false;  // fail the allocation now with a clear reason
  bool should_trim = false;  // evict/stream down toward the reservation
  std::uint64_t target_bytes = 0;  // usage ceiling to restore
};

class BudgetPolicy {
 public:
  // hysteresis: fraction of budget separating Tight from Ok, and Over from
  // Tight release (sticky Over needs usage well under budget to clear, so
  // the policy does not oscillate at the boundary).
  explicit BudgetPolicy(double hysteresis = 0.05);

  Decision evaluate(const Sample& sample);
  void reset();

 private:
  double hysteresis_;
  bool over_latched_ = false;
};

}  // namespace sb::budget
