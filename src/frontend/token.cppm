export module lam.token;

import std;

import lam.interner;

namespace lam::token {

export enum class TokenType { Dot, Lam, LParen, RParen, Identifier, Eof, Error };

// A half-open byte range [offset, offset + length) in the original source.
export struct SourceSpan {
  std::size_t offset = 0;
  std::size_t length = 0;
};

export struct Token {
  TokenType type;
  // Interned lexeme for Identifier and Error tokens; invalid_id otherwise.
  lam::interner::NameID text;
  SourceSpan location;

public:
  Token(TokenType type, lam::interner::NameID text, SourceSpan location = {})
      : type(type), text(text), location(location) {}
};

} // namespace lam::token
