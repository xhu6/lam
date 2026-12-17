module;
#include "llvm/Bitcode/BitcodeReader.h"
#include "llvm/IR/BasicBlock.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/DerivedTypes.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/GlobalVariable.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/LLVMContext.h"
#include "llvm/IR/Module.h"
#include "llvm/IR/Type.h"
#include "llvm/IR/Verifier.h"
#include "llvm/Linker/Linker.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/TargetParser/Host.h"
#include "llvm/TargetParser/Triple.h"

#include "runtime_bitcode.h"

export module lam.generator;

import std;

import lam.ast;
import lam.analysis;
import lam.interner;

namespace lam::generator {

using namespace lam::ast;
using namespace lam::analysis;

using llvm::Value, llvm::Function, llvm::StructType, llvm::FunctionType, llvm::FunctionCallee, llvm::PointerType,
  llvm::BasicBlock, llvm::LLVMContext, llvm::Module, llvm::IRBuilder;

export class Generator {
  std::unique_ptr<LLVMContext> context;
  std::unique_ptr<Module> module;
  std::unique_ptr<IRBuilder<>> builder;

  Resolution resolution;
  Captures captures;

  // { ptr env, ptr code }
  StructType *closure_type = nullptr;

  // %struct.lam_binder = { ptr code, ptr name }
  StructType *binder_type = nullptr;

  // { ptr env, ptr code } (ptr env, ptr arg.env, ptr arg.code)
  FunctionType *code_type = nullptr;

  // ptr
  PointerType *ptr_type = nullptr;

  // ptr @lam_env_alloc(i64 n)
  FunctionCallee alloc_env = nullptr;

  // { ptr env, ptr code } @lam_marker(ptr name, i64 length)
  FunctionCallee marker = nullptr;

  bool runtime_emitted_ = false;

  std::optional<std::string> error_;

  // Code function name -> binder name, used when printing normalized values.
  std::unordered_map<std::string, std::string> binder_names_;
  // Vector of lambdas generated
  std::vector<std::pair<Function *, std::string>> lambda_binders_;
  std::unordered_set<std::string> free_names_;

  // State of the function currently being emitted.

  // ptr to N x %struct.lam_closure slots
  Value *current_env = nullptr;
  // binder -> slot in current_env
  std::unordered_map<NodeID, std::uint32_t> env_index;
  // binder -> SSA value here
  std::unordered_map<NodeID, Value *> locals;

  Value *resolve(NodeID binder) {
    // Check local
    auto it = locals.find(binder);
    if (it != locals.end())
      return it->second;

    // Check env
    auto it2 = env_index.find(binder);
    if (it2 != env_index.end()) {
      Value *slot = builder->CreateGEP(closure_type, current_env, {builder->getInt32(it2->second)}, "cap.addr");
      return builder->CreateLoad(closure_type, slot, "cap");
    }

    return nullptr;
  }

  Value *generate_variable(const Expr &e, const Variable &node) {
    auto it = resolution.find(e->id);
    if (it == resolution.end()) {
      auto name = node.name ? std::string{lam::interner::name_of(*node.name)} : std::string{"?"};
      auto *name_global = builder->CreateGlobalString(name, "free.name", 0, module.get());
      return builder->CreateCall(marker, {name_global, builder->getInt64(name.size())}, "free");
    }

    if (auto *value = resolve(it->second))
      return value;

    if (!error_)
      error_ = std::format("unresolved variable (node {})", e->id);
    return llvm::Constant::getNullValue(closure_type);
  }

  void collect_free_names(const Expr &e) {
    std::visit(
      [&](const auto &node) {
        using T = std::decay_t<decltype(node)>;
        if constexpr (std::is_same_v<T, Variable>) {
          if (!resolution.contains(e->id) && node.name)
            free_names_.emplace(lam::interner::name_of(*node.name));
        } else if constexpr (std::is_same_v<T, Abstraction>) {
          collect_free_names(node.body);
        } else {
          static_assert(std::is_same_v<T, Application>, "Generator must cover all variant alternatives");
          collect_free_names(node.left);
          collect_free_names(node.right);
        }
      },
      e->data);
  }

  Function *create_abstraction_code(const Expr &e, const Abstraction &node, const std::vector<NodeID> &captured) {
    auto function_name = std::format("lam_abs_{}", e->id);
    auto *code = Function::Create(code_type, Function::InternalLinkage, function_name, module.get());
    std::string binder_name = node.name ? std::string{lam::interner::name_of(*node.name)} : std::string{"x"};
    binder_names_[function_name] = binder_name;
    lambda_binders_.emplace_back(code, binder_name);

    auto *entry = BasicBlock::Create(*context, "entry", code);
    auto saved_ip = builder->saveIP();
    auto saved_env = current_env;
    auto saved_env_index = std::move(env_index);
    auto saved_locals = std::move(locals);

    builder->SetInsertPoint(entry);

    auto arg_iter = code->arg_begin();
    Value *captured_env = &*arg_iter++;
    Value *argument_env = &*arg_iter++;
    Value *argument_code = &*arg_iter;
    captured_env->setName("env");
    argument_env->setName("arg.env");
    argument_code->setName("arg.code");

    Value *parameter = llvm::PoisonValue::get(closure_type);
    parameter = builder->CreateInsertValue(parameter, argument_env, {0}, "arg.env");
    parameter = builder->CreateInsertValue(parameter, argument_code, {1}, "arg");

    current_env = captured_env;
    env_index.clear();
    for (std::uint32_t i = 0; i < captured.size(); ++i)
      env_index.emplace(captured[i], i);

    locals.clear();
    locals.emplace(e->id, parameter);

    Value *body = _generate(node.body);
    builder->CreateRet(body);

    builder->restoreIP(saved_ip);
    current_env = saved_env;
    env_index = std::move(saved_env_index);
    locals = std::move(saved_locals);

    return code;
  }

