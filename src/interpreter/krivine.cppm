export module lam.krivine;

import std;

import lam.ast;
import lam.abort;

namespace lam::krivine {

using namespace lam::ast;

struct Closure;
struct Env;

using ClosurePtr = std::shared_ptr<const Closure>;
using EnvPtr = std::shared_ptr<const Env>;

struct Closure {
  Expr expr;
  EnvPtr env;
};

struct Env {
  ClosurePtr closure;
  EnvPtr next;
};

Expr readback(const Closure &closure, std::size_t depth = 0) {
  auto f = [&](const auto &node) -> Expr {
    using T = std::decay_t<decltype(node)>;
    if constexpr (std::is_same_v<T, Variable>) {
      if (!node.index)
        return make_expr(Variable{node.index, node.name});

      const auto index = node.index.value();

      if (index < depth)
        return make_expr(Variable{node.index, node.name});

      auto env = closure.env;

      for (std::size_t i = 0; i < index - depth; i++) {
        if (env == nullptr)
          return make_expr(Variable{node.index, node.name});

        env = env->next;
      }

      if (env == nullptr)
        return make_expr(Variable{node.index, node.name});

      return readback(*env->closure);

    } else if constexpr (std::is_same_v<T, Abstraction>) {
      auto e = readback(Closure{clone_expr(node.body), closure.env}, depth + 1);
      return make_expr(Abstraction{std::move(e), node.name});

    } else {
      static_assert(std::is_same_v<T, Application>, "Krivine must cover all variant alternatives");

      auto left = Closure{clone_expr(node.left), closure.env};
      auto right = Closure{clone_expr(node.right), closure.env};

      return make_expr(Application{readback(left, depth), readback(right, depth)});
    }
  };

  return std::visit(f, closure.expr->data);
}

export enum class StepResult { Stuck, Progress };

export class Krivine {
  Expr term;
  EnvPtr env;
  std::vector<Closure> stack;

public:
  Krivine(Expr e) { term = std::move(e); }

  StepResult step() {
    auto f = [&](auto &node) {
      using T = std::decay_t<decltype(node)>;
      if constexpr (std::is_same_v<T, Variable>) {
        if (!node.index)
          return StepResult::Stuck;

        for (std::size_t i = 0; i < node.index; i++) {
          if (env == nullptr) {
            lam::abort::abort("Invalid De Bruijn index detected");
          }

          env = env->next;
        }

        if (env == nullptr) {
          lam::abort::abort("Invalid De Bruijn index detected");
        }

        auto c = env->closure;
        env = c->env;
        term = clone_expr(c->expr);
        return StepResult::Progress;

      } else if constexpr (std::is_same_v<T, Abstraction>) {
        if (stack.empty())
          return StepResult::Stuck;

        auto closure = std::make_shared<const Closure>(std::move(stack.back()));
        env = std::make_shared<const Env>(Env{closure, env});
        stack.pop_back();
        term = std::move(node.body);
        return StepResult::Progress;

      } else {
        static_assert(std::is_same_v<T, Application>, "Krivine must cover all variant alternatives");
        Closure closure = {std::move(node.right), env};
        stack.push_back(std::move(closure));
        term = std::move(node.left);
        return StepResult::Progress;
      }
    };

    return std::visit(f, term->data);
  }

  void run() {
    while (step() == StepResult::Progress) {
    }
  }

  Expr extract() {
    term = readback({std::move(term), env});

    while (!stack.empty()) {
      auto e = readback(stack.back());
      term = make_expr<Application>(Application{std::move(term), std::move(e)});
      stack.pop_back();
    }

    env = nullptr;

    return std::move(term);
  }
};

// Evaluate under WHNF
export Expr evaluate(const Expr &e) {
  Krivine k{clone_expr(e)};

  k.run();

  return k.extract();
}

}; // namespace lam::krivine
