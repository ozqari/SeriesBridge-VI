// Unit tests: residency pressure policy — thresholds, latch hysteresis,
// zero-budget hold, saturation near UINT64_MAX.

#include <cstdint>
#include <cstdio>

#include "sb/budget.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  using sb::budget::BudgetPolicy;
  using sb::budget::Pressure;
  using sb::budget::Sample;

  BudgetPolicy p;  // 5% hysteresis
  constexpr std::uint64_t kBudget = 8ull << 30;  // 8 GiB

  // Comfortably under: Ok, no action.
  {
    auto d = p.evaluate({kBudget, 4ull << 30, 2ull << 30});
    CHECK(d.pressure == Pressure::Ok && !d.refuse_new && !d.should_trim);
  }
  // At 96%: Tight, trims toward reservation.
  {
    auto d = p.evaluate({kBudget, (kBudget * 96) / 100, 2ull << 30});
    CHECK(d.pressure == Pressure::Tight && !d.refuse_new && d.should_trim);
    CHECK(d.target_bytes == 2ull << 30);
  }
  // Over budget: Over, refuse + trim to reservation.
  {
    auto d = p.evaluate({kBudget, kBudget + 1, 2ull << 30});
    CHECK(d.pressure == Pressure::Over && d.refuse_new && d.should_trim);
    CHECK(d.target_bytes == 2ull << 30);
  }
  // Latch: still Over just under budget (hysteresis), clears well under.
  {
    auto still = p.evaluate({kBudget, kBudget - 1, 2ull << 30});
    CHECK(still.pressure == Pressure::Over && still.refuse_new);
    auto clear = p.evaluate({kBudget, 4ull << 30, 2ull << 30});
    CHECK(clear.pressure == Pressure::Ok);
  }
  // No reservation: trim target is the clear line, not zero.
  {
    auto d = p.evaluate({kBudget, kBudget + 1, 0});
    CHECK(d.pressure == Pressure::Over && d.target_bytes > 0);
  }
  // Zero budget (pre-init): hold, trim to reservation.
  {
    auto d = p.evaluate({0, 100, 50});
    CHECK(d.pressure == Pressure::Tight && d.refuse_new && d.should_trim &&
          d.target_bytes == 50);
  }
  // Saturation: values near UINT64_MAX behave sanely.
  {
    BudgetPolicy q;
    auto d = q.evaluate({~std::uint64_t{0}, ~std::uint64_t{0}, 0});
    CHECK(d.pressure == Pressure::Tight && !d.refuse_new);  // == budget, inside tight band
    auto d2 = q.evaluate({~std::uint64_t{0}, ~std::uint64_t{0} - 1, 0});
    CHECK(d2.pressure == Pressure::Ok || d2.pressure == Pressure::Tight);
  }
  // Boundary: exactly at budget is Tight (not Over); reset clears latch.
  {
    p.evaluate({kBudget, kBudget + 1, 0});
    p.reset();
    auto d = p.evaluate({kBudget, kBudget, 0});
    CHECK(d.pressure == Pressure::Tight && !d.refuse_new);
  }

  std::printf("test_budget: PASS\n");
  return 0;
}
