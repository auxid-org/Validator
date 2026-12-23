#!/usr/bin/env python3
"""Checks what ordinary compilers see: no warnings, and the same machine code as with no macros at all."""
import os
import pathlib
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
CLANG = os.environ.get("AUXID_CLANG", "/opt/homebrew/opt/llvm/bin/clang++")
SOURCES = ["tests/strict/good.cpp", "tests/lean/arith.cpp", "tests/lean/loops.cpp", "examples/arena/arena.cpp",
           "examples/isqrt/isqrt.cpp"]
EMPTY = "#pragma once\n" + "".join(
    f"#define {m}\n" for m in ["AU_PROFILE(...)", "AU_LIFETIME(a)", "AU_IN(a)", "AU_TRUSTED(r)", "AU_REQUIRES(...)",
                               "AU_ENSURES(...)", "AU_PROVEN"])
RUNTIME = """#include <auxid/validator.hpp>
auto f(int x) -> int { AU_REQUIRES(x > 0); return x; }
auto main(int argc, char **) -> int { return f(argc - 1) - 1; }
"""
SDK = (["-isysroot", subprocess.check_output(["xcrun", "--show-sdk-path"], text=True).strip()]
       if sys.platform == "darwin" else [])
bad = False


def clang(*args):
    return subprocess.run([CLANG, *SDK, "-std=c++20", "-fno-exceptions", *args], capture_output=True, text=True)


def report(name, ok, detail=""):
    global bad
    bad |= not ok
    print(("ok: " if ok else "FAIL: ") + name + ("" if ok else "\n" + detail))


with tempfile.TemporaryDirectory() as tmp:
    tmp = pathlib.Path(tmp)
    (tmp / "auxid").mkdir()
    (tmp / "auxid/validator.hpp").write_text(EMPTY)
    for source in SOURCES:
        path = ROOT / source
        with_macros = clang("-O2", "-S", "-o", "-", "-Wall", "-Wextra", "-Wpedantic", "-Wextra-semi", "-Wno-self-move",
                            "-Wno-implicit-fallthrough", f"-I{ROOT}/include", path)
        without = clang("-O2", "-S", "-o", "-", "-w", f"-I{tmp}", path)
        report(f"{source}: no warnings", with_macros.returncode == 0 and not with_macros.stderr, with_macros.stderr)
        report(f"{source}: same machine code", without.returncode == 0 and with_macros.stdout == without.stdout,
               without.stderr or "the assembly differs")

    (tmp / "run.cpp").write_text(RUNTIME)
    built = clang("-DRIGID_RUNTIME_VALIDATION", f"-I{ROOT}/include", "-o", tmp / "run", tmp / "run.cpp")
    report("runtime validation builds", built.returncode == 0, built.stderr)
    report("a true AU_REQUIRES passes", subprocess.run([tmp / "run", "x"]).returncode == 0)
    failed = subprocess.run([tmp / "run"], capture_output=True, text=True)
    report("a false AU_REQUIRES panics", failed.returncode != 0 and "AU_REQUIRES failed: x > 0" in failed.stderr, failed.stderr)
sys.exit(bad)
