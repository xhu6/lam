export module lam.parser;

import std;

import lam.ast;
import lam.token;
import lam.tokenizer;

namespace lam::parser {

using lam::tokenizer::Tokenizer;
using namespace lam::ast;
using lam::token::TokenType;

export class Parser {
  Tokenizer tokenizer;
  std::vector<std::string_view> vars;

  std::optional<std::size_t> get_index(std::string_view var) {
    for (std::size_t i = vars.size(); i-- > 0;) {
      if (var == vars[i])
        return vars.size() - 1 - i;
    }

    return {};
  }

  Expr parse_variable() {
    auto token = tokenizer.peek();
    if (token.type != TokenType::Identifier)
      return {};

    tokenizer.skip();
    return make_expr(Variable{get_index(token.data)});
  }

  Expr parse_application() {
    auto e = parse_atom();
    if (!e)
      return {};

    while (auto atom = parse_atom()) {
      e = make_expr(Application{std::move(e), std::move(atom)});
    }

    return e;
  }

  Expr parse_abstraction() {
    if (tokenizer.peek().type != TokenType::Lam)
      return {};
    tokenizer.skip();

    if (tokenizer.peek().type != TokenType::Identifier)
      return {};
    vars.push_back(tokenizer.peek().data);
    tokenizer.skip();

    if (tokenizer.peek().type != TokenType::Dot)
      return {};
    tokenizer.skip();

    auto e = parse_expression();
    if (!e)
      return {};

    vars.pop_back();

    return make_expr(Abstraction{std::move(e)});
  }

  Expr parse_atom() {
    // ( expression )
    if (tokenizer.peek().type == TokenType::LParen) {
      tokenizer.skip();
      auto e = parse_expression();

      if (tokenizer.peek().type != TokenType::RParen)
        return {};

      tokenizer.skip();

      return e;
    }

    return parse_variable();
  }

  Expr parse_expression() {
    if (tokenizer.peek().type == TokenType::Lam) {
      return parse_abstraction();
    }

    return parse_application();
  }

public:
  Parser(std::string input) : tokenizer(input) {};

  Expr parse() { return parse_expression(); };

  bool at_end() { return tokenizer.peek().type == TokenType::Eof; }
};

}; // namespace lam::parser
