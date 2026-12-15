#include "runtime_bitcode.h"

#include "readback_runtime.inc"

namespace lam::codegen {

llvm::MemoryBufferRef runtime_bitcode() {
  return llvm::MemoryBufferRef(
    llvm::StringRef(reinterpret_cast<const char *>(runtime::bitcode), runtime::bitcode_size), "lam_readback_runtime");
}

} // namespace lam::codegen
