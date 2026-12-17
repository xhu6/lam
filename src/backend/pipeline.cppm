module;

#include "llvm/IR/Module.h"

export module lam.pipeline;

import std;

import lam.ast;
import lam.generator;
import lam.optimizer;

namespace lam::pipeline {

export struct Options {
  bool verify = true;
  bool optimize = true;
};

export class Compiler {
  std::optional<std::string> error_;
  lam::generator::Generator generator_;

public:
  bool compile(const lam::ast::Expr &expr, Options options = {}) {
    error_.reset();

    generator_.generate(expr);

    if (!generator_.ok()) {
      error_ = generator_.error();
      return false;
    }

    if (options.verify && !generator_.verify()) {
      error_ = "generated module failed verification";
      return false;
    }

    lam::optimizer::optimize(generator_.get_module(), options.optimize);
    if (options.verify && !generator_.verify()) {
      error_ = "optimized module failed verification";
      return false;
    }

    return true;
  }

  bool ok() const { return !error_.has_value(); }
  const std::optional<std::string> &error() const { return error_; }

  std::string ir() const { return generator_.ir(); }
  llvm::Module &get_module() { return generator_.get_module(); }
};

} // namespace lam::pipeline