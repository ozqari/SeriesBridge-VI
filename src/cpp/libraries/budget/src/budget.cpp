// Residency pressure policy. Integer arithmetic throughout: usage near
// UINT64_MAX saturates, never wraps, and no float-to-int cast can go
// out of range.

#include "sb/budget.h"

#include <algorithm>

namespace sb::budget {

BudgetPolicy::BudgetPolicy(double hysteresis) : hysteresis_(hysteresis) {
  if (!(hysteresis_ >= 0.0) || !(hysteresis_ <= 0.25)) {
    hysteresis_ = 0.05;
  }
}

void BudgetPolicy::reset() { over_latched_ = false; }

namespace {
// margin = budget * h, computed in double but always < budget (h <= 0.25),
// so the narrowing cast is in range for every representable budget.
std::uint64_t margin_of(std::uint64_t budget, double h) {
  const double m = static_cast<double>(budget) * h;
  if (!(m >= 1.0)) {
    return 0;
  }
  const double cap = static_cast<double>(~std::uint64_t{0});
  return static_cast<std::uint64_t>((std::min)(m, cap - 1.0));
}

std::uint64_t sub_sat(std::uint64_t a, std::uint64_t b) { return a >= b ? a - b : 0; }
}  // namespace

Decision BudgetPolicy::evaluate(const Sample& s) {
  Decision d;
  if (s.budget_bytes == 0) {
    // No budget info (pre-init or headless test): hold new work, trim to
    // the reservation floor if one is set.
    d.pressure = Pressure::Tight;
    d.refuse_new = true;
    d.should_trim = s.reservation_bytes > 0 && s.usage_bytes > s.reservation_bytes;
    d.target_bytes = (std::min)(s.usage_bytes, s.reservation_bytes);
    return d;
  }
  const std::uint64_t margin = margin_of(s.budget_bytes, hysteresis_);
  const std::uint64_t tight_line = sub_sat(s.budget_bytes, margin);
  const std::uint64_t clear_line = sub_sat(s.budget_bytes, margin * 2 <= margin ? margin : margin * 2);

  if (over_latched_) {
    if (s.usage_bytes < clear_line) {
      over_latched_ = false;
    } else {
      d.pressure = Pressure::Over;
      d.refuse_new = true;
      d.should_trim = true;
      d.target_bytes = s.reservation_bytes > 0 ? s.reservation_bytes : clear_line;
      return d;
    }
  }
  if (s.usage_bytes > s.budget_bytes) {
    over_latched_ = true;
    d.pressure = Pressure::Over;
    d.refuse_new = true;
    d.should_trim = true;
    d.target_bytes = s.reservation_bytes > 0 ? s.reservation_bytes : clear_line;
    return d;
  }
  if (s.usage_bytes >= tight_line) {
    d.pressure = Pressure::Tight;
    d.should_trim = true;
    d.target_bytes = s.reservation_bytes > 0 ? (std::min)(s.usage_bytes, s.reservation_bytes)
                                             : tight_line;
    return d;
  }
  d.pressure = Pressure::Ok;
  d.target_bytes = s.usage_bytes;
  return d;
}

}  // namespace sb::budget
