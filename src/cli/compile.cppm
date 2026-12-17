export module lam.cli.compile;

import std;

import lam.ast;
import lam.cli.support;
import lam.generator;
import lam.runner;
import lam.pipeline;

namespace lam::cli {

constexpr std::string_view compile_usage = R"(Usage: lam compile [options] [file...]

Compile lambda calculus expressions to LLVM IR.

Options:
  -c, --code <expr>    Compile <expr> from the command line
  -o, --output <file>  Write output to <file> (default: stdout)
  --no-opt             Disable LLVM optimizations
  -h, --help           Print this help and exit

With no code or files, lam compile reads from standard input.
)";

std::optional<std::string> compile_expression(
  const lam::ast::Expr &expr, std::string_view label, bool optimize = true) {
  lam::pipeline::Compiler compiler;
  lam::pipeline::Options options;
  options.optimize = optimize;
  if (!compiler.compile(expr, options)) {
    std::println(std::cerr, "{}: error: {}", label, compiler.error().value_or("compilation failed"));
    return std::nullopt;
  }
  return compiler.ir();
}

std::optional<std::string> compile_source(
  std::string_view label, const std::string &source, std::size_t line_offset = 0, bool optimize = true) {
  auto expr = parse_source(label, source, line_offset);
  if (!expr)
    return std::nullopt;

  return compile_expression(*expr, label, optimize);
}

export std::optional<std::string> run_expression(
  const lam::ast::Expr &expr, std::string_view label, bool optimize = true) {
  auto ir = compile_expression(expr, label, optimize);
  if (!ir)
    return std::nullopt;

  lam::runner::Runner runner;
  auto result = runner.run(*ir, optimize);
  if (!result) {
    std::println(std::cerr, "{}: error: {}", label, runner.error().value_or("execution failed"));
    return std::nullopt;
  }

  return result;
}

export int compile_main(int argc, char **argv) {
  struct CompileInput {
    Input::Kind kind;
    std::string value;
    std::string label;
  };

  std::vector<CompileInput> inputs;
  std::optional<std::string> output_path;
  bool optimize = true;

  for (int i = 2; i < argc; ++i) {
    std::string_view arg = argv[i];

    if (arg == "-h" || arg == "--help") {
      std::print("{}", compile_usage);
      return 0;
    }

    if (arg == "-c" || arg == "--code") {
      if (i + 1 >= argc) {
        std::println(std::cerr, "lam compile: option '{}' requires an argument", arg);
        std::println(std::cerr, "Try 'lam compile --help' for more information.");
        return 2;
      }

      inputs.push_back({Input::Kind::Code, argv[++i], "<code>"});
      continue;
    }

    if (arg == "-o" || arg == "--output") {
      if (i + 1 >= argc) {
        std::println(std::cerr, "lam compile: option '{}' requires an argument", arg);
        std::println(std::cerr, "Try 'lam compile --help' for more information.");
        return 2;
      }

      output_path = argv[++i];
      continue;
    }

    if (arg == "--no-opt") {
      optimize = false;
      continue;
    }

    if (arg == "--") {
      for (++i; i < argc; ++i)
        inputs.push_back({Input::Kind::File, argv[i], argv[i]});
      break;
    }

    if (arg.size() > 1 && arg.front() == '-') {
      std::println(std::cerr, "lam compile: unknown option '{}'", arg);
      std::println(std::cerr, "Try 'lam compile --help' for more information.");
      return 2;
    }

    inputs.push_back({Input::Kind::File, std::string(arg), std::string(arg)});
  }

  if (inputs.empty()) {
    std::ostringstream buffer;
    buffer << std::cin.rdbuf();
    inputs.push_back({Input::Kind::Code, buffer.str(), "<stdin>"});
  }

  std::string output_text;
  int status = 0;

  for (const auto &input : inputs) {
    std::optional<std::string> result;

    if (input.kind == Input::Kind::Code) {
      result = compile_source(input.label, input.value, 0, optimize);
    } else {
      auto source = read_file(input.value);
      if (!source) {
        std::println(std::cerr, "lam: cannot read '{}'", input.value);
        status = 1;
        continue;
      }
      result = compile_source(input.label, *source, 0, optimize);
    }

    if (!result) {
      status = 1;
      continue;
    }

    output_text += *result;
  }

  if (output_path) {
    std::ofstream out(*output_path, std::ios::binary);
    if (!out) {
      std::println(std::cerr, "lam: cannot write '{}'", *output_path);
      return 1;
    }
    out << output_text;
    if (!out) {
      std::println(std::cerr, "lam: cannot write '{}'", *output_path);
      return 1;
    }
  } else {
    std::cout << output_text;
    if (!std::cout) {
      std::println(std::cerr, "lam: cannot write output");
      return 1;
    }
  }

  return status;
}

} // namespace lam::cli
