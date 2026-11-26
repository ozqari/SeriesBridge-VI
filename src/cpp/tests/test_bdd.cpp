// Unit tests: bounded BDD core (synthetic atoms).

#include <cstdio>

#include "sb/bdd.h"

#define CHECK(cond)                                                              \
  do {                                                                           \
    if (!(cond)) {                                                               \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
      return 1;                                                                  \
    }                                                                            \
  } while (0)

int main() {
  using sb::bdd::Atom;
  using sb::bdd::AtomKind;
  using sb::bdd::Bdd;
  using sb::bdd::Node;
  Bdd b;
  Atom x{AtomKind::Lane, 10, 0};
  Atom y{AtomKind::Lane, 20, 0};
  Node nx = b.atom_node(x);
  Node ny = b.atom_node(y);
  CHECK(nx != ny && nx > sb::bdd::kTrue);
  CHECK(b.atom_node(x) == nx);  // interned
  // and/or/not terminal folding.
  CHECK(b.apply_and(sb::bdd::kFalse, nx).value() == sb::bdd::kFalse);
  CHECK(b.apply_and(sb::bdd::kTrue, nx).value() == nx);
  CHECK(b.apply_or(sb::bdd::kTrue, nx).value() == sb::bdd::kTrue);
  CHECK(b.apply_or(sb::bdd::kFalse, nx).value() == nx);
  CHECK(b.apply_not(sb::bdd::kTrue).value() == sb::bdd::kFalse);
  auto x_and_y = b.apply_and(nx, ny);
  auto x_or_y = b.apply_or(nx, ny);
  CHECK(x_and_y.ok() && x_or_y.ok() && x_and_y.value() != x_or_y.value());
  // implies / disjoint without building the conjunction.
  CHECK(b.implies(x_and_y.value(), nx));
  CHECK(b.implies(nx, x_or_y.value()));
  CHECK(!b.implies(nx, ny));
  CHECK(b.implies(sb::bdd::kFalse, nx) && b.implies(nx, sb::bdd::kTrue));
  CHECK(b.disjoint(b.apply_not(nx).value(), x_and_y.value()));
  CHECK(!b.disjoint(nx, x_or_y.value()));
  CHECK(b.disjoint(sb::bdd::kFalse, nx));
  // exists(): quantifying x away from (x & y) leaves y.
  {
    auto e = b.exists(x_and_y.value(),
                      [](const Atom& a) { return a.kind == AtomKind::Lane && a.a == 10; });
    CHECK(e.ok() && e.value() == ny);
  }
  // mk() drops lo == hi; budgets hold small builds.
  {
    auto m = b.mk(x, nx, nx);
    CHECK(m.ok() && m.value() == nx);
    CHECK(b.size() < sb::bdd::kMaxNodes);
    auto w = b.within([&]() { return b.apply_and(nx, ny); });
    CHECK(w.ok());
  }
  CHECK(sb::bdd::kExecSlot == 126 && sb::bdd::kVccSlot == 106);
  CHECK(sb::bdd::kSccSlot == 128 && sb::bdd::kMaxRounds == 256);
  std::printf("test_bdd: PASS\n");
  return 0;
}
