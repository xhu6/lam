import std;

import lam.krivine;
import lam.printer;
import lam.test;

namespace {

using lam::krivine::StepResult;
using lam::printer::to_debruijn;
using lam::printer::to_source;
using lam::test::check_eq;
using lam::test::evaluate_ok;
using lam::test::normalize_debruijn;
using lam::test::normalize_source;
using lam::test::parse_ok;

} // namespace

void krivine_tests(lam::test::Suite &suite) {
  suite.test("krivine: beta reduces identity application", [] {
    check_eq(normalize_source("(lam x. x) (lam y. y)"), "lam y. y", "identity result");
    check_eq(normalize_debruijn("(lam x. x) (lam y. y)"), "lam. 0", "identity de Bruijn result");
  });

  suite.test("krivine: constant function discards its second argument", [] {
    check_eq(normalize_source("(lam x. lam y. x) a"), "lam y. a", "constant result");
    check_eq(normalize_debruijn("(lam x. lam y. x) a"), "lam. a", "constant de Bruijn result");
  });

  suite.test("krivine: reduces nested applications",
    [] { check_eq(normalize_source("(lam f. lam x. f x) (lam y. y) z"), "z", "nested application"); });

  suite.test("krivine: capture-avoiding substitution for open terms", [] {
    check_eq(normalize_source("(lam x. lam y. x) y"), "lam y_1. y", "renamed binder avoids free y");
    check_eq(normalize_debruijn("(lam x. lam y. x) y"), "lam. y", "free y remains unnamed in de Bruijn");
  });

  suite.test("krivine: inner binder shadows outer binder", [] {
    check_eq(normalize_source("(lam x. lam x. x) y"), "lam x. x", "shadowing result");
    check_eq(normalize_debruijn("(lam x. lam x. x) y"), "lam. 0", "shadowing de Bruijn");
  });

  suite.test("krivine: free application is already in normal form", [] {
    check_eq(normalize_source("x y"), "x y", "free application");
    check_eq(normalize_debruijn("x y"), "x y", "free application de Bruijn");
  });

  suite.test("krivine: evaluation does not mutate the input expression", [] {
    auto expr = parse_ok("(lam x. x) y");
    const auto before = to_debruijn(expr);

    auto result = lam::krivine::evaluate(expr);
    check_eq(to_debruijn(expr), before, "input AST unchanged");
    check_eq(to_source(result), "y", "evaluation result");
  });

  suite.test("krivine: evaluation is idempotent on normal forms", [] {
    auto first = evaluate_ok("(lam x. lam y. x) (lam z. z)");
    auto second = lam::krivine::evaluate(first);
    check_eq(to_source(second), to_source(first), "second evaluation preserves result");
    check_eq(to_debruijn(second), to_debruijn(first), "second evaluation preserves structure");
  });

  suite.test("krivine: step reports progress and stuck states", [] {
    lam::krivine::Krivine machine{parse_ok("(lam x. x) y")};

    check_eq(machine.step(), StepResult::Progress, "application step");
    check_eq(machine.step(), StepResult::Progress, "abstraction step");
    check_eq(machine.step(), StepResult::Progress, "variable step");
    check_eq(machine.step(), StepResult::Stuck, "free variable is stuck");
    check_eq(to_source(machine.extract()), "y", "extract after stepping");

    lam::krivine::Krivine normal_form{parse_ok("lam x. x")};
    check_eq(normal_form.step(), StepResult::Stuck, "abstraction without argument");
    check_eq(to_source(normal_form.extract()), "lam x. x", "normal form extraction");

    lam::krivine::Krivine free_variable{parse_ok("x")};
    check_eq(free_variable.step(), StepResult::Stuck, "free variable step");
  });

  suite.test("krivine: run reaches normal form and extract returns it", [] {
    lam::krivine::Krivine machine{parse_ok("(lam x. x) (lam y. y)")};
    machine.run();
    check_eq(to_source(machine.extract()), "lam y. y", "run result");
  });

  suite.test("krivine: stepping omega makes progress without terminating", [] {
    lam::krivine::Krivine omega{parse_ok("(lam x. x x) (lam x. x x)")};
    for (int i = 0; i < 32; ++i)
      check_eq(omega.step(), StepResult::Progress, "omega always progresses");
  });
}
