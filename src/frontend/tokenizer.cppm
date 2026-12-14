export module lam.tokenizer;

import std;
import lam.interner;
import lam.token;

namespace lam::tokenizer {

using lam::interner::intern_name;
using lam::interner::invalid_id;
using lam::token::Token;
using lam::token::TokenType;

export class Tokenizer {
  std::string data;
  std::size_t ptr = 0;
  std::deque<Token> buffer;

  bool extract(TokenType type, std::string_view sv) {
    if (ptr > data.size()) {
      return false;
    }

    auto substr = std::string_view(data).substr(ptr, sv.size());
    if (substr != sv) {
      return false;
    }

    buffer.push_back({type, invalid_id, {ptr, sv.size()}});
    ptr += sv.size();

    return true;
  }

  bool extract_identifier() {
    std::size_t cur = ptr;

    while (cur < data.size() && std::isalnum(static_cast<unsigned char>(data[cur]))) {
      cur++;
    }

    if (ptr != cur) {
      auto raw = std::string_view(data).substr(ptr, cur - ptr);
      if (raw == "lam") {
        buffer.push_back({TokenType::Lam, invalid_id, {ptr, cur - ptr}});
      } else {
        buffer.push_back({TokenType::Identifier, intern_name(raw), {ptr, cur - ptr}});
      }
      ptr = cur;
      return true;
    }

    return false;
  }

  void extract_error() {
    buffer.push_back({TokenType::Error, intern_name(std::string_view(data).substr(ptr, 1)), {ptr, 1}});
    ptr++;
  }

  void extract_eof() { buffer.push_back({TokenType::Eof, invalid_id, {ptr, 0}}); }

  void skip_whitespace() {
    while (ptr < data.size()) {
      if (!std::isspace(static_cast<unsigned char>(data[ptr]))) {
        return;
      }

      ptr++;
    }
  }

  void add_token() {
    skip_whitespace();

    if (extract(TokenType::LParen, "("))
      return;
    if (extract(TokenType::Dot, "."))
      return;
    if (extract(TokenType::RParen, ")"))
      return;
    if (extract_identifier())
      return;

    if (ptr >= data.size()) {
      extract_eof();
      return;
    }

    extract_error();
  }

  void add_tokens(std::size_t n) {
    for (std::size_t i = 0; i < n; i++) {
      add_token();
    }
  }

public:
  Tokenizer(std::string data) : data(std::move(data)) {}

  Token peek(std::size_t n = 0) {
    if (buffer.size() <= n) {
      add_tokens(n + 1 - buffer.size());
    }

    return buffer[n];
  }

  void skip(std::size_t n = 1) {
    if (buffer.size() < n) {
      add_tokens(n - buffer.size());
    }

    for (std::size_t i = 0; i < n; i++) {
      buffer.pop_front();
    }
  }
};

} // namespace lam::tokenizer
