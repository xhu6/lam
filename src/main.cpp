import std;

import lam.parser;
import lam.analysis;
import lam.krivine;
import lam.printer;

namespace {

constexpr std::string_view usage = R"(Usage: lam [options] [file...]

Evaluate lambda calculus expressions.

Options:
  -c, --code <expr>  Evaluate <expr> from the command line
  -a, --ast          Print the parsed syntax tree before evaluating
  -d, --debruijn     Print the parsed expression using De Bruijn indices before evaluating
  -h, --help         Print this help and exit

With no code or files, lam starts an interactive REPL.
In the REPL, use :help for help and :quit to exit.
)";

std::string_view trim(std::string_view text) {
  constexpr std::string_view whitespace = " \t\r\n";

  auto first = text.find_first_not_of(whitespace);
  if (first == std::string_view::npos)
    return {};

  auto last = text.find_last_not_of(whitespace);
  return text.substr(first, last - first + 1);
}

std::optional<std::string> read_file(const std::string &path) {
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

bool evaluate_source(
  std::string_view label, const std::string &source, bool show_ast, bool show_debruijn, std::size_t line_offset = 0) {
  lam::parser::Parser parser(source);
  auto expr = parser.parse();

  if (const auto &error = parser.error()) {
    report_parse_error(label, source, *error, line_offset);
    return false;
  }

  if (!expr) {
    std::println(std::cerr, "{}: parse error", label);
    return false;
  }

  if (show_ast) {
    lam::printer::print(expr, lam::printer::Style::Tree);
    std::println();
  }

  if (show_debruijn) {
    lam::printer::print(expr, lam::printer::Style::DeBruijn);
    std::println();
  }

  auto result = lam::krivine::evaluate(expr);

  if (!result) {
    std::println(std::cerr, "{}: evaluation failed", label);
    return false;
  }

  lam::printer::print(result);
  std::println();

  return true;
}

int repl(bool show_ast, bool show_debruijn) {
  std::println("lam REPL. Type :help for help, :quit to exit.");

  std::string line;
  std::size_t line_number = 0;

  while (true) {
    std::print("> ");
    std::cout.flush();

    if (!std::getline(std::cin, line)) {
      std::println();
      break;
    }

    ++line_number;

    auto input = trim(line);
    if (input.empty())
      continue;

    if (input == ":quit" || input == ":q")
      break;

    if (input == ":help" || input == ":h") {
      std::println("  <expression>  evaluate an expression");
      std::println("  :help, :h     show this help");
      std::println("  :quit, :q     exit");
      continue;
    }

    if (input.front() == ':') {
      std::println(std::cerr, "unknown command '{}'", input);
      continue;
    }

    evaluate_source("<stdin>", line, show_ast, show_debruijn, line_number - 1);
  }

  return 0;
}

struct Input {
  enum class Kind { Code, File };

  Kind kind;
  std::string value;
};

} // namespace

int main(int argc, char **argv) {
  std::vector<Input> inputs;
  bool show_ast = false;
  bool show_debruijn = false;

  for (int i = 1; i < argc; ++i) {
    std::string_view arg = argv[i];

    if (arg == "-h" || arg == "--help") {
      std::print("{}", usage);
      return 0;
    }

    if (arg == "-a" || arg == "--ast") {
      show_ast = true;
      continue;
    }

    if (arg == "-d" || arg == "--debruijn") {
      show_debruijn = true;
      continue;
    }

    if (arg == "-c" || arg == "--code") {
      if (i + 1 >= argc) {
        std::println(std::cerr, "lam: option '{}' requires an argument", arg);
        std::println(std::cerr, "Try 'lam --help' for more information.");
        return 2;
      }

      inputs.push_back({Input::Kind::Code, argv[++i]});
      continue;
    }

    if (arg == "--") {
      for (++i; i < argc; ++i) {
        inputs.push_back({Input::Kind::File, argv[i]});
      }
      break;
    }

    if (arg.size() > 1 && arg.front() == '-') {
      std::println(std::cerr, "lam: unknown option '{}'", arg);
      std::println(std::cerr, "Try 'lam --help' for more information.");
      return 2;
    }

    inputs.push_back({Input::Kind::File, std::string(arg)});
  }

  if (inputs.empty())
    return repl(show_ast, show_debruijn);

  int status = 0;

  for (const auto &input : inputs) {
    if (input.kind == Input::Kind::Code) {
      if (!evaluate_source("<code>", input.value, show_ast, show_debruijn))
        status = 1;
      continue;
    }

    auto source = read_file(input.value);
    if (!source) {
      std::println(std::cerr, "lam: cannot read '{}'", input.value);
      status = 1;
      continue;
    }

    if (!evaluate_source(input.value, *source, show_ast, show_debruijn))
      status = 1;
  }

  return status;
}
