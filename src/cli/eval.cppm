export module lam.cli.eval;

import std;

import lam.cli.compile;
import lam.cli.support;
import lam.krivine;
import lam.printer;

namespace lam::cli {

constexpr std::string_view usage = R"(Usage: lam [options] [file...]

Evaluate lambda calculus expressions.

Options:
  -c, --code <expr>  Evaluate <expr> from the command line
  -a, --ast          Print the parsed syntax tree before evaluating
  -d, --debruijn     Print the parsed expression using De Bruijn indices before evaluating
  --jit              Execute using the LLVM JIT backend instead of the interpreter
  --no-opt           Disable LLVM optimizations for the JIT backend
  -h, --help         Print this help and exit

With no code or files, lam starts an interactive REPL.
In the REPL, use :help for help and :quit to exit.
)";

export bool evaluate_source(std::string_view label, const std::string &source, bool show_ast, bool show_debruijn,
  std::size_t line_offset = 0, bool use_jit = false, bool optimize = true) {
  auto expr = parse_source(label, source, line_offset);
  if (!expr)
    return false;

  if (show_ast) {
    lam::printer::print(*expr, lam::printer::Style::Tree);
    std::println();
  }

  if (show_debruijn) {
    lam::printer::print(*expr, lam::printer::Style::DeBruijn);
    std::println();
  }

  if (use_jit) {
    auto result = lam::cli::run_expression(*expr, label, optimize);
    if (!result)
      return false;

    std::println("{}", *result);
    std::println();
    return true;
  }

  auto result = lam::krivine::evaluate(*expr);

  if (!result) {
    std::println(std::cerr, "{}: evaluation failed", label);
    return false;
  }

  lam::printer::print(result);
  std::println();

  return true;
}

export int repl(bool show_ast, bool show_debruijn, bool use_jit = false, bool optimize = true) {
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

    evaluate_source("<stdin>", line, show_ast, show_debruijn, line_number - 1, use_jit, optimize);
  }

  return 0;
}

export int eval_main(int argc, char **argv) {
  std::vector<Input> inputs;
  bool show_ast = false;
  bool show_debruijn = false;
  bool use_jit = false;
  bool optimize = true;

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

    if (arg == "--jit") {
      use_jit = true;
      continue;
    }

    if (arg == "--no-opt") {
      optimize = false;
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
    return repl(show_ast, show_debruijn, use_jit, optimize);

  int status = 0;

  for (const auto &input : inputs) {
    if (input.kind == Input::Kind::Code) {
      if (!evaluate_source("<code>", input.value, show_ast, show_debruijn, 0, use_jit, optimize))
        status = 1;
      continue;
    }

    auto source = read_file(input.value);
    if (!source) {
      std::println(std::cerr, "lam: cannot read '{}'", input.value);
      status = 1;
      continue;
    }

    if (!evaluate_source(input.value, *source, show_ast, show_debruijn, 0, use_jit, optimize))
      status = 1;
  }

  return status;
}

} // namespace lam::cli
