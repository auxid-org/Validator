#!/usr/bin/env python3
"""Checks that Strict refuses arithmetic that C++ leaves undefined, unless the program is built to stop at it.

Every program that is accepted with the flags is also run, and has to stop.

usage: arithmetic.py <auxid-validator>
"""
import pathlib
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
from common import CLANG, EXE, HARDENED, INCLUDE, MAC, PROBES, SDK, WINDOWS, stopped

TOOL = sys.argv[1]
START = "#include <auxid/validator.hpp>\nAU_PROFILE(strict);\n"
# For Windows, Clang lets signed numbers wrap around unless it is told not to, so there is nothing to refuse.
BASE = ["-std=c++20", "-fno-exceptions", INCLUDE, "-fno-finite-loops", *PROBES, *HARDENED, *(["-fno-wrapv"] if WINDOWS else [])]
OVER, DIV, SHIFT, CONVERT, INDEX = KINDS = ["signed-integer-overflow", "integer-divide-by-zero", "shift-exponent", "float-cast-overflow",
                                                "array-bounds"]
MIN, MAX = "(-2147483647 - 1)", "2147483647"


def stop(*kinds):
    return [f"-fsanitize={','.join(kinds)}", f"-fsanitize-trap={','.join(kinds)}"]


# What is needed, a function, and arguments that make it go wrong.
WRONG = [
    ({OVER}, "auto f(int a, int b) -> int { return a + b; }", f"{MAX}, 1"),
    ({OVER}, "auto f(int a, int b) -> int { return a - b; }", f"{MIN}, 1"),
    ({OVER}, "auto f(int a, int b) -> int { return a * b; }", f"{MAX}, 2"),
    ({OVER}, "auto f(int a, int b) -> int { a += b; return a; }", f"{MAX}, 1"),
    ({OVER}, "auto f(int a, int) -> int { return -a; }", f"{MIN}, 0"),
    ({OVER}, "auto f(int a, int) -> int { return ++a; }", f"{MAX}, 0"),
    ({OVER}, "auto f(int a, int) -> int { a--; return a; }", f"{MIN}, 0"),
    ({OVER}, "auto f(unsigned short a, unsigned short b) -> int { return a * b; }", "65535, 65535"),
    ({OVER, DIV}, "auto f(int a, int b) -> int { return a / b; }", "1, 0"),
    ({OVER, DIV}, "auto f(int a, int b) -> int { return a % b; }", f"{MIN}, -1"),
    ({OVER, DIV}, "auto f(int a, int b) -> int { a /= b; return a; }", f"{MIN}, -1"),
    ({OVER}, "auto f(int a, int) -> int { return a / -1; }", f"{MIN}, 0"),
    ({DIV}, "auto f(unsigned a, unsigned b) -> unsigned { return a / b; }", "1, 0"),
    ({SHIFT}, "auto f(int a, int b) -> int { return a << b; }", "1, 32"),
    ({SHIFT}, "auto f(unsigned a, int b) -> unsigned { return a >> b; }", "1, -1"),
    ({SHIFT}, "auto f(unsigned a, int b) -> unsigned { a <<= b; return a; }", "1, 99"),
    ({SHIFT}, "auto f(unsigned a, int) -> unsigned { const int n = 32; return a << n; }", "1, 0"),
    ({CONVERT}, "auto f(double a, int) -> int { return static_cast<int>(a); }", "1e300, 0"),
    ({CONVERT}, "auto f(double a, int) -> int { int n = 1; n = static_cast<int>(a); return n; }", "1e300, 0"),
    ({CONVERT}, "auto f(double a, int n) -> int { n = static_cast<int>(n * a); return n; }", "1e300, 5"),
    ({SHIFT}, "#include <cstddef>\nauto f(std::byte a, int b) -> std::byte { return a << b; }", "std::byte{1}, 77"),
    ({INDEX}, "auto f(int a, int) -> int { const int t[4] = {1, 2, 3, 4}; return t[a]; }", "4, 0"),
    ({INDEX}, "auto f(int a, int) -> int { const int t[4] = {1, 2, 3, 4}; return t[a]; }", "-1, 0"),
    ({INDEX}, "auto f(unsigned long a, int) -> int { const int t[1] = {1}; return t[a]; }", "1, 0"),
    ({INDEX}, "auto f(int a, int b) -> int { const int t[2][3] = {}; return t[a][b]; }", "0, 3"),
    ({INDEX}, "auto f(int a, int b) -> int { const int t[2][3] = {}; return t[a][b]; }", "2, 0"),
    ({INDEX}, "auto f(int a, int b) -> int { int t[2] = {}; t[a] = b; return t[0]; }", "2, 1"),
    ({OVER}, "#include <cstdlib>\nauto f(int a, int) -> int { return std::abs(a); }", f"{MIN}, 0"),
    ({OVER, DIV}, "#include <chrono>\nauto f(std::chrono::seconds a, int b) -> std::chrono::seconds { return a / b; }",
     "std::chrono::seconds(1), 0"),
    ({OVER}, "template<typename T> auto g(T a) -> T { return a + a; }\nauto f(int a, int) -> int { return g(a); }", f"{MAX}, 0"),
    ({OVER}, "struct S { int y; explicit S(int x) : y(x + 1) {} };\nauto f(int a, int) -> int { const S s(a); return s.y; }", f"{MAX}, 0"),
    ({OVER}, "auto f(int a, int) -> int { const auto g = [](int x) -> int { return x * 2; }; return g(a); }", f"{MAX}, 0"),
]
FINE = [
    "auto f(unsigned a, unsigned b) -> unsigned { return a * b + 1U - b; }",
    "auto f(short a) -> short { ++a; return a; }",
    "auto f(int a, unsigned b) -> unsigned { return static_cast<unsigned>(a / 7 >= 1) + b % 16U + (b >> 31); }",
    "constexpr int K = 3 * 1000;\nauto f() -> int { return K; }",
    "auto f(double a, double b) -> double { return a / b; }",
    "auto f(int a) -> double { return static_cast<double>(a) * 0.5; }",
    "#include <vector>\nauto f(const std::vector<int> &v) -> std::size_t { return v.size() + v.capacity(); }",
]
ONE = WRONG[0][1]
HALF = WRONG[8][1]
FLOAT = FINE[4]
# What, source, flags, and whether it is refused.
BUILDS = [
    ("the group", ONE, ["-fsanitize=undefined", "-fsanitize-trap=undefined"], False),
    ("goes on after a report", ONE, [f"-fsanitize={OVER}"], True),
    ("stops after a report", ONE, [f"-fsanitize={OVER}", "-fno-sanitize-recover=all"], False),
    ("turned off again", ONE, [*stop(OVER), f"-fno-sanitize={OVER}"], True),
    ("not where it runs often", ONE, [*stop(OVER), f"-fsanitize-skip-hot-cutoff={OVER}=0.5"], True),
    ("a list of exceptions", ONE, [*stop(OVER), "-fsanitize-ignorelist=IGNORE"], True),
    ("wrapping is defined", ONE, ["-fwrapv"], False),
    ("wrapping does not help a division", HALF, ["-fwrapv", *stop(DIV)], True),
    ("-ffast-math", FLOAT, ["-ffast-math"], True),
    ("-ffinite-math-only", FLOAT, ["-ffinite-math-only"], True),
]


