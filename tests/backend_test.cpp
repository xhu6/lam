import std;

import lam.generator;
import lam.runner;
import lam.test;

namespace {

using lam::test::check;
using lam::test::check_eq;
using lam::test::parse_ok;

std::string run_source(std::string_view source) {
  auto expr = parse_ok(source);

  lam::generator::Generator generator;
  generator.generate(expr);
  check(generator.ok(), generator.error().value_or("code generation failed"));
  check(generator.verify(), "generated module failed verification");

  lam::runner::Runner runner;
  auto result = runner.run(generator.ir());
  check(result.has_value(), runner.error().value_or("execution failed"));
  return *result;
}

} // namespace

void backend_tests(lam::test::Suite &suite) {
  suite.test("backend: beta reduces an identity application",
    [] { check_eq(run_source("(lam x. x) (lam y. y)"), std::string{"lam y. y"}, "normal form"); });

  suite.test("backend: preserves free variables and renames captured binders", [] {
    check_eq(run_source("x (lam x. x)"), std::string{"x (lam x_1. x_1)"}, "free name avoidance");
    check_eq(run_source("(lam x. lam y. x) y"), std::string{"lam y_1. y"}, "capture avoidance");
  });

  suite.test("backend: renders nested applications and abstractions", [] {
    check_eq(run_source("f (g x)"), std::string{"f (g x)"}, "nested neutral application");
    check_eq(run_source("(lam x. lam y. x y)"), std::string{"lam x. lam y. x y"}, "nested abstraction");
  });

  suite.test("backend: generator can be reused for multiple expressions", [] {
    lam::generator::Generator generator;

    auto first = parse_ok("(lam x. x) (lam y. y)");
    generator.generate(first);
    check(generator.ok(), generator.error().value_or("first generation failed"));
    check(generator.verify(), "first module failed verification");

    auto second = parse_ok("f (g x)");
    generator.generate(second);
    check(generator.ok(), generator.error().value_or("second generation failed"));
    check(generator.verify(), "second module failed verification");

    lam::runner::Runner runner;
    auto result = runner.run(generator.ir());
    check(result.has_value(), runner.error().value_or("execution failed"));
    check_eq(*result, std::string{"f (g x)"}, "second expression normal form");
  });

  suite.test("backend: runner can execute multiple modules", [] {
    auto expr = parse_ok("(lam x. lam y. x) z");

    lam::generator::Generator generator;
    generator.generate(expr);
    check(generator.ok(), generator.error().value_or("generation failed"));
    check(generator.verify(), "module failed verification");
    const std::string ir = generator.ir();

    lam::runner::Runner runner;
    for (int i = 0; i < 8; ++i) {
      auto result = runner.run(ir);
      check(result.has_value(), runner.error().value_or("execution failed"));
      check_eq(*result, std::string{"lam y. z"}, "normal form");
    }
  });
}
