export module lam.printer;

import std;

import lam.ast;

namespace lam::printer {

using namespace lam::ast;

export enum class Style {
  Tree,     // Indented syntax tree with node IDs.
  DeBruijn, // Anonymous binders and numeric indices, e.g. (lam _. 0).
  Source,   // Generated binder names, e.g. (lam x. x).
};

namespace {

std::string binder_name(std::size_t depth) {
  static constexpr std::array<std::string_view, 4> names = {"x", "y", "z", "w"};

  auto name = std::string{names[depth % names.size()]};
  if (auto round = depth / names.size(); round != 0)
    name += std::to_string(round);

  return name;
}

class TextPrinter {
  bool debruijn;
  std::vector<std::string> binders;

  std::string variable(const Variable &node, NodeID id) const {
    // Free variables have no name in the AST, so use their node ID as a
    // placeholder. Two occurrences of the same free variable will get
    // different placeholders because the parser discards the original name.
    if (!node.index)
      return std::format("free{}", id);

    if (debruijn)
      return std::to_string(*node.index);

    if (*node.index >= binders.size())
      return std::format("free{}", id);

    return binders[binders.size() - 1 - *node.index];
  }

public:
  explicit TextPrinter(bool debruijn) : debruijn(debruijn) {}

  // prec:
  //    0 = expression/body,
  //    1 = left side of an application,
  //    2 = atom (argument) position.
  std::string render(const Expr &expr, int prec = 0) {
    return std::visit(
      [&](const auto &node) -> std::string {
        using T = std::decay_t<decltype(node)>;

        if constexpr (std::is_same_v<T, Variable>) {
          return variable(node, expr->id);
        } else if constexpr (std::is_same_v<T, Abstraction>) {
          std::string binder = debruijn ? "_" : binder_name(binders.size());

          binders.push_back(binder);
          std::string body = render(node.body);
          binders.pop_back();

          std::string text = std::format("lam {}. {}", binder, body);
          return prec > 0 ? std::format("({})", text) : text;
        } else {
          static_assert(std::is_same_v<T, Application>, "Printer must cover all variant alternatives");

          std::string text = std::format("{} {}", render(node.left, 1), render(node.right, 2));
          return prec > 1 ? std::format("({})", text) : text;
        }
      },
      expr->data);
  }
};

} // namespace

export void print(const Expr &expr, std::string prefix = "", bool last = true, bool root = true) {
  std::visit(
    [&](const auto &node) {
      using T = std::decay_t<decltype(node)>;

      if (!root) {
        std::print("{}{}", prefix, last ? "`- " : "|- ");
      }

      std::string child_prefix = prefix + (root ? "" : (last ? "   " : "|  "));

      if constexpr (std::is_same_v<T, Variable>) {
        if (node.index)
          std::println("Variable {} #{}", *node.index, expr->id);
        else
          std::println("Variable ? #{}", expr->id);
      } else if constexpr (std::is_same_v<T, Abstraction>) {
        std::println("Abstraction #{}", expr->id);
        print(node.body, child_prefix, true, false);
      } else if constexpr (std::is_same_v<T, Application>) {
        std::println("Application #{}", expr->id);
        print(node.left, child_prefix, false, false);
        print(node.right, child_prefix, true, false);
      }
    },
    expr->data);
}

export void print(const std::unordered_map<NodeID, NodeID> &bindings) {
  for (const auto &[use, binder] : bindings) {
    std::println("{} -> {}", use, binder);
  }
}

// Render a closed expression using De Bruijn indices:
//
//   lam _. 0
//   (lam _. lam _. 1)
//   ((lam _. 0) (lam _. 0))
//
// Free variables (which have no index) are printed as placeholders.
export std::string to_debruijn(const Expr &expr) { return std::format("({})", TextPrinter{true}.render(expr)); }

// Render an expression as readable source, generating fresh binder names:
//
//   (lam x. x)
//   (lam x. lam y. x)
//   ((lam x. x) (lam y. y))
export std::string to_source(const Expr &expr) { return std::format("({})", TextPrinter{false}.render(expr)); }

export void print(const Expr &expr, Style style) {
  switch (style) {
  case Style::Tree:
    print(expr);
    break;
  case Style::DeBruijn:
    std::println("{}", to_debruijn(expr));
    break;
  case Style::Source:
    std::println("{}", to_source(expr));
    break;
  }
}

} // namespace lam::printer
