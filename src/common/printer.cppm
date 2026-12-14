export module lam.printer;

import std;

import lam.ast;
import lam.interner;

namespace lam::printer {

using namespace lam::ast;
using lam::interner::name_of;

export enum class Style {
  Tree,     // Indented syntax tree with source names.
  DeBruijn, // Anonymous binders and numeric indices, e.g. lam. 0.
  Source,   // Source-like syntax with original or fresh binder names, e.g. lam x. x.
};

namespace {

void collect_free_names(const Expr &expr, std::size_t depth, std::unordered_set<std::string_view> &out) {
  std::visit(
    [&](const auto &node) {
      using T = std::decay_t<decltype(node)>;

      if constexpr (std::is_same_v<T, Variable>) {
        const bool free = !node.index || *node.index >= depth;
        if (free && node.name)
          out.emplace(name_of(*node.name));
      } else if constexpr (std::is_same_v<T, Abstraction>) {
        collect_free_names(node.body, depth + 1, out);
      } else {
        static_assert(std::is_same_v<T, Application>, "Printer must cover all variant alternatives");
        collect_free_names(node.left, depth, out);
        collect_free_names(node.right, depth, out);
      }
    },
    expr->data);
}

class DeBruijnPrinter {
  std::string variable(const Variable &node, NodeID id) const {
    if (node.index)
      return std::to_string(*node.index);

    if (node.name)
      return std::string{name_of(*node.name)};

    // FVs should at least have a name
    // If not, just use NodeID, since there is no way to check 2 FVs are equal
    return std::format("#{}", id);
  }

public:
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
          std::string text = std::format("lam. {}", render(node.body));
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

class SourcePrinter {
  std::vector<std::string> binders;
  std::unordered_set<std::string_view> free_names;

  std::string variable(const Variable &node, NodeID id) const {
    if (node.index && *node.index < binders.size())
      return binders[binders.size() - 1 - *node.index];

    if (node.name)
      return std::string{name_of(*node.name)};

    // FVs should at least have a name
    // If not, just use NodeID, since there is no way to check 2 FVs are equal
    return std::format("#{}", id);
  }

  std::string fresh_binder(const Abstraction &node) const {
    auto taken = [&](std::string_view candidate) {
      return free_names.contains(candidate) || std::find(binders.begin(), binders.end(), candidate) != binders.end();
    };

    std::string base = node.name ? std::string{name_of(*node.name)} : "x";
    if (!taken(base))
      return base;

    // Add suffix if already taken
    for (std::size_t i = 1;; ++i) {
      auto candidate = std::format("{}_{}", base, i);
      if (!taken(candidate))
        return candidate;
    }
  }

public:
  explicit SourcePrinter(const Expr &expr) { collect_free_names(expr, 0, free_names); }

  std::string render(const Expr &expr, int prec = 0) {
    return std::visit(
      [&](const auto &node) -> std::string {
        using T = std::decay_t<decltype(node)>;

        if constexpr (std::is_same_v<T, Variable>) {
          return variable(node, expr->id);
        } else if constexpr (std::is_same_v<T, Abstraction>) {
          std::string binder = fresh_binder(node);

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

export void print_tree(const Expr &expr, std::string prefix = "", bool last = true, bool root = true) {
  std::visit(
    [&](const auto &node) {
      using T = std::decay_t<decltype(node)>;

      if (!root) {
        std::print("{}{}", prefix, last ? "`- " : "|- ");
      }

      std::string child_prefix = prefix + (root ? "" : (last ? "   " : "|  "));

      if constexpr (std::is_same_v<T, Variable>) {
        auto name = node.name ? std::format(" ({})", name_of(*node.name)) : std::string{};
        if (node.index)
          std::println("Var {}{}", *node.index, name);
        else
          std::println("Var ?{}", name);
      } else if constexpr (std::is_same_v<T, Abstraction>) {
        auto name = node.name ? std::format(" ({})", name_of(*node.name)) : std::string{};
        std::println("Abs{}", name);
        print_tree(node.body, child_prefix, true, false);
      } else if constexpr (std::is_same_v<T, Application>) {
        std::println("App");
        print_tree(node.left, child_prefix, false, false);
        print_tree(node.right, child_prefix, true, false);
      }
    },
    expr->data);
}

export void print(const std::unordered_map<NodeID, NodeID> &bindings) {
  for (const auto &[use, binder] : bindings) {
    std::println("{} -> {}", use, binder);
  }
}

// Render expression using De Bruijn indices. Free variables keep their source names, or fall back to placeholders when
// a name is unavailable.
//
//   lam. 0
//   (lam. lam. 1)
//   ((lam. 0) (lam. 0))
export std::string to_debruijn(const Expr &expr) { return std::format("{}", DeBruijnPrinter{}.render(expr)); }

// Render expression as readable source. Names are suffixed to avoid collisions.
//
//   lam x. x
//   lam x. lam y. x
//   lam x. lam x_1. x_1
export std::string to_source(const Expr &expr) { return std::format("{}", SourcePrinter{expr}.render(expr)); }

export void print(const Expr &expr, Style style = Style::Source) {
  switch (style) {
  case Style::Tree:
    print_tree(expr);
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
