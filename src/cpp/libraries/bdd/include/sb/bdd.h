#pragma once
// Reduced ordered BDD core for lane-mask conditions (portable, bounded).
//
// Algorithm facts from the fetched XCL code
// (scratch/code/xcl/crates/xcl/src/gpu/recomp/lane_masks.rs, GPL-2.0-only —
// independent implementation of the described BDD, no code copied):
//   Nodes: 0 false, 1 true; others (atom, low, high) with smaller atoms on
//     top; mk() drops lo == hi and interns (atom, lo, high).
//   apply() sorts operands by id and folds terminals: And+false -> false,
//     Or+true -> true, And+true/Or+Xor+false -> other, equal -> (Xor:false).
//   Budgets: MAX_NODES 1<<20 total; within() caps growth at STEP_NODES
//     1<<9 for weaken-able results; reach fixpoint runs MAX_ROUNDS 256.
//   Slots: EXEC 126, VCC 106, SCC-join slot 128. LaunchExec: All (kernel/
//     compute: every running lane in EXEC) vs Unknown (pixel: helper lanes
//     start outside EXEC). SccKind: Uniform / Any (mask != 0) / All
//     (a == b) / Unknown.
//   Atoms: Lane(pc) / Scc(pc) / Opaque(pc, reg) / Join(slot, block) /
//     Launch — here (kind, a, b) triples so the core stays ISA-free.

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "sb/result.h"

namespace sb::bdd {

inline constexpr std::size_t kMaxNodes = 1u << 20;
inline constexpr std::size_t kStepNodes = 1u << 9;
inline constexpr int kMaxRounds = 256;
inline constexpr int kExecSlot = 126;
inline constexpr int kVccSlot = 106;
inline constexpr int kSccSlot = 128;

using Node = std::uint32_t;
inline constexpr Node kFalse = 0;
inline constexpr Node kTrue = 1;

enum class AtomKind : std::uint8_t { Lane, Scc, Opaque, Join, Launch };

struct Atom {
  AtomKind kind = AtomKind::Launch;
  std::uint64_t a = 0;
  std::uint64_t b = 0;
};

[[nodiscard]] bool operator<(const Atom& l, const Atom& r);
[[nodiscard]] bool operator==(const Atom& l, const Atom& r);

enum class LaunchExec { All, Unknown };
enum class SccKind { Uniform, Any, All, Unknown };

class Bdd {
 public:
  Bdd();

  // The function "atom v" (always built; weakened results fall back to it).
  [[nodiscard]] Node atom_node(const Atom& v);
  // Weaken-able scope: growth beyond size+STEP_NODES fails (nodes made so
  // far stay valid, as upstream).
  template <typename F>
  auto within(F&& f) -> decltype(f()) {
    const std::size_t saved = limit_;
    limit_ = (nodes_.size() + kStepNodes < kMaxNodes)
                 ? nodes_.size() + kStepNodes
                 : kMaxNodes;
    auto r = f();
    limit_ = saved;
    return r;
  }

  [[nodiscard]] ValueOr<Node> mk(Atom v, Node lo, Node hi);
  [[nodiscard]] ValueOr<Node> apply_and(Node a, Node b);
  [[nodiscard]] ValueOr<Node> apply_or(Node a, Node b);
  [[nodiscard]] ValueOr<Node> apply_not(Node a);
  // a -> b without building a & !b.
  [[nodiscard]] bool implies(Node a, Node b) const;
  // a & b is false, without building it.
  [[nodiscard]] bool disjoint(Node a, Node b) const;
  // a with atoms matching drop() existentially quantified away.
  [[nodiscard]] ValueOr<Node> exists(
      Node a, const std::function<bool(const Atom&)>& drop);

  [[nodiscard]] std::size_t size() const { return nodes_.size(); }

 private:
  struct Key {
    Atom atom;
    Node lo = 0, hi = 0;
  };
  struct KeyLess {
    bool operator()(const Key& l, const Key& r) const;
  };
  std::vector<std::pair<Atom, std::pair<Node, Node>>> nodes_;
  std::map<Key, Node, KeyLess> unique_;
  std::map<std::tuple<int, Node, Node>, Node> memo_;
  std::size_t limit_ = kMaxNodes;

  ValueOr<Node> apply(int op, Node a, Node b);
  bool implies_in(Node a, Node b, std::vector<std::pair<Node, Node>>* seen) const;
  bool disjoint_in(Node a, Node b,
                   std::vector<std::pair<Node, Node>>* seen) const;
  ValueOr<Node> exists_in(Node a,
                          const std::function<bool(const Atom&)>& drop,
                          std::map<Node, Node>* memo);
};

}  // namespace sb::bdd