# Whether the program needs -fno-finite-loops. Without it, an endless loop may be removed, with the code after it.
LOOPS = [
    ("while", "auto f(unsigned x) -> int { while (true) { x += x; } }", True),
    ("do", "auto f(unsigned x) -> unsigned { do { x += 2; } while (x != 1); return x; }", True),
    ("for", "auto f(unsigned x) -> unsigned { for (; x != 1; x += 2) {} return x; }", True),
    ("in a lambda", "auto f(unsigned x) -> unsigned { return [](unsigned y) -> unsigned { while (y != 1) y += 2; return y; }(x); }", True),
    ("recursion", "auto f(unsigned x) -> unsigned { return x == 1 ? 1 : f(x + 2); }", True),
    ("two functions", "auto g(unsigned x) -> unsigned;\nauto f(unsigned x) -> unsigned { return x == 1 ? 1 : g(x + 2); }\n"
                      "auto g(unsigned x) -> unsigned { return f(x); }", True),
    ("a range", "auto f() -> unsigned { constexpr unsigned a[] = {1, 2}; unsigned n = 0; for (const unsigned x : a) n += x; return n; }", False),
    ("an earlier function", "auto g(unsigned x) -> unsigned { return x + 1; }\nauto f(unsigned x) -> unsigned { return g(x); }", False),
]

