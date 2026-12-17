# Benchmarks

## `normalise.lam`

Computes `isZero (2 ^ 30)` using Church numerals and Church booleans.

```bash
./build/lam --jit benchmarks/normalise.lam
```

The LLVM backend normalises the full Church numeral, performing `2 ^ 30`
(about 1.07 billion) applications before producing the small normal form:

```lambda
lam t. lam f. f
```

`normalise-large.lam` is the same benchmark with exponent `32` (about 4.29
billion applications), for roughly four times the runtime.

To adjust the runtime, change the repeated `f` applications in the final
Church numeral (the exponent) or the `(f (f x))` numeral (the base). The
program has no free variables. Targeted optimizations are enabled by default;
`--no-opt` disables them.

To time a native executable without JIT compilation overhead:

```bash
./build/lam compile --no-opt benchmarks/normalise.lam -o /tmp/normalise.ll
clang /tmp/normalise.ll -o /tmp/normalise
/tmp/normalise
```

## Optimisation notes

On the development machine, `-O2` and `-O3` were both slower than `--no-opt`
on these benchmarks. Compile time was negligible (about 0.02 seconds), and
the difference persisted in native executables. Disassembly showed that the
hot closure function was lowered with a tail-call jump under `-O2`/`-O3`;
replacing the `tail call` markers with regular calls and aligning functions
recovered most of the difference. This appears to be code generation and
layout sensitivity rather than an issue with the benchmark or optimisation
overhead.

The optimiser currently has no passes enabled, so it is a no-op. The hot loop
in these benchmarks does not allocate arena environments.
