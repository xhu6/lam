export module lam.token;

import std;

namespace lam::token {

export enum class TokenType { Dot, Lam, LParen, RParen, Identifier, Eof, Error };

// A half-open byte range [offset, offset + length) in the original source.
export struct SourceSpan {
  std::size_t offset = 0;
  std::size_t length = 0;
};

export struct Token {
  TokenType type;
  std::string_view data;
  SourceSpan location;

public:
  Token(TokenType type, std::string_view data, SourceSpan location = {}) : type(type), data(data), location(location) {}
};

} // namespace lam::token