# What is added to the limit for frames on macOS, and whether that is refused. It has to be an error for the compiler.
ERROR = "-Werror=frame-larger-than"
FRAMES = [
    ("twice", [ERROR], False),
    ("no warnings, but errors by name", ["-w"], False),
    ("a larger limit", ["-Wframe-larger-than=99999"], True),
    ("only a warning", ["-Wno-error=frame-larger-than"], True),
    ("turned off", ["-Wno-frame-larger-than"], True),
    ("all are turned off", ["-Wno-everything"], True),
    ("errors in general", ["-Wno-frame-larger-than", "-Wframe-larger-than", "-Wframe-larger-than=16384", "-Werror"], False),
    ("errors in general, but no warnings", ["-Wno-everything", "-Weverything", "-Werror", "-w"], True),
] if MAC else []


def frame(case):
    what, flags, refused = case
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as t:
        done, _ = check(pathlib.Path(t), "auto f(int a) -> int { return a; }", flags)
    return "" if done.stdout.count("[stack-probes]") == done.returncode == int(refused) else f"{what}: {done.stdout}{done.stderr}"


def loop(case):
    what, source, refused = case
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as t:
        d = pathlib.Path(t)
        with_flag, _ = check(d, source, [])
        without, _ = check(d, source, ["-ffinite-loops"])
    if with_flag.returncode or without.returncode != int(refused) or without.stdout.count("[finite-loops]") != int(refused):
        return f"{what}: {with_flag.stdout}{without.stdout}{without.stderr}"
    return ""


def check(d, source, flags):
    (d / "a.cpp").write_text(START + source + "\n")
    (d / "ignore").write_text("src:*\n")
    flags = [f.replace("IGNORE", str(d / "ignore")) for f in flags]
    done = subprocess.run([TOOL, "check", "--compliance=off", d / "a.cpp", "--", *BASE, *flags], capture_output=True, text=True)
    return done, done.stdout.count("[unchecked-arithmetic]")


def wrong(case):
    needs, source, args = case
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as t:
        d = pathlib.Path(t)
        done, count = check(d, source, [])
        named = re.search(r"Add -fsanitize=(\S+)", done.stdout)
        if done.returncode != 1 or count != 1 or set(named[1].split(",")) != needs:
            return f"{source}: without flags: {done.stdout}{done.stderr}"
        done, count = check(d, source, stop(*needs))
        if done.returncode != 0:
            return f"{source}: with flags: {done.stdout}{done.stderr}"
        for level in ("-O0", "-O2"):
            program = f"{START}{source}\nauto main() -> int {{ volatile auto keep = sizeof(f({args})); (void)keep; " \
                      f"[[maybe_unused]] volatile bool same = f({args}) == f({args}); return 0; }}\n"
            (d / "b.cpp").write_text(program)
            built = subprocess.run([CLANG, *SDK, *BASE, "-w", level, *stop(*needs), d / "b.cpp", "-o", d / f"b{EXE}"], capture_output=True, text=True)
            if built.returncode:
                return f"{source}: {built.stderr}"
            if not stopped(subprocess.run([d / f"b{EXE}"], capture_output=True).returncode):
                return f"{source}: the program went on at {level}"
    return ""


def fine(source):
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as t:
        done, count = check(pathlib.Path(t), source, [])
    return f"{source}: {done.stdout}{done.stderr}" if done.returncode or count else ""


def build(case):
    what, source, flags, refused = case
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as t:
        done, count = check(pathlib.Path(t), source, flags)
    return "" if (done.returncode, count) == (int(refused), int(refused)) else f"{what}: {done.stdout}{done.stderr}"


with ThreadPoolExecutor(8) as pool:
    failed = [f for f in [*pool.map(wrong, WRONG), *pool.map(fine, FINE), *pool.map(build, BUILDS), *pool.map(loop, LOOPS), *pool.map(frame, FRAMES)] if f]
print(f"{len(WRONG) + len(FINE) + len(BUILDS) + len(LOOPS) + len(FRAMES)} programs, {len(failed)} problems")
print("\n".join(failed))
sys.exit(bool(failed))
