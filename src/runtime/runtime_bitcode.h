#pragma once

#include "llvm/Support/MemoryBuffer.h"

namespace lam::codegen {

llvm::MemoryBufferRef runtime_bitcode();

} // namespace lam::codegen
