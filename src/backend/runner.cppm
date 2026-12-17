module;
#include "llvm/ExecutionEngine/ExecutionEngine.h"
#include "llvm/ExecutionEngine/MCJIT.h"
#include "llvm/ExecutionEngine/SectionMemoryManager.h"
#include "llvm/IR/LLVMContext.h"
#include "llvm/IRReader/IRReader.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/SourceMgr.h"
#include "llvm/Support/TargetSelect.h"
#include "llvm/Support/raw_ostream.h"

export module lam.runner;

import std;

namespace lam::runner {

export class Runner {
  std::optional<std::string> error_;

public:
  std::optional<std::string> run(std::string_view ir, bool optimize = true) {
    error_.reset();

    static std::once_flag initialize_targets;
    std::call_once(initialize_targets, [] {
      llvm::InitializeNativeTarget();
      llvm::InitializeNativeTargetAsmPrinter();
      llvm::InitializeNativeTargetAsmParser();
    });

    std::string text{ir};
    auto buffer = llvm::MemoryBuffer::getMemBufferCopy(text, "lam");
    llvm::LLVMContext jit_context;
    llvm::SMDiagnostic diagnostic;
    auto jit_module = llvm::parseIR(*buffer, diagnostic, jit_context);

    if (!jit_module) {
      std::string message;
      llvm::raw_string_ostream stream(message);
      diagnostic.print("lam", stream);
      stream.flush();
      error_ = message;
      return std::nullopt;
    }

    std::string engine_error;
    std::unique_ptr<llvm::ExecutionEngine> engine(llvm::EngineBuilder(std::move(jit_module))
        .setEngineKind(llvm::EngineKind::JIT)
        .setMCJITMemoryManager(std::make_unique<llvm::SectionMemoryManager>())
        .setErrorStr(&engine_error)
        .create());

    if (!engine) {
      error_ = engine_error.empty() ? "failed to create LLVM execution engine" : engine_error;
      return std::nullopt;
    }

    auto entry_address = engine->getFunctionAddress("lam_run_readback");
    if (entry_address == 0) {
      error_ = "cannot find generated lam_run_readback function";
      return std::nullopt;
    }

    using ReadbackFunction = char *(*)();
    auto readback_function = reinterpret_cast<ReadbackFunction>(entry_address);

    char *normalized = readback_function();
    if (!normalized) {
      error_ = "generated readback returned no result";
      return std::nullopt;
    }

    std::string output{normalized};
    std::free(normalized);
    return output;
  }

  const std::optional<std::string> &error() const { return error_; }
};

} // namespace lam::runner
