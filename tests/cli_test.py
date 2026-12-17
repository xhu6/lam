#!/usr/bin/env python3
import pathlib
import subprocess
import sys
import tempfile


USAGE = """Usage: lam [options] [file...]

Evaluate lambda calculus expressions.

Options:
  -c, --code <expr>  Evaluate <expr> from the command line
  -a, --ast          Print the parsed syntax tree before evaluating
  -d, --debruijn     Print the parsed expression using De Bruijn indices before evaluating
  --jit              Execute using the LLVM JIT backend instead of the interpreter
  --no-opt           Disable LLVM optimizations for the JIT backend
  -h, --help         Print this help and exit

With no code or files, lam starts an interactive REPL.
In the REPL, use :help for help and :quit to exit.
"""

REPL_BANNER = "lam REPL. Type :help for help, :quit to exit.\n"

REPL_HELP = (
    "  <expression>  evaluate an expression\n"
    "  :help, :h     show this help\n"
    "  :quit, :q     exit\n"
)

COMPILE_USAGE = """Usage: lam compile [options] [file...]

Compile lambda calculus expressions to LLVM IR.

Options:
  -c, --code <expr>    Compile <expr> from the command line
  -o, --output <file>  Write output to <file> (default: stdout)
  --no-opt             Disable LLVM optimizations
  -h, --help           Print this help and exit

With no code or files, lam compile reads from standard input.
"""


def run(lam, args, *, cwd=None, stdin=None):
    return subprocess.run(
        [lam, *args],
        input=stdin,
        text=True,
        capture_output=True,
        cwd=cwd,
        timeout=10,
    )


def check(actual, expected, context):
    if actual != expected:
        raise AssertionError(f"{context}:\n  expected: {expected!r}\n  actual:   {actual!r}")


def check_cli(lam, args, *, returncode=0, stdout="", stderr="", cwd=None, stdin=None):
    result = run(lam, args, cwd=cwd, stdin=stdin)
    context = f"lam {' '.join(args)}"
    check(result.returncode, returncode, f"{context} exit code")
    check(result.stdout, stdout, f"{context} stdout")
    check(result.stderr, stderr, f"{context} stderr")


def test_cli(lam):
    check_cli(lam, ["--help"], stdout=USAGE)
    check_cli(lam, ["-h"], stdout=USAGE)

    check_cli(
        lam,
        ["-c"],
        returncode=2,
        stderr="lam: option '-c' requires an argument\nTry 'lam --help' for more information.\n",
    )
    check_cli(
        lam,
        ["--unknown"],
        returncode=2,
        stderr="lam: unknown option '--unknown'\nTry 'lam --help' for more information.\n",
    )

    check_cli(
        lam,
        ["-c", "(lam x. x) (lam y. y)"],
        stdout="lam y. y\n\n",
    )
    check_cli(
        lam,
        ["--code", "x", "-c", "lam y. y"],
        stdout="x\n\nlam y. y\n\n",
    )

    check_cli(
        lam,
        ["-d", "-c", "lam x. lam y. x"],
        stdout="lam. lam. 1\n\nlam x. lam y. x\n\n",
    )
    check_cli(
        lam,
        ["-a", "-c", "f a"],
        stdout="App\n|- Var ? (f)\n`- Var ? (a)\n\nf a\n\n",
    )

    parse_error = (
        "<code>:1:1: error: expected an expression, found unexpected character '@'\n"
        "@\n"
        "^\n"
    )
    check_cli(lam, ["-c", "@"], returncode=1, stderr=parse_error)
    check_cli(
        lam,
        ["-c", "x", "-c", "@", "-c", "y"],
        returncode=1,
        stdout="x\n\ny\n\n",
        stderr=parse_error,
    )

    with tempfile.TemporaryDirectory() as directory:
        cwd = pathlib.Path(directory)

        (cwd / "program.lam").write_text("lam x. x\n", encoding="utf-8")
        check_cli(lam, ["program.lam"], cwd=cwd, stdout="lam x. x\n\n")

        (cwd / "bad.lam").write_text("lam x. x\n)\n", encoding="utf-8")
        check_cli(
            lam,
            ["bad.lam"],
            cwd=cwd,
            returncode=1,
            stderr="bad.lam:2:1: error: unexpected trailing input, found ')'\n)\n^\n",
        )

        (cwd / "tab.lam").write_text("lam x. x\n\t )", encoding="utf-8")
        check_cli(
            lam,
            ["tab.lam"],
            cwd=cwd,
            returncode=1,
            stderr="tab.lam:2:3: error: unexpected trailing input, found ')'\n\t )\n\t ^\n",
        )

        check_cli(
            lam,
            ["missing.lam"],
            cwd=cwd,
            returncode=1,
            stderr="lam: cannot read 'missing.lam'\n",
        )

        (cwd / "-weird.lam").write_text("x", encoding="utf-8")
        check_cli(lam, ["--", "-weird.lam"], cwd=cwd, stdout="x\n\n")