  Value *generate_abstraction(const Expr &e, const Abstraction &node) {
    const auto &captured = captures.at(e->id);

    // Create env
    Value *env = llvm::ConstantPointerNull::get(ptr_type);
    if (!captured.empty()) {
      env = builder->CreateCall(alloc_env, {builder->getInt64(captured.size())}, "env");

      for (std::size_t i = 0; i < captured.size(); ++i) {
        Value *value = resolve(captured[i]);
        if (!value) {
          if (!error_)
            error_ = std::format("cannot resolve captured binder (node {})", captured[i]);
          value = llvm::Constant::getNullValue(closure_type);
        }

        Value *slot = builder->CreateGEP(closure_type, env, {builder->getInt32(i)}, "env.slot");
        builder->CreateStore(value, slot);
      }
    }

    Function *code = create_abstraction_code(e, node, captured);

    Value *closure = llvm::PoisonValue::get(closure_type);
    closure = builder->CreateInsertValue(closure, env, {0}, "closure.env");
    closure = builder->CreateInsertValue(closure, code, {1}, "closure");
    return closure;
  }

  Value *generate_application(const Expr &e, const Application &node) {
    (void)e;
    Value *callee = _generate(node.left);
    Value *argument = _generate(node.right);

    Value *env = builder->CreateExtractValue(callee, {0}, "callee.env");
    Value *code = builder->CreateExtractValue(callee, {1}, "callee.code");
    Value *argument_env = builder->CreateExtractValue(argument, {0}, "arg.env");
    Value *argument_code = builder->CreateExtractValue(argument, {1}, "arg.code");

    return builder->CreateCall(code_type, code, {env, argument_env, argument_code}, "applied");
  }

  Value *_generate(const Expr &e) {
    return std::visit(
      [&](const auto &node) {
        using T = std::decay_t<decltype(node)>;
        if constexpr (std::is_same_v<T, Variable>) {
          return generate_variable(e, node);
        } else if constexpr (std::is_same_v<T, Abstraction>) {
          return generate_abstraction(e, node);
        } else {
          static_assert(std::is_same_v<T, Application>, "Generator must cover all variant alternatives");
          return generate_application(e, node);
        }
      },
      e->data);
  }

  void link_runtime() {
    if (runtime_emitted_)
      return;
    runtime_emitted_ = true;

    auto runtime = llvm::parseBitcodeFile(codegen::runtime_bitcode(), *context);
    if (!runtime) {
      if (!error_)
        error_ = std::format("failed to parse readback runtime bitcode: {}", llvm::toString(runtime.takeError()));
      return;
    }

    module->setDataLayout((*runtime)->getDataLayout());
    if (llvm::Linker(*module).linkInModule(std::move(*runtime))) {
      if (!error_)
        error_ = "failed to link readback runtime bitcode";
    }
  }

  llvm::GlobalVariable *name_global(
    const std::string &name, std::unordered_map<std::string, llvm::GlobalVariable *> &cache) {
    auto it = cache.find(name);
    if (it != cache.end())
      return it->second;

    auto *global = builder->CreateGlobalString(llvm::StringRef(name), "name", 0, module.get());
    cache.emplace(name, global);
    return global;
  }

