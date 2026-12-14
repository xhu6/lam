export module lam.parser;

import std;

import lam.ast;
import lam.interner;
import lam.token;
import lam.tokenizer;

namespace lam::parser {

using lam::interner::name_of;
using lam::token::SourceSpan;
using lam::tokenizer::Tokenizer;
using namespace lam::ast;
using lam::token::Token;
using lam::token::TokenType;

// A resolved location in the source, with both byte and line/column positions.
export struct SourceLocation {
  std::size_t offset = 0;
  std::size_t length = 0;
  std::size_t line = 1;
  std::size_t column = 1;
};

export struct ParseError {
  std::string message;
  SourceLocation location;
};

export class Parser {
  std::string source;
  Tokenizer tokenizer;
  std::vector<NameID> vars;
  std::optional<ParseError> error_;

  // Trailing whitespace is insignificant and would otherwise put the Eof token
  // (and any error reported there) on an empty line past the last real token.
  static std::string strip_trailing_whitespace(std::string input) {
    while (!input.empty() && std::isspace(static_cast<unsigned char>(input.back())))
      input.pop_back();

    return input;
  }

  std::optional<std::size_t> get_index(NameID var) {
    for (std::size_t i = vars.size(); i-- > 0;) {
      if (var == vars[i])
        return vars.size() - 1 - i;
    }

    return {};
  }

  SourceLocation locate(SourceSpan span) const {
    SourceLocation location;
    location.offset = std::min(span.offset, source.size());
    location.length = span.length;

    for (std::size_t i = 0; i < location.offset; ++i) {
      if (source[i] == '\n') {
        ++location.line;
        location.column = 1;
      } else {
        ++location.column;
      }
    }

    return location;
  }

  void report(std::string message, SourceSpan span) {
    if (!error_)
      error_ = ParseError{std::move(message), locate(span)};
  }

  Expr fail(std::string message, SourceSpan span) {
    report(std::move(message), span);
    return {};
  }

  std::string describe(const Token &token) const {
    switch (token.type) {
    case TokenType::Dot:
      return "'.'";
    case TokenType::Lam:
      return "'lam'";
    case TokenType::LParen:
      return "'('";
    case TokenType::RParen:
      return "')'";
    case TokenType::Identifier:
      return std::format("identifier '{}'", name_of(token.text));
    case TokenType::Eof:
      return "end of input";
    case TokenType::Error:
      return std::format("unexpected character '{}'", name_of(token.text));
    }

    return "unknown token";
  }

  Expr parse_variable() {
    auto token = tokenizer.peek();
    if (token.type != TokenType::Identifier)
      return {};

    tokenizer.skip();
    return make_expr(Variable{get_index(token.text), token.text});
  }

  Expr parse_application() {
    auto e = parse_atom();
    if (!e)
      return {};

    while (true) {
      auto atom = parse_atom();
      if (!atom) {
        // A real error (as opposed to simply reaching the end of an atom
        // sequence) must fail the whole application.
        if (error_)
          return {};
        break;
      }

      e = make_expr(Application{std::move(e), std::move(atom)});
    }

    return e;
  }

  Expr parse_abstraction() {
    if (tokenizer.peek().type != TokenType::Lam)
      return {};
    tokenizer.skip();

    auto parameter = tokenizer.peek();
    if (parameter.type != TokenType::Identifier) {
      return fail(
        std::format("expected a parameter name after 'lam', found {}", describe(parameter)), parameter.location);
    }
    vars.push_back(parameter.text);
    tokenizer.skip();

    auto dot = tokenizer.peek();
    if (dot.type != TokenType::Dot) {
      vars.pop_back();
      return fail(std::format("expected '.' after the parameter, found {}", describe(dot)), dot.location);
    }
    tokenizer.skip();

    auto e = parse_expression();
    if (!e) {
      vars.pop_back();
      return {};
    }

    vars.pop_back();

    return make_expr(Abstraction{std::move(e), parameter.text});
  }

  Expr parse_atom() {
    // ( expression )
    if (tokenizer.peek().type == TokenType::LParen) {
      tokenizer.skip();
      auto e = parse_expression();

      if (!e)
        return {};

      auto closing = tokenizer.peek();
      if (closing.type != TokenType::RParen) {
        return fail(std::format("expected ')', found {}", describe(closing)), closing.location);
      }

      tokenizer.skip();

      return e;
    }

    return parse_variable();
  }

  Expr parse_expression() {
    if (tokenizer.peek().type == TokenType::Lam) {
      return parse_abstraction();
    }

    auto e = parse_application();
    if (!e && !error_) {
      auto token = tokenizer.peek();
      report(std::format("expected an expression, found {}", describe(token)), token.location);
    }

    return e;
  }

public:
  Parser(std::string input) : source(strip_trailing_whitespace(std::move(input))), tokenizer(source) {};

  Expr parse() {
    auto e = parse_expression();
    if (!e)
      return {};

    if (!at_end()) {
      auto token = tokenizer.peek();
      if (token.type == TokenType::Error)
        report(describe(token), token.location);
      else
        report(std::format("unexpected trailing input, found {}", describe(token)), token.location);
      return {};
    }

    return e;
  };

  const std::optional<ParseError> &error() const { return error_; }

  bool at_end() { return tokenizer.peek().type == TokenType::Eof; }
};

}; // namespace lam::parser