def test_repl(lam):
    check_cli(
        lam,
        [],
        stdin=":help\n:quit\n",
        stdout=REPL_BANNER + "> " + REPL_HELP + "> ",
    )

    check_cli(
        lam,
        [],
        stdin="x\n:unknown\n\nlam . x\n:q\n",
        stdout=REPL_BANNER + "> x\n\n" + "> " * 4,
        stderr=(
            "unknown command ':unknown'\n"
            "<stdin>:4:5: error: expected a parameter name after 'lam', found '.'\n"
            "lam . x\n"
            "    ^\n"
        ),
    )

    check_cli(
        lam,
        [],
        stdin="x\n",
        stdout=REPL_BANNER + "> x\n\n> \n",
    )


def test_compile_run(lam):
    check_cli(lam, ["compile", "--help"], stdout=COMPILE_USAGE)
    check_cli(lam, ["compile", "-h"], stdout=COMPILE_USAGE)

    check_cli(
        lam,
        ["compile", "-c"],
        returncode=2,
        stderr="lam compile: option '-c' requires an argument\nTry 'lam compile --help' for more information.\n",
    )
    check_cli(
        lam,
        ["compile", "--unknown"],
        returncode=2,
        stderr="lam compile: unknown option '--unknown'\nTry 'lam compile --help' for more information.\n",
    )
    check_cli(
        lam,
        ["compile", "-r"],
        returncode=2,
        stderr="lam compile: unknown option '-r'\nTry 'lam compile --help' for more information.\n",
    )
    check_cli(
        lam,
        ["compile", "-o"],
        returncode=2,
        stderr="lam compile: option '-o' requires an argument\nTry 'lam compile --help' for more information.\n",
    )

    result = run(lam, ["compile", "-c", "(lam x. x) (lam y. y)"])
    check(result.returncode, 0, "lam compile -c exit code")
    check("@main()" in result.stdout, True, "compiled IR should define main")
    check("lam_readback" in result.stdout, True, "compiled IR should include the readback runtime")
    check(result.stderr, "", "lam compile -c stderr")

    check("define { ptr, ptr } @lam_main() {" in result.stdout, True, "default IR should be unoptimized")

    unoptimized = run(lam, ["compile", "--no-opt", "-c", "(lam x. x) (lam y. y)"])
    check(unoptimized.returncode, 0, "lam compile --no-opt exit code")
    check(unoptimized.stdout == result.stdout, True, "--no-opt should match default IR")
    check(unoptimized.stderr, "", "lam compile --no-opt stderr")

    check_cli(lam, ["--jit", "-c", "(lam x. x) (lam y. y)"], stdout="lam y. y\n\n")
    check_cli(lam, ["--jit", "--no-opt", "-c", "(lam x. x) (lam y. y)"], stdout="lam y. y\n\n")
    check_cli(lam, ["--jit", "-c", "x (lam x. x)"], stdout="x (lam x_1. x_1)\n\n")
    check_cli(lam, ["--jit", "-c", "(lam x. lam y. x) y"], stdout="lam y_1. y\n\n")
    check_cli(lam, ["--jit", "-c", "f (g x)"], stdout="f (g x)\n\n")
    check_cli(lam, ["--jit", "--code", "x", "-c", "lam y. y"], stdout="x\n\nlam y. y\n\n")
    check_cli(lam, ["--jit"], stdin="x\n:quit\n", stdout=REPL_BANNER + "> x\n\n> ")

    parse_error = (
        "<code>:1:1: error: expected an expression, found unexpected character '@'\n"
        "@\n"
        "^\n"
    )
    check_cli(lam, ["--jit", "-c", "@"], returncode=1, stderr=parse_error)
    check_cli(
        lam,
        ["--jit", "-c", "x", "-c", "@", "-c", "y"],
        returncode=1,
        stdout="x\n\ny\n\n",
        stderr=parse_error,
    )
    check_cli(
        lam,
        ["compile"],
        stdin="@",
        returncode=1,
        stderr=(
            "<stdin>:1:1: error: expected an expression, found unexpected character '@'\n"
            "@\n"
            "^\n"
        ),
    )

    result = run(lam, ["compile", "-c", "x", "-c", "@", "-c", "y"])
    check(result.returncode, 1, "lam compile partial failure exit code")
    check(result.stdout.count("; ModuleID = 'lam'"), 2, "successful inputs should still be emitted")
    check(result.stderr, parse_error, "lam compile partial failure stderr")

    result = run(lam, ["compile"], stdin="lam x. x\n")
    check(result.returncode, 0, "lam compile stdin exit code")
    check("@main()" in result.stdout, True, "stdin should compile to IR")
    check(result.stderr, "", "lam compile stdin stderr")

    result = run(lam, ["compile", "--no-opt"], stdin="lam x. x\n")
    check(result.returncode, 0, "lam compile --no-opt stdin exit code")
    check("define { ptr, ptr } @lam_main() {" in result.stdout, True, "no-opt stdin IR should be unoptimized")
    check(result.stderr, "", "lam compile --no-opt stdin stderr")

    with tempfile.TemporaryDirectory() as directory:
        cwd = pathlib.Path(directory)

        (cwd / "program.lam").write_text("lam x. x\n", encoding="utf-8")
        check_cli(lam, ["--jit", "program.lam"], cwd=cwd, stdout="lam x. x\n\n")
        check_cli(
            lam,
            ["--jit", "missing.lam"],
            cwd=cwd,
            returncode=1,
            stderr="lam: cannot read 'missing.lam'\n",
        )

        output_path = cwd / "program.ll"
        result = run(lam, ["compile", "-o", "program.ll", "program.lam"], cwd=cwd)
        check(result.returncode, 0, "lam compile -o exit code")
        check(result.stdout, "", "lam compile -o stdout")
        check(result.stderr, "", "lam compile -o stderr")
        ir = output_path.read_text(encoding="utf-8")
        check("@main()" in ir, True, "output file should contain compiled IR")

        (cwd / "bad.lam").write_text("lam x. x\n)\n", encoding="utf-8")
        check_cli(
            lam,
            ["--jit", "bad.lam"],
            cwd=cwd,
            returncode=1,
            stderr="bad.lam:2:1: error: unexpected trailing input, found ')'\n)\n^\n",
        )

        (cwd / "-weird.lam").write_text("x", encoding="utf-8")
        check_cli(lam, ["--jit", "--", "-weird.lam"], cwd=cwd, stdout="x\n\n")


def main():
    if len(sys.argv) != 2:
        print(f"usage: {sys.argv[0]} <path-to-lam>", file=sys.stderr)
        return 2

    lam = sys.argv[1]
    test_cli(lam)
    test_repl(lam)
    test_compile_run(lam)
    print("CLI tests passed")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except AssertionError as error:
        print(f"FAIL: {error}", file=sys.stderr)
        sys.exit(1)
