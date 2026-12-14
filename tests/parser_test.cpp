import std;

import lam.ast;
import lam.interner;
import lam.test;
import lam.parser;

namespace {

using lam::ast::Abstraction;
using lam::ast::Application;
using lam::ast::Expr;
using lam::ast::Variable;
using lam::test::check;
using lam::test::check_eq;
using lam::test::parse_error;
using lam::test::parse_ok;

const Variable &as_variable(const Expr &expr) {
  const auto *variable = std::get_if<Variable>(&expr->data);
  check(variable != nullptr, "expected a variable node");
  return *variable;
}

const Abstraction &as_abstraction(const Expr &expr) {
  const auto *abstraction = std::get_if<Abstraction>(&expr->data);
  check(abstraction != nullptr, "expected an abstraction node");
  return *abstraction;
}

const Application &as_application(const Expr &expr) {
  const auto *application = std::get_if<Application>(&expr->data);
  check(application != nullptr, "expected an application node");
  return *application;
}

void check_name(const std::optional<lam::ast::NameID> &name, std::string_view expected) {
  check(name.has_value(), std::format("expected name '{}', but name is missing", expected));
  check_eq(lam::interner::name_of(*name), expected, "interned name");
}

void check_parse_error(std::string_view source, std::string_view message, std::size_t offset, std::size_t length,
  std::size_t line, std::size_t column) {
  auto error = parse_error(source);
  check_eq(error.message, message, "error message");
  check_eq(error.location.offset, offset, "error offset");
  check_eq(error.location.length, length, "error length");
  check_eq(error.location.line, line, "error line");
  check_eq(error.location.column, column, "error column");
}

} // namespace

