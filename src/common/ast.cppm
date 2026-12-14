export module lam.ast;

import std;

namespace lam::ast {

export using NodeID = std::size_t;

export struct Expression;

export using Expr = std::unique_ptr<Expression>;

export struct Variable {
  std::optional<std::size_t> index; // De Brujin
};

export struct Abstraction {
  Expr body;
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
        return make_expr<Abstraction>({clone_expr(node.body)});
      } else {
        static_assert(std::is_same_v<T, Application>, "Generator must cover all variant alternatives");
        return make_expr<Application>({clone_expr(node.left), clone_expr(node.right)});
      }
    },
    e->data);
}

} // namespace lam::ast
