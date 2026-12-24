#!/usr/bin/env python3
"""Checks that lifetimes are read from imported modules, and that the validator compiles the modules of a project itself if those
of the build are missing or of no use."""
import json
import os
import pathlib
import subprocess
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
from common import CHECKED, CLANG, HARDENED, INCLUDE, ROOT, SDK

TOOL = pathlib.Path(sys.argv[1])
FLAGS = ["-std=c++20", "-fno-exceptions", *HARDENED, *CHECKED, INCLUDE, *SDK]
bad = False


# `reduced`: as a build compiles them, without the bodies of functions that are not inline.
def reports(define, late=0, reduced=False):
    with tempfile.TemporaryDirectory() as tmp:
        module = pathlib.Path(tmp) / "shapes.pcm"
        how = ["-c", f"-fmodule-output={module}", "-o", pathlib.Path(tmp) / "shapes.o"] if reduced else ["--precompile", "-o", module]
        subprocess.run([CLANG, *FLAGS, *define, *how, "-x", "c++-module", ROOT / "tests/validator/modules/shapes.ixx"], check=True)
        os.utime(module, (module.stat().st_atime, (ROOT / "tests/validator/modules/shapes.ixx").stat().st_mtime + 10 - late))
        done = subprocess.run([TOOL, "check", "--compliance=off", "--json", ROOT / "tests/validator/modules/use.cpp", "--", *FLAGS,
                               f"-fmodule-file=shapes={module}"], capture_output=True, text=True)
        if done.returncode not in (0, 1):
            return done.stderr
        return sorted((d["rule"], d["line"]) for d in json.loads(done.stdout)["diagnostics"])


line = next(n for n, text in enumerate((ROOT / "tests/validator/modules/use.cpp").read_text().splitlines(), 1) if "expect:" in text)
for name, found, ok in [
    ("lifetimes come from the module", with_macro := reports(["-D__auxid_validator__"]), with_macro == [("dangling-borrow", line)]),
    ("the module files of a build are enough", built := reports(["-D__auxid_validator__"], reduced=True), built == [("dangling-borrow", line)]),
    ("a module without them is an error", without := reports([]), any(r[0] == "module" for r in without)),
    ("a module that is older than its source is an error", old := reports(["-D__auxid_validator__"], 20),
     any(r[0] == "module" for r in old)),
]:
    bad |= not ok
    print(("ok: " if ok else "FAIL: ") + name + ("" if ok else f"\n{found}"))

# A project with everything that a module can consist of. The mistake is only visible with the lifetimes from `text`.
HEAD = "#include <auxid/validator.hpp>\nAU_PROFILE(strict);\n"
PROJECT = {
    "size.hpp": "#pragma once\n#define SIZE 4\n",
    "text.ixx": 'module;\n#include <auxid/validator.hpp>\n#include "size.hpp"\nexport module text;\nexport import :part;\nimport :own;\nAU_PROFILE(strict);\n'
                "export auto pick(const int &AU_IN(a) x, const int &y) -> const int &AU_IN(a);\n",
    "part.ixx": "module;\n#include <auxid/validator.hpp>\nexport module text:part;\nAU_PROFILE(strict);\n#if VARIANT == 1\n"
                "export auto variant() -> int { return 1; }\n#endif\nexport auto part() -> int { return 2; }\n",
    "own.ixx": "module;\n#include <auxid/validator.hpp>\nmodule text:own;\nAU_PROFILE(strict);\nauto own() -> int { return 1; }\n",
    "text.cpp": "module;\n#include <auxid/validator.hpp>\nmodule text;\nAU_PROFILE(strict);\n"
                "auto pick(const int &AU_IN(a) x, const int &y) -> const int &AU_IN(a) { return y > own() ? x : x; }\n",
    # Nothing can compile this one, and nothing really imports it.
    "never.ixx": "export module never;\n#error never\n",
    "use.cpp": HEAD + "import text;\n#if defined(NEVER)\nimport never;\n#endif\n"
               "auto f() -> int\n{\n  const int *p = nullptr;\n  const int x = 1;\n  {\n    const int y = 2;\n    p = &pick(y, x);\n  }\n"
               "  return p == nullptr ? part() : variant(); // expect\n}\n",
}
UNITS = ["part.ixx", "own.ixx", "text.ixx", "never.ixx", "text.cpp", "use.cpp"]
NAMES = {"part.ixx": "text:part", "own.ixx": "text:own", "text.ixx": "text", "never.ixx": "never"}


