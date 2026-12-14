export module lam.test;

import std;

import lam.ast;
import lam.printer;
import lam.krivine;
import lam.parser;

namespace lam::test {

export struct Failure {
  std::string message;
};

export class Suite {
  std::size_t passed_ = 0;
  std::vector<std::string> failures_;

public:
  void test(std::string name, std::function<void()> body) {
    try {
      body();
      ++passed_;
    } catch (const Failure &failure) {
      failures_.push_back(std::format("{}: {}", name, failure.message));
    } catch (const std::exception &exception) {
      failures_.push_back(std::format("{}: unexpected exception: {}", name, exception.what()));
    } catch (...) {
      failures_.push_back(std::format("{}: unexpected unknown exception", name));
    }
  }

  int finish() const {
    for (const auto &failure : failures_)
      std::println(std::cerr, "FAIL {}", failure);

    std::println("{} passed, {} failed", passed_, failures_.size());
    return failures_.empty() ? 0 : 1;
  }
};

export void check(
  bool condition, std::string_view message, std::source_location location = std::source_location::current()) {
  if (!condition)
    throw Failure{std::format("{}:{}: {}", location.file_name(), location.line(), message)};
}

export template <typename T, typename U>
void check_eq(const T &actual, const U &expected, std::string_view context = {},
  std::source_location location = std::source_location::current()) {
  if (actual == expected)
    return;

  std::string message = context.empty() ? std::string{"values differ"} : std::string{context};
  if constexpr (std::formattable<const T &, char> && std::formattable<const U &, char>) {
    message += std::format(": expected '{}', got '{}'", expected, actual);
  }

  throw Failure{std::format("{}:{}: {}", location.file_name(), location.line(), message)};
}

export lam::ast::Expr parse_ok(std::string_view text) {
  lam::parser::Parser parser{std::string{text}};
  auto expr = parser.parse();

  if (const auto &error = parser.error()) {
    throw Failure{std::format("unexpected parse error at {}:{}: {} (source: '{}')", error->location.line,
      error->location.column, error->message, text)};
  }
  if (!expr)
    throw Failure{std::format("parser returned no expression without an error (source: '{}')", text)};

  return expr;
}

export lam::parser::ParseError parse_error(std::string_view text) {
  lam::parser::Parser parser{std::string{text}};
  auto expr = parser.parse();

  if (expr)
    throw Failure{std::format("expected a parse error, but parsing succeeded (source: '{}')", text)};
  if (!parser.error())
    throw Failure{std::format("parser failed without recording an error (source: '{}')", text)};

  return *parser.error();
}

export lam::ast::Expr evaluate_ok(std::string_view text) { return lam::krivine::evaluate(parse_ok(text)); }

export std::string normalize_source(std::string_view text) {
  auto result = evaluate_ok(text);
  return lam::printer::to_source(result);
}

export std::string normalize_debruijn(std::string_view text) {
  auto result = evaluate_ok(text);
  return lam::printer::to_debruijn(result);
}

} // namespace lam::test
