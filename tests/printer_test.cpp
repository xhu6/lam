import std;

import lam.ast;
import lam.printer;
import lam.test;

namespace {

using lam::ast::Variable;
using lam::printer::to_debruijn;
using lam::printer::to_source;
using lam::test::check_eq;
using lam::test::evaluate_ok;
using lam::test::parse_ok;

} // namespace

void printer_tests(lam::test::Suite &suite) {
  suite.test("printer: de Bruijn rendering", [] {
    check_eq(to_debruijn(parse_ok("x")), "x", "free variable");
    check_eq(to_debruijn(parse_ok("lam x. x")), "lam. 0", "identity");
    check_eq(to_debruijn(parse_ok("lam x. lam y. x")), "lam. lam. 1", "outer binder");
    check_eq(to_debruijn(parse_ok("lam x. lam y. y")), "lam. lam. 0", "inner binder");
    check_eq(to_debruijn(parse_ok("lam x. x x")), "lam. 0 0", "application body");
  });

  suite.test("printer: de Bruijn parenthesization", [] {
    check_eq(to_debruijn(parse_ok("f a b")), "f a b", "left-associative application");
    check_eq(to_debruijn(parse_ok("f (g x)")), "f (g x)", "application argument");
    check_eq(to_debruijn(parse_ok("(lam x. x) y")), "(lam. 0) y", "abstraction in application left");
    check_eq(to_debruijn(parse_ok("x (lam y. y)")), "x (lam. 0)", "abstraction in argument");
  });

  suite.test("printer: source rendering and fresh binder names", [] {
    check_eq(to_source(parse_ok("lam x. x")), "lam x. x", "identity");
    check_eq(to_source(parse_ok("lam x. lam y. x")), "lam x. lam y. x", "nested binders");
    check_eq(to_source(parse_ok("lam x. lam x. x")), "lam x. lam x_1. x_1", "shadowing renamed");
    check_eq(to_source(parse_ok("lam x. lam x. lam x. x")), "lam x. lam x_1. lam x_2. x_2", "multiple renames");
  });

  suite.test("printer: source rendering avoids free-variable capture", [] {
    check_eq(to_source(parse_ok("(lam x. lam y. x) y")), "(lam x. lam y_1. x) y", "free y forces binder rename");
    check_eq(to_source(parse_ok("(lam x. x) x")), "(lam x_1. x_1) x", "free x forces binder rename");
    check_eq(to_source(parse_ok("lam x. x y")), "lam x. x y", "no collision");
    check_eq(to_source(parse_ok("lam y. x y")), "lam y. x y", "free x does not collide");

    auto evaluated = evaluate_ok("(lam x. lam y. x) y");
    check_eq(to_source(evaluated), "lam y_1. y", "renamed result prints safely");
  });

  suite.test("printer: source parenthesization", [] {
    check_eq(to_source(parse_ok("f a b")), "f a b", "left-associative application");
    check_eq(to_source(parse_ok("f (g x)")), "f (g x)", "argument application");
    check_eq(to_source(parse_ok("(lam x. x) y")), "(lam x. x) y", "abstraction in application");
    check_eq(to_source(parse_ok("lam x. x y")), "lam x. x y", "application body");
    check_eq(to_source(parse_ok("lam x. (lam y. y)")), "lam x. lam y. y", "redundant parentheses omitted");
  });

  suite.test("printer: unnamed variables fall back to node IDs", [] {
    auto debruijn_expr = lam::ast::make_expr(Variable{});
    check_eq(to_debruijn(debruijn_expr), std::format("#{}", debruijn_expr->id), "de Bruijn fallback");

    auto source_expr = lam::ast::make_expr(Variable{});
    check_eq(to_source(source_expr), std::format("#{}", source_expr->id), "source fallback");
  });

  suite.test("printer: source output parses back to the same de Bruijn term", [] {
    const std::vector<std::string_view> cases{
      "lam x. lam y. x y",
      "(lam x. x) y",
      "f (g x) y",
      "lam x. x y",
      "(lam x. lam y. x) z",
    };

    for (auto source : cases) {
      auto original = parse_ok(source);
      const auto original_debruijn = to_debruijn(original);
      const auto printed = to_source(original);

      auto reparsed = parse_ok(printed);
      check_eq(to_debruijn(reparsed), original_debruijn, std::format("round trip for '{}'", source));
    }
  });
}
