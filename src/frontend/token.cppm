export module lam.token;

import std;

namespace lam::token {

export enum class TokenType { Dot, Lam, LParen, RParen, Identifier, Eof, Error };

export struct Token {
  TokenType type;
  std::string_view data;

public:
  Token(TokenType type, std::string_view data) : type(type), data(data) {}
};

} // namespace lam::token
