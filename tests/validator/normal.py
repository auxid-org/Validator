#!/usr/bin/env python3
"""Checks what ordinary compilers see: no warnings, and the same machine code as with no macros at all."""
import pathlib
import subprocess
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
from common import CLANG, EXE, INCLUDE, ROOT, SDK

SOURCES = ["tests/validator/strict/good.cpp", "tests/validator/promises/invariants.cpp", "tests/validator/lean/arith.cpp", "tests/validator/lean/loops.cpp", "examples/arena/arena.cpp",
           "examples/isqrt/isqrt.cpp"]
EMPTY = "#pragma once\n" + "".join(
    f"#define {m}\n" for m in ["AU_PROFILE(...)", "AU_LIFETIME(a)", "AU_IN(a)", "AU_TRUSTED(r)", "AU_REQUIRES(...)",
                               "AU_ENSURES(...)", "AU_INVARIANT(...)", "AU_ASSERT(...)", "AU_PROVEN"])
RUNTIME = """#include <auxid/validator.hpp>
auto f(int x) -> int { AU_REQUIRES(x > 0); const int y = x; AU_ASSERT(y < 2); return x; }
auto main(int argc, char **) -> int { return f(argc - 1) - 1; }
"""
bad = False


def clang(*args):
    return subprocess.run([CLANG, *SDK, "-std=c++20", "-fno-exceptions", *args], capture_output=True, text=True)


def report(name, ok, detail=""):
    global bad
    bad |= not ok
    print(("ok: " if ok else "FAIL: ") + name + ("" if ok else "\n" + detail))


# Auxid ships a copy, so that its users have the macros too.
copy = ROOT / "libauxid/include/auxid/validator.hpp"
if copy.exists():
    # As text, because Git can give a submodule other line ends on Windows.
    report("the copy in Auxid is the same", copy.read_text() == (ROOT / "include/auxid/validator.hpp").read_text(),
           "copy include/auxid/validator.hpp to Auxid, and update libauxid")

with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    tmp = pathlib.Path(tmp)
    (tmp / "auxid").mkdir()
    (tmp / "auxid/validator.hpp").write_text(EMPTY)
    for source in SOURCES:
        path = ROOT / source
        with_macros = clang("-O2", "-S", "-o", "-", "-Wall", "-Wextra", "-Wpedantic", "-Wextra-semi", "-Wno-self-move",
                            "-Wno-implicit-fallthrough", INCLUDE, path)
        without = clang("-O2", "-S", "-o", "-", "-w", f"-I{tmp}", path)
        report(f"{source}: no warnings", with_macros.returncode == 0 and not with_macros.stderr, with_macros.stderr)
        report(f"{source}: same machine code", without.returncode == 0 and with_macros.stdout == without.stdout,
               without.stderr or "the assembly differs")

    (tmp / "run.cpp").write_text(RUNTIME)
    built = clang("-DRIGID_RUNTIME_VALIDATION", INCLUDE, "-o", tmp / f"run{EXE}", tmp / "run.cpp")
    report("runtime validation builds", built.returncode == 0, built.stderr)
    report("a true AU_REQUIRES passes", subprocess.run([tmp / f"run{EXE}", "x"]).returncode == 0)
    failed = subprocess.run([tmp / f"run{EXE}"], capture_output=True, text=True)
    twice = subprocess.run([tmp / f"run{EXE}", "x", "y"], capture_output=True, text=True)
    report("a false AU_ASSERT panics", twice.returncode != 0 and "AU_ASSERT failed: y < 2" in twice.stderr, twice.stderr)
    report("a false AU_REQUIRES panics", failed.returncode != 0 and "AU_REQUIRES failed: x > 0" in failed.stderr, failed.stderr)
sys.exit(bad)
