// Unit tests: DXGI budget mirror — struct semantics, reservation rules,
// UMA vs discrete pools, fake sampler + BudgetPolicy wiring.

#include <cstdint>
#include <cstdio>

#include "sb/budget.h"
#include "sb/dxgi_budget.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  using sb::dxgi::AdapterMemory;
  using sb::dxgi::FakeSampler;
  using sb::dxgi::VideoMemoryInfo;

  // Reservation fits inside allowance + budget.
  {
    VideoMemoryInfo info{8ull << 30, 4ull << 30, 4ull << 30, 2ull << 30};
    CHECK(sb::dxgi::validate_reservation(info, 2ull << 30).ok());
    CHECK(sb::dxgi::validate_reservation(info, 6ull << 30).ok());  // avail+current
    CHECK(!sb::dxgi::validate_reservation(info, 7ull << 30).ok());
    CHECK(!sb::dxgi::validate_reservation(info, 9ull << 30).ok());  // over budget
  }
  // Zero budget (pre-init): allowance still gates the request.
  {
    VideoMemoryInfo info{0, 0, 100, 0};
    CHECK(sb::dxgi::validate_reservation(info, 100).ok());
    CHECK(!sb::dxgi::validate_reservation(info, 101).ok());
  }
  // UMA has no second pool; discrete budgets both.
  {
    AdapterMemory uma;
    uma.uma = true;
    uma.local = {8ull << 30, 4ull << 30, 0, 0};
    uma.has_non_local = false;
    CHECK(uma.uma && !uma.has_non_local);
    AdapterMemory discrete;
    discrete.uma = false;
    discrete.has_non_local = true;
    CHECK(!discrete.uma && discrete.has_non_local);
  }
  // Fake sampler replays the script, then sticks on the last sample.
  {
    AdapterMemory a, b;
    a.local = {8ull << 30, 1ull << 30, 0, 0};
    b.local = {8ull << 30, 9ull << 30, 0, 0};
    FakeSampler sampler({a, b});
    auto first = sampler.poll();
    auto second = sampler.poll();
    auto third = sampler.poll();
    CHECK(first.ok() && second.ok() && third.ok());
    CHECK(first.value().local.usage_bytes == (1ull << 30));
    CHECK(third.value().local.usage_bytes == (9ull << 30));  // sticks
  }
  // Wiring: query result -> policy sample -> Over when usage > budget.
  {
    sb::budget::BudgetPolicy policy;
    VideoMemoryInfo info{8ull << 30, 9ull << 30, 0, 2ull << 30};
    auto d = policy.evaluate(sb::dxgi::to_sample(info));
    CHECK(d.pressure == sb::budget::Pressure::Over && d.refuse_new);
    CHECK(d.target_bytes == (2ull << 30));
  }

  std::printf("test_dxgi: PASS\n");
  return 0;
}
