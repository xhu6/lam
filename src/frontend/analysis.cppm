export module lam.analysis;

import std;

import lam.ast;

namespace lam::analysis {

using lam::ast::Expr;
using namespace lam::ast;

export using Resolution = std::unordered_map<NodeID, NodeID>;

void _find_resolution(const Expr &e, std::vector<NodeID> &vars, Resolution &r) {
  std::visit(
    [&](const auto &S) {
      using T = std::decay_t<decltype(S)>;
      if constexpr (std::is_same_v<T, Variable>) {
        if (S.index)
          r[e->id] = vars[vars.size() - 1 - S.index.value()];
        // Free variables have no enclosing binder to resolve to.
      } else if constexpr (std::is_same_v<T, Abstraction>) {
        vars.push_back({e->id});
        _find_resolution(S.body, vars, r);
        vars.pop_back();
      } else {
        static_assert(std::is_same_v<T, Application>, "Resolution visitor must cover all variant alternatives");
        _find_resolution(S.left, vars, r);
        _find_resolution(S.right, vars, r);
      }
    },
    e->data);
}

/*
Finds use -> binder
*/
export Resolution find_resolution(const Expr &e) {
  Resolution r;
  std::vector<NodeID> vars;
  _find_resolution(e, vars, r);
  return r;
}

export using Captures = std::unordered_map<NodeID, std::vector<NodeID>>;

std::vector<NodeID> merge_unique(const std::vector<NodeID> &a, const std::vector<NodeID> &b) {
  std::vector<NodeID> out;
  out.reserve(a.size() + b.size());
  out.insert(out.end(), a.begin(), a.end());
  out.insert(out.end(), b.begin(), b.end());
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

std::vector<NodeID> remove_binder(const std::vector<NodeID> &a, NodeID id) {
  std::vector<NodeID> out;

  for (auto i : a) {
    if (i != id) {
      out.push_back(i);
    }
  }

  return out;
}

void _find_captures(const Expr &e, const Resolution &r, Captures &captures) {
  std::visit(
    [&](const auto &S) {
      using T = std::decay_t<decltype(S)>;
      if constexpr (std::is_same_v<T, Variable>) {
        if (r.contains(e->id))
          captures[e->id] = {r.at(e->id)};
        else
          captures[e->id] = {};

      } else if constexpr (std::is_same_v<T, Abstraction>) {
        _find_captures(S.body, r, captures);
        captures[e->id] = remove_binder(captures.at(S.body->id), e->id);

      } else {
        static_assert(std::is_same_v<T, Application>, "Capture visitor must cover all variant alternatives");
        _find_captures(S.left, r, captures);
        _find_captures(S.right, r, captures);
        captures[e->id] = merge_unique(captures.at(S.left->id), captures.at(S.right->id));
      }
    },
    e->data);
}

/*
Finds expression -> free vars
*/
export Captures find_captures(const Expr &e, const Resolution &r) {
  Captures captures;
  _find_captures(e, r, captures);
  return captures;
}

} // namespace lam::analysis