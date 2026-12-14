import std;

import lam.test;
import lam.token;
import lam.tokenizer;

namespace {

using lam::test::check_eq;
using lam::token::TokenType;
using lam::tokenizer::Tokenizer;

int type_as_int(TokenType type) { return static_cast<int>(type); }

} // namespace

void tokenizer_tests(lam::test::Suite &suite) {
  suite.test("tokenizer: punctuation, identifiers, and spans", [] {
    Tokenizer tokenizer("  (lam x. x)  ");

    auto open = tokenizer.peek();
    check_eq(type_as_int(open.type), type_as_int(TokenType::LParen), "opening paren type");
    check_eq(open.data, "(", "opening paren text");
    check_eq(open.location.offset, 2, "opening paren offset");
    check_eq(open.location.length, 1, "opening paren length");

    tokenizer.skip();

    auto lam = tokenizer.peek();
    check_eq(type_as_int(lam.type), type_as_int(TokenType::Lam), "lam keyword type");
    check_eq(lam.data, "lam", "lam keyword text");
    check_eq(lam.location.offset, 3, "lam keyword offset");
    check_eq(lam.location.length, 3, "lam keyword length");

    tokenizer.skip();

    auto parameter = tokenizer.peek();
    check_eq(type_as_int(parameter.type), type_as_int(TokenType::Identifier), "parameter type");
    check_eq(parameter.data, "x", "parameter text");
    check_eq(parameter.location.offset, 7, "parameter offset");

    tokenizer.skip();

    auto dot = tokenizer.peek();
    check_eq(type_as_int(dot.type), type_as_int(TokenType::Dot), "dot type");
    check_eq(dot.location.offset, 8, "dot offset");

    tokenizer.skip();

    auto body = tokenizer.peek();
    check_eq(type_as_int(body.type), type_as_int(TokenType::Identifier), "body type");
    check_eq(body.location.offset, 10, "body offset");

    tokenizer.skip();

    auto close = tokenizer.peek();
    check_eq(type_as_int(close.type), type_as_int(TokenType::RParen), "closing paren type");
    check_eq(close.location.offset, 11, "closing paren offset");

    tokenizer.skip();

    auto eof = tokenizer.peek();
    check_eq(type_as_int(eof.type), type_as_int(TokenType::Eof), "eof type");
    check_eq(eof.data, "", "eof text");
    check_eq(eof.location.offset, 14, "eof offset");
    check_eq(eof.location.length, 0, "eof length");
  });

  suite.test("tokenizer: keyword is matched exactly", [] {
    Tokenizer tokenizer("lam lambda lam1 x1 _");

    auto first = tokenizer.peek();
    check_eq(type_as_int(first.type), type_as_int(TokenType::Lam), "first token");
    check_eq(first.data, "lam", "first text");
    tokenizer.skip();

    auto lambda = tokenizer.peek();
    check_eq(type_as_int(lambda.type), type_as_int(TokenType::Identifier), "lambda identifier");
    check_eq(lambda.data, "lambda", "lambda text");
    check_eq(lambda.location.offset, 4, "lambda offset");
    tokenizer.skip();

    auto lam1 = tokenizer.peek();
    check_eq(type_as_int(lam1.type), type_as_int(TokenType::Identifier), "lam1 identifier");
    check_eq(lam1.data, "lam1", "lam1 text");
    check_eq(lam1.location.offset, 11, "lam1 offset");
    tokenizer.skip();

    auto x1 = tokenizer.peek();
    check_eq(type_as_int(x1.type), type_as_int(TokenType::Identifier), "x1 identifier");
    check_eq(x1.data, "x1", "x1 text");
    check_eq(x1.location.offset, 16, "x1 offset");
    tokenizer.skip();

    auto error = tokenizer.peek();
    check_eq(type_as_int(error.type), type_as_int(TokenType::Error), "underscore error");
    check_eq(error.data, "_", "underscore error text");
    check_eq(error.location.offset, 19, "underscore offset");
    check_eq(error.location.length, 1, "underscore length");
    tokenizer.skip();

    auto eof = tokenizer.peek();
    check_eq(type_as_int(eof.type), type_as_int(TokenType::Eof), "eof after error");
    check_eq(eof.location.offset, 20, "eof offset");
  });

  suite.test("tokenizer: all ASCII whitespace is skipped", [] {
    Tokenizer tokenizer("\t\n x\r\v\f");

    auto x = tokenizer.peek();
    check_eq(type_as_int(x.type), type_as_int(TokenType::Identifier), "identifier after whitespace");
    check_eq(x.data, "x", "identifier text");
    check_eq(x.location.offset, 3, "identifier offset");
    check_eq(x.location.length, 1, "identifier length");
    tokenizer.skip();

    auto eof = tokenizer.peek();
    check_eq(type_as_int(eof.type), type_as_int(TokenType::Eof), "eof after whitespace");
    check_eq(eof.location.offset, 7, "eof offset");
  });

  suite.test("tokenizer: unexpected characters become individual error tokens", [] {
    Tokenizer tokenizer("@#$");

    for (std::size_t i = 0; i < 3; ++i) {
      auto token = tokenizer.peek();
      check_eq(type_as_int(token.type), type_as_int(TokenType::Error), "error token type");
      check_eq(token.data.size(), std::size_t{1}, "error token length");
      check_eq(token.location.offset, i, "error token offset");
      check_eq(token.location.length, std::size_t{1}, "error token span length");
      tokenizer.skip();
    }

    auto eof = tokenizer.peek();
    check_eq(type_as_int(eof.type), type_as_int(TokenType::Eof), "eof after errors");
    check_eq(eof.location.offset, 3, "eof offset");
  });

  suite.test("tokenizer: peeking buffers tokens and skipping advances", [] {
    Tokenizer tokenizer("a b");

    auto second = tokenizer.peek(1);
    check_eq(type_as_int(second.type), type_as_int(TokenType::Identifier), "second token type");
    check_eq(second.data, "b", "second token text");
    check_eq(second.location.offset, 2, "second token offset");

    auto first = tokenizer.peek(0);
    check_eq(first.data, "a", "first token still available");
    check_eq(first.location.offset, 0, "first token offset");

    tokenizer.skip();
    auto remaining = tokenizer.peek();
    check_eq(remaining.data, "b", "peek after skip");
    check_eq(remaining.location.offset, 2, "peek after skip offset");

    tokenizer.skip();
    auto eof = tokenizer.peek();
    check_eq(type_as_int(eof.type), type_as_int(TokenType::Eof), "eof after skipping all");
    check_eq(eof.location.offset, 3, "eof offset after skipping all");
  });

  suite.test("tokenizer: repeated eof peeks stay at end of input", [] {
    Tokenizer empty("");
    auto first = empty.peek();
    auto second = empty.peek(1);
    check_eq(type_as_int(first.type), type_as_int(TokenType::Eof), "first eof");
    check_eq(type_as_int(second.type), type_as_int(TokenType::Eof), "second eof");
    check_eq(first.location.offset, std::size_t{0}, "empty eof offset");
    check_eq(second.location.offset, std::size_t{0}, "empty repeated eof offset");

    Tokenizer tokenizer("x");
    tokenizer.skip();
    auto eof = tokenizer.peek();
    check_eq(type_as_int(eof.type), type_as_int(TokenType::Eof), "eof after identifier");
    check_eq(eof.location.offset, std::size_t{1}, "eof offset after identifier");
    check_eq(eof.location.length, std::size_t{0}, "eof length after identifier");
  });
}
