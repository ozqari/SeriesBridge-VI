// Bounded BDD core: interned nodes, sorted apply, weaken-able scopes.

#include "sb/bdd.h"

#include <algorithm>

namespace sb::bdd {

bool operator<(const Atom& l, const Atom& r) {
  if (static_cast<int>(l.kind) != static_cast<int>(r.kind)) {
    return static_cast<int>(l.kind) < static_cast<int>(r.kind);
  }
  if (l.a != r.a) return l.a < r.a;
  return l.b < r.b;
}

bool operator==(const Atom& l, const Atom& r) {
  return l.kind == r.kind && l.a == r.a && l.b == r.b;
}

bool Bdd::KeyLess::operator()(const Key& l, const Key& r) const {
  if (!(l.atom == r.atom)) return l.atom < r.atom;
  if (l.lo != r.lo) return l.lo < r.lo;
  return l.hi < r.hi;
}

Bdd::Bdd() {
  nodes_.push_back({Atom{AtomKind::Launch, 0, 0}, {kFalse, kFalse}});
  nodes_.push_back({Atom{AtomKind::Launch, 0, 0}, {kTrue, kTrue}});
}

Node Bdd::atom_node(const Atom& v) {
  Key k{v, kFalse, kTrue};
  auto it = unique_.find(k);
  if (it != unique_.end()) return it->second;
  const Node n = static_cast<Node>(nodes_.size());
  nodes_.push_back({v, {kFalse, kTrue}});
  unique_.insert({k, n});
  return n;
}

ValueOr<Node> Bdd::mk(Atom v, Node lo, Node hi) {
  if (lo == hi) return ValueOr<Node>::Of(lo);
  Key k{v, lo, hi};
  auto it = unique_.find(k);
  if (it != unique_.end()) return ValueOr<Node>::Of(it->second);
  if (nodes_.size() >= limit_) {
    return ValueOr<Node>::Err("lane conditions too large");
  }
  const Node n = static_cast<Node>(nodes_.size());
  nodes_.push_back({v, {lo, hi}});
  unique_.insert({k, n});
  return ValueOr<Node>::Of(n);
}

ValueOr<Node> Bdd::apply(int op, Node a, Node b) {
  // op: 0 and, 1 or, 2 xor. Sort operands by id, as upstream.
  if (b < a) std::swap(a, b);
  if (op == 0 && a == kFalse) return ValueOr<Node>::Of(kFalse);
  if (op == 1 && a == kTrue) return ValueOr<Node>::Of(kTrue);
  if ((op == 0 && a == kTrue) || ((op == 1 || op == 2) && a == kFalse)) {
    return ValueOr<Node>::Of(b);
  }
  if (a == b) {
    return ValueOr<Node>::Of(op == 2 ? kFalse : a);
  }
  auto key = std::make_tuple(op, a, b);
  auto it = memo_.find(key);
  if (it != memo_.end()) return ValueOr<Node>::Of(it->second);
  const Atom na = nodes_[a].first;
  const Atom nb = nodes_[b].first;
  const Atom v = na < nb ? na : nb;
  const auto split = [&](const std::pair<Atom, std::pair<Node, Node>>& nd,
                         Node self) {
    if (nd.first == v) return nd.second;
    return std::make_pair(self, self);
  };
  const auto pa = split(nodes_[a], a);
  const auto pb = split(nodes_[b], b);
  auto lo = apply(op, pa.first, pb.first);
  if (!lo.ok()) return lo;
  auto hi = apply(op, pa.second, pb.second);
  if (!hi.ok()) return hi;
  auto n = mk(v, lo.value(), hi.value());
  if (!n.ok()) return n;
  memo_[key] = n.value();
  return n;
}

ValueOr<Node> Bdd::apply_and(Node a, Node b) { return apply(0, a, b); }
ValueOr<Node> Bdd::apply_or(Node a, Node b) { return apply(1, a, b); }
ValueOr<Node> Bdd::apply_not(Node a) { return apply(2, a, kTrue); }

bool Bdd::implies(Node a, Node b) const {
  std::vector<std::pair<Node, Node>> seen;
  return implies_in(a, b, &seen);
}

bool Bdd::implies_in(Node a, Node b,
                     std::vector<std::pair<Node, Node>>* seen) const {
  if (a == kFalse || b == kTrue || a == b) return true;
  if (a == kTrue && b == kFalse) return false;
  for (const auto& s : *seen) {
    if (s.first == a && s.second == b) return true;
  }
  seen->emplace_back(a, b);
  const auto& na = nodes_[a];
  const auto& nb = nodes_[b];
  const Atom v = na.first < nb.first ? na.first : nb.first;
  const auto split = [&](const std::pair<Atom, std::pair<Node, Node>>& nd,
                         Node self) {
    if (nd.first == v) return nd.second;
    return std::make_pair(self, self);
  };
  const auto pa = split(na, a);
  const auto pb = split(nb, b);
  return implies_in(pa.first, pb.first, seen) &&
         implies_in(pa.second, pb.second, seen);
}

bool Bdd::disjoint(Node a, Node b) const {
  std::vector<std::pair<Node, Node>> seen;
  return disjoint_in(a, b, &seen);
}

bool Bdd::disjoint_in(Node a, Node b,
                      std::vector<std::pair<Node, Node>>* seen) const {
  if (a == kFalse || b == kFalse) return true;
  if (a == kTrue && b == kTrue) return false;
  if (a == b) return false;
  for (const auto& s : *seen) {
    if (s.first == a && s.second == b) return true;
  }
  seen->emplace_back(a, b);
  const auto& na = nodes_[a];
  const auto& nb = nodes_[b];
  const Atom v = na.first < nb.first ? na.first : nb.first;
  const auto split = [&](const std::pair<Atom, std::pair<Node, Node>>& nd,
                         Node self) {
    if (nd.first == v) return nd.second;
    return std::make_pair(self, self);
  };
  const auto pa = split(na, a);
  const auto pb = split(nb, b);
  return disjoint_in(pa.first, pb.first, seen) &&
         disjoint_in(pa.second, pb.second, seen);
}

ValueOr<Node> Bdd::exists(Node a,
                          const std::function<bool(const Atom&)>& drop) {
  std::map<Node, Node> memo;
  return exists_in(a, drop, &memo);
}

ValueOr<Node> Bdd::exists_in(Node a,
                             const std::function<bool(const Atom&)>& drop,
                             std::map<Node, Node>* memo) {
  if (a <= kTrue) return ValueOr<Node>::Of(a);
  auto it = memo->find(a);
  if (it != memo->end()) return ValueOr<Node>::Of(it->second);
  const auto& nd = nodes_[a];
  auto lo = exists_in(nd.second.first, drop, memo);
  if (!lo.ok()) return lo;
  auto hi = exists_in(nd.second.second, drop, memo);
  if (!hi.ok()) return hi;
  ValueOr<Node> n = drop(nd.first) ? apply_or(lo.value(), hi.value())
                                   : mk(nd.first, lo.value(), hi.value());
  if (!n.ok()) return n;
  (*memo)[a] = n.value();
  return n;
}

}  // namespace sb::bdd
