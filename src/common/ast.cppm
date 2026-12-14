export module lam.ast;

import std;

import lam.interner;

namespace lam::ast {

export using NodeID = std::size_t;
export using NameID = lam::interner::NameID;

export NameID intern_name(std::string_view name) { return lam::interner::intern_name(name); }

export std::string_view name_of(NameID id) { return lam::interner::name_of(id); }

export struct Expression;

export using Expr = std::unique_ptr<Expression>;

export struct Variable {
  std::optional<std::size_t> index; // De Brujin
  std::optional<NameID> name;
};

export struct Abstraction {
  Expr body;
  std::optional<NameID> name;
};

export struct Application {
  Expr left;
  Expr right;
};

std::size_t generate_id() {
  static std::size_t ctr = 0;
  return ctr++;
}

struct Expression {
  NodeID id;
  std::variant<Variable, Abstraction, Application> data;

  template <typename T> Expression(T &&data) {
    this->id = generate_id();
    this->data = std::forward<T>(data);
  }
};

export template <class T> Expr make_expr(T &&node) {
  return std::make_unique<Expression>(Expression(std::forward<T>(node)));
}

export Expr clone_expr(const Expr &e) {
  return std::visit(
    [&](const auto &node) {
      using T = std::decay_t<decltype(node)>;
      if constexpr (std::is_same_v<T, Variable>) {
        return make_expr(node);
      } else if constexpr (std::is_same_v<T, Abstraction>) {
        return make_expr<Abstraction>({clone_expr(node.body), node.name});
      } else {
        static_assert(std::is_same_v<T, Application>, "Generator must cover all variant alternatives");
        return make_expr<Application>({clone_expr(node.left), clone_expr(node.right)});
      }
    },
    e->data);
}

} // namespace lam::ast