  void emit_main() {
    auto *i32_type = llvm::Type::getInt32Ty(*context);
    auto *i64_type = llvm::Type::getInt64Ty(*context);

    std::unordered_map<std::string, llvm::GlobalVariable *> name_globals;

    // Collect all lambdas generated into global array
    llvm::Value *binders_ptr = llvm::ConstantPointerNull::get(ptr_type);
    if (!lambda_binders_.empty()) {
      std::vector<llvm::Constant *> entries;
      entries.reserve(lambda_binders_.size());
      for (const auto &[function, name] : lambda_binders_) {
        llvm::Constant *fields[] = {function, name_global(name, name_globals)};
        entries.push_back(llvm::ConstantStruct::get(binder_type, fields));
      }

      auto *array_type = llvm::ArrayType::get(binder_type, entries.size());
      auto *array = llvm::ConstantArray::get(array_type, entries);
      auto *global =
        new llvm::GlobalVariable(*module, array_type, true, llvm::GlobalValue::PrivateLinkage, array, "lam.binders");
      binders_ptr = global;
    }

    // Reserve free variable names
    std::vector<std::string> reserved_names(free_names_.begin(), free_names_.end());
    std::sort(reserved_names.begin(), reserved_names.end());

    llvm::Value *reserved_ptr = llvm::ConstantPointerNull::get(ptr_type);
    if (!reserved_names.empty()) {
      std::vector<llvm::Constant *> entries;
      entries.reserve(reserved_names.size());
      for (const auto &name : reserved_names)
        entries.push_back(name_global(name, name_globals));

      auto *array_type = llvm::ArrayType::get(ptr_type, entries.size());
      auto *array = llvm::ConstantArray::get(array_type, entries);
      auto *global = new llvm::GlobalVariable(
        *module, array_type, true, llvm::GlobalValue::PrivateLinkage, array, "lam.reserved.names");
      reserved_ptr = global;
    }

    FunctionCallee readback =
      module->getOrInsertFunction("lam_readback", ptr_type, ptr_type, ptr_type, i64_type, ptr_type, i64_type);
    FunctionCallee puts_fn = module->getOrInsertFunction("puts", i32_type, ptr_type);
    FunctionCallee free_fn = module->getOrInsertFunction("free", llvm::Type::getVoidTy(*context), ptr_type);

    Function *lam_main = module->getFunction("lam_main");
    auto *run_fn = Function::Create(
      FunctionType::get(ptr_type, {}, false), Function::ExternalLinkage, "lam_run_readback", module.get());
    {
      auto *entry = BasicBlock::Create(*context, "entry", run_fn);
      builder->SetInsertPoint(entry);

      Value *result = builder->CreateCall(lam_main, {}, "result");
      Value *result_slot = builder->CreateAlloca(closure_type, nullptr, "result.slot");
      builder->CreateStore(result, result_slot);

      Value *text = builder->CreateCall(readback,
        {result_slot, binders_ptr, builder->getInt64(lambda_binders_.size()), reserved_ptr,
          builder->getInt64(reserved_names.size())},
        "text");
      builder->CreateRet(text);
    }

    auto *main_fn =
      Function::Create(FunctionType::get(i32_type, {}, false), Function::ExternalLinkage, "main", module.get());
    {
      auto *entry = BasicBlock::Create(*context, "entry", main_fn);
      builder->SetInsertPoint(entry);
      Value *text = builder->CreateCall(run_fn, {}, "text");
      builder->CreateCall(puts_fn, {text});
      builder->CreateCall(free_fn, {text});
      builder->CreateRet(builder->getInt32(0));
    }
  }

  void reset_module() {
    module.reset();
    builder.reset();
    ptr_type = nullptr;
    closure_type = nullptr;
    binder_type = nullptr;
    code_type = nullptr;
    alloc_env = nullptr;
    marker = nullptr;

    context = std::make_unique<LLVMContext>();
    module = std::make_unique<Module>("lam", *context);
    builder = std::make_unique<IRBuilder<>>(*context);
    runtime_emitted_ = false;
    binder_names_.clear();
    lambda_binders_.clear();
    free_names_.clear();
    current_env = nullptr;
    env_index.clear();
    locals.clear();

    ptr_type = PointerType::getUnqual(*context);
    closure_type = StructType::get(*context, {ptr_type, ptr_type});
    binder_type = StructType::create(*context, {ptr_type, ptr_type}, "struct.lam_binder");
    auto *i64_type = llvm::Type::getInt64Ty(*context);
    code_type = FunctionType::get(closure_type, {ptr_type, ptr_type, ptr_type}, false);
    module->setTargetTriple(llvm::Triple(llvm::sys::getDefaultTargetTriple()));

    alloc_env = module->getOrInsertFunction("lam_env_alloc", ptr_type, i64_type);
    marker = module->getOrInsertFunction("lam_marker", closure_type, ptr_type, i64_type);
  }

public:
  Generator() { reset_module(); }

  void generate(const Expr &e) {
    reset_module();
    error_.reset();
    resolution = find_resolution(e);
    captures = find_captures(e, resolution);
    collect_free_names(e);

    auto *main_type = FunctionType::get(closure_type, {}, false);
    Function *main = Function::Create(main_type, Function::ExternalLinkage, "lam_main", module.get());
    builder->SetInsertPoint(BasicBlock::Create(*context, "entry", main));

    auto *result = _generate(e);

    builder->CreateRet(result);
    builder->ClearInsertionPoint();

    link_runtime();
    if (ok())
      emit_main();
    builder->ClearInsertionPoint();
  }

  bool ok() const { return !error_.has_value(); }
  const std::optional<std::string> &error() const { return error_; }

  bool verify() const { return !llvm::verifyModule(*module, &llvm::errs()) && !error_.has_value(); }

  const std::unordered_map<std::string, std::string> &binder_names() const { return binder_names_; }
  const std::unordered_set<std::string> &free_names() const { return free_names_; }

  std::string ir() const {
    std::string text;
    llvm::raw_string_ostream stream(text);
    module->print(stream, nullptr);
    stream.flush();
    return text;
  }

  void print_ir() const {
    module->print(llvm::errs(), nullptr);
    llvm::verifyModule(*module, &llvm::errs());
  }

  llvm::Module &get_module() { return *module; }
};

} // namespace lam::generator
