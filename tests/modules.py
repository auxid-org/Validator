#!/usr/bin/env python3
"""Checks that lifetimes are read from imported modules, and that a module built without them is an error."""
import json
import os
import pathlib
import subprocess
import sys
import tempfile

from common import CHECKED, CLANG, HARDENED, INCLUDE, ROOT, SDK

TOOL = pathlib.Path(sys.argv[1])
FLAGS = ["-std=c++20", "-fno-exceptions", *HARDENED, *CHECKED, INCLUDE, *SDK]
bad = False


def reports(define, late=0):
    with tempfile.TemporaryDirectory() as tmp:
        module = pathlib.Path(tmp) / "shapes.pcm"
        subprocess.run([CLANG, *FLAGS, *define, "--precompile", "-o", module, "-x", "c++-module", ROOT / "tests/modules/shapes.ixx"], check=True)
        os.utime(module, (module.stat().st_atime, (ROOT / "tests/modules/shapes.ixx").stat().st_mtime + 10 - late))
        done = subprocess.run([TOOL, "check", "--compliance=off", "--json", ROOT / "tests/modules/use.cpp", "--", *FLAGS,
                               f"-fmodule-file=shapes={module}"], capture_output=True, text=True)
        if done.returncode not in (0, 1):
            return done.stderr
        return sorted((d["rule"], d["line"]) for d in json.loads(done.stdout)["diagnostics"])


line = next(n for n, text in enumerate((ROOT / "tests/modules/use.cpp").read_text().splitlines(), 1) if "expect:" in text)
for name, found, ok in [
    ("lifetimes come from the module", with_macro := reports(["-D__auxid_validator__"]), with_macro == [("dangling-borrow", line)]),
    ("a module without them is an error", without := reports([]), any(r[0] == "module" for r in without)),
    ("a module that is older than its source is an error", old := reports(["-D__auxid_validator__"], 20),
     any(r[0] == "module" for r in old)),
]:
    bad |= not ok
    print(("ok: " if ok else "FAIL: ") + name + ("" if ok else f"\n{found}"))
sys.exit(bad)
