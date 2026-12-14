export module lam.cli.support;

import std;

import lam.parser;
import lam.ast;

namespace lam::cli {

export struct Input {
  enum class Kind { Code, File };

  Kind kind;
  std::string value;
};

export std::string_view trim(std::string_view text) {
  constexpr std::string_view whitespace = " \t\r\n";

  auto first = text.find_first_not_of(whitespace);
  if (first == std::string_view::npos)
    return {};

  auto last = text.find_last_not_of(whitespace);
  return text.substr(first, last - first + 1);
}

export std::optional<std::string> read_file(const std::string &path) {
  std::ifstream file(path, std::ios::binary);
  if (!file)
    return std::nullopt;

  std::ostringstream buffer;
  buffer << file.rdbuf();

  if (file.bad())
    return std::nullopt;

  return buffer.str();
}

void report_parse_error(
  std::string_view label, std::string_view source, const lam::parser::ParseError &error, std::size_t line_offset) {
  const auto &location = error.location;

  std::println(std::cerr, "{}:{}:{}: error: {}", label, location.line + line_offset, location.column, error.message);

  auto offset = std::min(location.offset, source.size());

  auto line_start = std::size_t{0};
  if (offset > 0) {
    auto previous_newline = source.rfind('\n', offset - 1);
    if (previous_newline != std::string_view::npos)
      line_start = previous_newline + 1;
  }

  auto line_end = source.find('\n', offset);
  if (line_end == std::string_view::npos)
    line_end = source.size();

  auto line = source.substr(line_start, line_end - line_start);
  if (!line.empty() && line.back() == '\r')
    line.remove_suffix(1);

  std::string caret;
  caret.reserve(offset - line_start);
  for (std::size_t i = line_start; i < offset && i < line_end; ++i)
    caret.push_back(source[i] == '\t' ? '\t' : ' ');

  auto width = location.length;
  if (width == 0)
    width = 1;
  width = std::min(width, line_end - offset);
  if (width == 0)
    width = 1;

  std::println(std::cerr, "{}", line);
  std::println(std::cerr, "{}{}", caret, std::string(width, '^'));
}

export std::optional<lam::ast::Expr> parse_source(
  std::string_view label, const std::string &source, std::size_t line_offset = 0) {
  lam::parser::Parser parser(source);
  auto expr = parser.parse();

  if (const auto &error = parser.error()) {
    report_parse_error(label, source, *error, line_offset);
    return std::nullopt;
  }

  if (!expr) {
    std::println(std::cerr, "{}: parse error", label);
    return std::nullopt;
  }

  return expr;
}

} // namespace lam::cli
