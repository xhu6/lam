# Lam

An untyped lambda calculus interpreter and compiler.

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

# Targeted optimizations are enabled by default; --no-opt disables them.
./build/lam compile --no-opt -c "(lam x. x)"
./build/lam --jit --no-opt -c "(lam x. x) (lam y. y)"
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

### Krivine (interpreter)

WHNF
```
    e1 ~> e1'
    ---------------
    e1 e2 ~> e1' e2

    ------------------------
    (lam x. e) e2 ~> e[e2/x]
```

### LLVM

Call-by-value normalisation by evaluation
```
    v ::= Closure(x, e, env)
        | Neutral(n)

    n ::= Var(x)
        | App(n, v)


    env[x] = v
    -------------
    env |- x => v

    x not in dom(env)
    ---------------------------
    env |- x => Neutral(Var(x))

    -------------------------------------
    env |- lam x. e => Closure(x, e, env)

    env |- e1 => Closure(x, e, env')
    env |- e2 => v2
    env'[x -> v2] |- e => v
    --------------------------------
    env |- e1 e2 => v

    env |- e1 => Neutral(n)
    env |- e2 => v
    ----------------------------------
    env |- e1 e2 => Neutral(App(n, v))


    {} |- e => v
    ----------------------------------
    normalise(e) = readback_{FV(e)}(v)

    readback_X(Neutral(n)) = readback_neutral_X(n)

    readback_neutral_X(Var(x))    = x
    readback_neutral_X(App(n, v)) = readback_neutral_X(n) readback_X(v)

    x' not in X
    env[x -> Neutral(Var(x'))] |- e => v
    ---------------------------------------------------------------
    readback_X(Closure(x, e, env)) = lam x'. readback_{X U {x'}}(v)
```
