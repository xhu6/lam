# Lam

An untyped lambda calculus interpreter.

Requirements:
- [Mise](https://mise.jdx.dev), which installs CMake >= 4.5 and Ninja
- Clang/Clang++ with C++23 standard modules support
- LLVM development files (>= 22), with the CMake package or `llvm-config` available

> Requires at least CMake 4.5 due to C++23 std modules. This is already handled by mise
>
> If LLVM is not in a standard location, pass `-DLLVM_DIR=<prefix>/lib/cmake/llvm`
> or `-DLLVM_CONFIG_EXECUTABLE=<path/to/llvm-config>` to CMake.

Usage:
```bash
mise run build
./build/lam -c "(lam x. x x) (lam x. x)"

# Compile or execute through the LLVM backend.
./build/lam compile -c "(lam x. x)"
./build/lam --jit -c "(lam x. x) (lam y. y)"
```

## Syntax
```
<expression> ::= <abstraction> | <application>

<abstraction> ::= "lam" <variable> "." <expression>

<application> ::= <atom> { <atom> } (* left-assoc *)

<atom> ::= <variable>
         | "(" <expression> ")"

<variable> ::= <identifier>
```

## Evaluation

```
    ? e1 ~> e1'
    e1 e2 ~> e1' e2

    ? e ~> e'
    lam x. e ~> lam x. e'

    (lam x. e) e2 ~> e[e2/x]
```
