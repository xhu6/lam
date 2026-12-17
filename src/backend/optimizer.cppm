module;

#include "llvm/IR/Module.h"

export module lam.optimizer;

import std;

namespace lam::optimizer {

export void optimize(llvm::Module &module, bool enabled = true) {
  if (!enabled)
    return;

  // Optimization passes will be added here.
  (void)module;
}

} // namespace lam::optimizer