def flags_for(here, target, file, kind):
    """How the build compiles a file, as it is in compile_commands.json."""
    made = here / f"b/CMakeFiles/{target}.dir"
    flags = [*FLAGS, "-Wall", "-Werror", f"-DVARIANT={1 if target == 'app' else 2}"]
    if kind == "gcc":
        return [*flags, "-MD", "-MT", f"{file}.o", "-MF", f"{file}.o.d", "-fmodules-ts", f"-fmodule-mapper=CMakeFiles/{target}.dir/{file}.o.modmap",
                "-fdeps-format=p1689r5", "-x", "c++"]
    if kind == "configured":
        return [*flags, f"@CMakeFiles/{target}.dir/{file}.o.modmap"]
    if file in NAMES:
        flags += ["-x", "c++-module", f"-fmodule-output={made}/{file}.pcm"]
    imports = {"own.ixx": [], "part.ixx": [], "never.ixx": []}.get(file, ["part.ixx", "own.ixx"] + ["text.ixx"] * file.endswith(".cpp"))
    return flags + [f"-fmodule-file={NAMES[i]}={made}/{i}.pcm" for i in imports] + (["-D__auxid_validator__"] if kind == "marked" else [])


def project(name, kind, wanted, because=None, change=None, check=("use.cpp",), compiler=CLANG):
    global bad
    with tempfile.TemporaryDirectory() as tmp:
        here = pathlib.Path(tmp).resolve()
        for file, text in PROJECT.items():
            (here / file).write_text(text)
        commands = []
        for target in ("other", "app"):  # The wrong one comes first.
            made = here / f"b/CMakeFiles/{target}.dir"
            made.mkdir(parents=True)
            for file in UNITS:
                if target == "other" and file == "use.cpp":
                    continue
                flags = flags_for(here, target, file, kind)
                commands.append({"directory": str(here / "b"), "file": str(here / file), "output": f"CMakeFiles/{target}.dir/{file}.o",
                                 "arguments": [str(compiler), *flags, "-o", f"CMakeFiles/{target}.dir/{file}.o", "-c", str(here / file)]})
                if kind in ("built", "marked") and file in NAMES and file != "never.ixx":
                    subprocess.run([CLANG, *(f for f in flags if not f.startswith("-fmodule-output")), "--precompile", "-Wno-everything",
                                    "-o", made / f"{file}.pcm", here / file], check=True)
        (here / "b/compile_commands.json").write_text(json.dumps(commands))
        if change:
            time = max(p.stat().st_mtime for p in here.rglob("*.pcm")) + 10
            os.utime(here / change, (time, time))
        before = sorted(here.rglob("*"))
        temporary = here / "tmp"
        temporary.mkdir()
        done = subprocess.run([TOOL, "check", "--compliance=off", "-p", here / "b", *(here / c for c in check)], capture_output=True, text=True,
                              env={**os.environ, "TMPDIR": str(temporary), "TMP": str(temporary), "TEMP": str(temporary)})
        out = done.stdout + done.stderr
        line = PROJECT["use.cpp"].split("\n").index("  return p == nullptr ? part() : variant(); // expect") + 1
        ok = done.returncode == wanted and ("modules: " in out) == bool(because) and (because or "") in out
        if wanted == 1:
            ok = ok and out.count(" error: ") == 1 and f"use.cpp:{line}:" in out and "dangling-borrow" in out
        ok = ok and not list(temporary.iterdir()) and before == sorted(p for p in here.rglob("*") if p != temporary)
        bad |= not ok
        print(("ok: " if ok else "FAIL: ") + name + ("" if ok else f"\nexit {done.returncode}\n{out}"))


project("those of the build are used if they are right", "marked", 1)
project("built without the macros", "built", 1, "the validator compiled 3, because those of the build were compiled without __auxid_validator__")
with tempfile.TemporaryDirectory() as tmp:
    # Like the Clang of a Linux system that has one builtin function less.
    other = pathlib.Path(tmp) / "clang++"
    other.write_text(f"#!/bin/sh\nexec '{CLANG}' -fno-builtin-strlcat \"$@\"\n")
    other.chmod(0o755)
    if os.name != "nt":
        project("built by a Clang with other builtin functions", "marked", 1, "because the Clang of the build has other builtin functions", compiler=other)
project("only configured", "configured", 1, "because the project was not built with Clang")
project("configured for GCC", "gcc", 1, "because the project was not built with Clang")
project("a header has changed", "marked", 1, "because those of the build are older than size.hpp", "size.hpp")
project("the module itself is checked too", "configured", 1, "because", None, ("text.ixx", "part.ixx", "own.ixx", "text.cpp", "use.cpp"))
PROJECT["part.ixx"] += "#error broken\n"
project("a module that cannot be compiled", "configured", 2)
sys.exit(bad)