void parser_tests(lam::test::Suite &suite) {
  suite.test("parser: variables retain names and have no index when free", [] {
    auto expr = parse_ok("x");
    const auto &variable = as_variable(expr);
    check(!variable.index.has_value(), "free variable should not have an index");
    check_name(variable.name, "x");
  });

  suite.test("parser: abstraction binds its parameter at index zero", [] {
    auto expr = parse_ok("lam x. x");
    const auto &abstraction = as_abstraction(expr);
    check_name(abstraction.name, "x");

    const auto &body = as_variable(abstraction.body);
    check(body.index.has_value(), "bound variable should have an index");
    check_eq(*body.index, std::size_t{0}, "bound variable index");
    check_name(body.name, "x");
  });

  suite.test("parser: applications are left-associative", [] {
    auto expr = parse_ok("f a b");
    const auto &outer = as_application(expr);
    const auto &left = as_application(outer.left);
    check_name(as_variable(left.left).name, "f");
    check_name(as_variable(left.right).name, "a");
    check_name(as_variable(outer.right).name, "b");
  });

  suite.test("parser: abstraction bodies extend to the right", [] {
    auto expr = parse_ok("lam x. x x");
    const auto &abstraction = as_abstraction(expr);
    const auto &body = as_application(abstraction.body);
    const auto &left = as_variable(body.left);
    const auto &right = as_variable(body.right);
    check_eq(*left.index, std::size_t{0}, "left variable index");
    check_eq(*right.index, std::size_t{0}, "right variable index");
  });

  suite.test("parser: parentheses group applications", [] {
    auto grouped = parse_ok("f (g x)");
    const auto &outer = as_application(grouped);
    check_name(as_variable(outer.left).name, "f");
    const auto &right = as_application(outer.right);
    check_name(as_variable(right.left).name, "g");
    check_name(as_variable(right.right).name, "x");

    auto explicit_left = parse_ok("(f a) b");
    const auto &explicit_outer = as_application(explicit_left);
    const auto &left = as_application(explicit_outer.left);
    check_name(as_variable(left.left).name, "f");
    check_name(as_variable(left.right).name, "a");
    check_name(as_variable(explicit_outer.right).name, "b");
  });

  suite.test("parser: nested abstractions use de Bruijn indices and preserve names", [] {
    auto expr = parse_ok("lam x. lam y. lam z. x y z");
    const auto &outer = as_abstraction(expr);
    check_name(outer.name, "x");

    const auto &middle = as_abstraction(outer.body);
    check_name(middle.name, "y");

    const auto &inner = as_abstraction(middle.body);
    check_name(inner.name, "z");

    const auto &first_app = as_application(inner.body);
    const auto &second_app = as_application(first_app.left);
    const auto &x = as_variable(second_app.left);
    const auto &y = as_variable(second_app.right);
    const auto &z = as_variable(first_app.right);

    check_eq(*x.index, std::size_t{2}, "outer x index");
    check_eq(*y.index, std::size_t{1}, "middle y index");
    check_eq(*z.index, std::size_t{0}, "inner z index");
    check_name(x.name, "x");
    check_name(y.name, "y");
    check_name(z.name, "z");
  });

  suite.test("parser: shadowed names resolve to the nearest binder", [] {
    auto expr = parse_ok("lam x. lam y. lam x. x");
    const auto &outer = as_abstraction(expr);
    const auto &middle = as_abstraction(outer.body);
    const auto &inner = as_abstraction(middle.body);
    const auto &body = as_variable(inner.body);
    check_eq(*body.index, std::size_t{0}, "shadowing use refers to innermost binder");
    check_name(body.name, "x");
  });

  suite.test("parser: free variables remain unresolved alongside bound ones", [] {
    auto expr = parse_ok("lam x. x y");
    const auto &abstraction = as_abstraction(expr);
    const auto &application = as_application(abstraction.body);
    const auto &bound = as_variable(application.left);
    const auto &free = as_variable(application.right);

    check(bound.index.has_value(), "bound variable index");
    check_eq(*bound.index, std::size_t{0}, "bound index value");
    check_name(bound.name, "x");

    check(!free.index.has_value(), "free variable should have no index");
    check_name(free.name, "y");
  });

  suite.test("parser: reports empty input and trailing whitespace", [] {
    check_parse_error("", "expected an expression, found end of input", 0, 0, 1, 1);
    check_parse_error("   \t\n", "expected an expression, found end of input", 0, 0, 1, 1);
  });

  suite.test("parser: reports malformed abstractions", [] {
    check_parse_error("lam . x", "expected a parameter name after 'lam', found '.'", 4, 1, 1, 5);
    check_parse_error("lam x x", "expected '.' after the parameter, found identifier 'x'", 6, 1, 1, 7);
    check_parse_error("lam x. ", "expected an expression, found end of input", 6, 0, 1, 7);
    check_parse_error("lam . )", "expected a parameter name after 'lam', found '.'", 4, 1, 1, 5);
  });

  suite.test("parser: reports empty parentheses and missing closing parenthesis", [] {
    check_parse_error("()", "expected an expression, found ')'", 1, 1, 1, 2);
    check_parse_error("(lam x. x", "expected ')', found end of input", 9, 0, 1, 10);
  });

  suite.test("parser: reports trailing input", [] {
    check_parse_error("x )", "unexpected trailing input, found ')'", 2, 1, 1, 3);
    check_parse_error("lam x. x )", "unexpected trailing input, found ')'", 9, 1, 1, 10);
    check_parse_error("x lam y. y", "unexpected trailing input, found 'lam'", 2, 3, 1, 3);
  });

  suite.test("parser: reports unexpected characters", [] {
    check_parse_error("@", "expected an expression, found unexpected character '@'", 0, 1, 1, 1);
    check_parse_error("x @", "unexpected character '@'", 2, 1, 1, 3);
    check_parse_error("lam x. x @", "unexpected character '@'", 9, 1, 1, 10);
  });

  suite.test("parser: reports multiline locations", [] {
    check_parse_error("x\n)", "unexpected trailing input, found ')'", 2, 1, 2, 1);
    check_parse_error("lam x.\n  )", "expected an expression, found ')'", 9, 1, 2, 3);
    check_parse_error("x\n\n@", "unexpected character '@'", 3, 1, 3, 1);
    check_parse_error("lam x. x\r\n)", "unexpected trailing input, found ')'", 10, 1, 2, 1);
  });
}
