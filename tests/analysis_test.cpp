import std;

import lam.analysis;
import lam.ast;
import lam.test;

namespace {

using lam::ast::Abstraction;
using lam::ast::Application;
using lam::ast::Expr;
using lam::ast::NodeID;
using lam::ast::Variable;
using lam::test::check;
using lam::test::check_eq;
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

} // namespace

void analysis_tests(lam::test::Suite &suite) {
  suite.test("analysis: resolves a bound variable to its binder", [] {
    auto expr = parse_ok("lam x. x");
    const auto &abstraction = as_abstraction(expr);
    const NodeID binder_id = expr->id;
    const NodeID use_id = abstraction.body->id;

    auto resolution = lam::analysis::find_resolution(expr);
    check_eq(resolution.size(), std::size_t{1}, "resolution count");
    check(resolution.contains(use_id), "use should be resolved");
    check_eq(resolution.at(use_id), binder_id, "resolved binder");
  });

  suite.test("analysis: shadowing resolves to the nearest binder", [] {
    auto expr = parse_ok("lam x. lam x. x");
    const auto &outer = as_abstraction(expr);
    const auto &inner = as_abstraction(outer.body);
    const NodeID inner_id = outer.body->id;
    const NodeID use_id = inner.body->id;

    auto resolution = lam::analysis::find_resolution(expr);
    check_eq(resolution.size(), std::size_t{1}, "resolution count");
    check_eq(resolution.at(use_id), inner_id, "inner binder wins");
  });

  suite.test("analysis: resolution handles multiple binders and free variables", [] {
    auto expr = parse_ok("lam x. lam y. x y z");
    const auto &outer = as_abstraction(expr);
    const auto &inner = as_abstraction(outer.body);
    const NodeID outer_id = expr->id;
    const NodeID inner_id = outer.body->id;

    const auto &first_app = as_application(inner.body);
    const auto &second_app = as_application(first_app.left);
    const NodeID x_use = second_app.left->id;
    const NodeID y_use = second_app.right->id;
    const NodeID z_use = first_app.right->id;

    auto resolution = lam::analysis::find_resolution(expr);
    check_eq(resolution.size(), std::size_t{2}, "only bound variables are resolved");
    check_eq(resolution.at(x_use), outer_id, "x resolves to outer binder");
    check_eq(resolution.at(y_use), inner_id, "y resolves to inner binder");
    check(!resolution.contains(z_use), "free z should not be resolved");
  });

  suite.test("analysis: free variables do not appear in resolution", [] {
    auto expr = parse_ok("x y");
    auto resolution = lam::analysis::find_resolution(expr);
    check(resolution.empty(), "resolution of free application should be empty");
  });

  suite.test("analysis: captures of free variables are empty", [] {
    auto expr = parse_ok("x");
    auto resolution = lam::analysis::find_resolution(expr);
    auto captures = lam::analysis::find_captures(expr, resolution);

    check_eq(captures.size(), std::size_t{1}, "capture entry count");
    check(captures.contains(expr->id), "variable has a capture entry");
    check(captures.at(expr->id).empty(), "free variable captures nothing");
  });

  suite.test("analysis: captures are removed at their binding abstraction", [] {
    auto expr = parse_ok("lam x. x");
    const NodeID binder_id = expr->id;
    const NodeID body_id = as_abstraction(expr).body->id;

    auto resolution = lam::analysis::find_resolution(expr);
    auto captures = lam::analysis::find_captures(expr, resolution);

    std::vector<NodeID> expected_body_capture{binder_id};
    check_eq(captures.at(body_id), expected_body_capture, "use captures its binder");
    check(captures.at(binder_id).empty(), "abstraction does not capture its own binder");
  });

  suite.test("analysis: nested abstraction captures free binder of its body", [] {
    auto expr = parse_ok("lam x. lam y. x");
    const auto &outer = as_abstraction(expr);
    const auto &inner = as_abstraction(outer.body);
    const NodeID outer_id = expr->id;
    const NodeID inner_id = outer.body->id;
    const NodeID use_id = inner.body->id;

    auto resolution = lam::analysis::find_resolution(expr);
    auto captures = lam::analysis::find_captures(expr, resolution);

    std::vector<NodeID> expected_use{outer_id};
    std::vector<NodeID> expected_inner{outer_id};
    check_eq(captures.at(use_id), expected_use, "x use captures outer binder");
    check_eq(captures.at(inner_id), expected_inner, "inner abstraction captures outer binder");
    check(captures.at(outer_id).empty(), "outer abstraction discharges capture");
  });

  suite.test("analysis: application captures merge and deduplicate", [] {
    auto expr = parse_ok("lam x. x x");
    const auto &abstraction = as_abstraction(expr);
    const NodeID binder_id = expr->id;
    const auto &application = as_application(abstraction.body);
    const NodeID app_id = abstraction.body->id;
    const NodeID left_id = application.left->id;
    const NodeID right_id = application.right->id;

    auto resolution = lam::analysis::find_resolution(expr);
    auto captures = lam::analysis::find_captures(expr, resolution);

    std::vector<NodeID> expected_use{binder_id};
    std::vector<NodeID> expected_app{binder_id};
    check_eq(captures.at(left_id), expected_use, "left use captures binder");
    check_eq(captures.at(right_id), expected_use, "right use captures binder");
    check_eq(captures.at(app_id), expected_app, "application deduplicates captures");
    check(captures.at(binder_id).empty(), "outer abstraction removes binder capture");
  });

  suite.test("analysis: application captures union distinct binders", [] {
    auto expr = parse_ok("lam x. lam y. x y");
    const auto &outer = as_abstraction(expr);
    const auto &inner = as_abstraction(outer.body);
    const NodeID outer_id = expr->id;
    const NodeID inner_id = outer.body->id;
    const auto &application = as_application(inner.body);
    const NodeID app_id = inner.body->id;
    const NodeID x_use = application.left->id;
    const NodeID y_use = application.right->id;

    auto resolution = lam::analysis::find_resolution(expr);
    auto captures = lam::analysis::find_captures(expr, resolution);

    std::vector<NodeID> expected_x{outer_id};
    std::vector<NodeID> expected_y{inner_id};
    std::vector<NodeID> expected_app{inner_id, outer_id};
    check_eq(captures.at(x_use), expected_x, "x captures outer binder");
    check_eq(captures.at(y_use), expected_y, "y captures inner binder");
    check_eq(captures.at(app_id), expected_app, "application merges captures in sorted NodeID order");
    check(captures.at(outer_id).empty(), "outer abstraction discharges all captures");
  });
}
