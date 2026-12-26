#!/usr/bin/env python3
"""Checks that lifetimes are read from imported modules, and that the validator compiles the modules of a project itself if those
of the build are missing or of no use."""
import json
import os
import pathlib
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
from common import CHECKED, CLANG, HARDENED, INCLUDE, ROOT, SDK

TOOL = pathlib.Path(sys.argv[1])
FLAGS = ["-std=c++20", "-fno-exceptions", *HARDENED, *CHECKED, INCLUDE, *SDK]
bad = False


# `reduced`: as a build compiles them, without the bodies of functions that are not inline.
def reports(define, late=0, reduced=False):
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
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
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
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
        # The Clang packages of a Linux system can have other builtin functions than the Clang inside the validator.
        if not because and sys.platform == "linux" and "because the Clang of the build has other builtin functions" in out:
            ok = done.returncode == wanted
            name += ", but this Clang has other builtin functions"
        # On Windows, the validator can be built without zstd, and some builds of Clang use it.
        if sys.platform == "win32" and "compressed with zstd, which this validator was built without" in out:
            ok = done.returncode == wanted
            name += ", but this Clang compresses with zstd"
        if wanted == 1:
            ok = ok and out.count(" error: ") == 1 and f"use.cpp:{line}:" in out and "dangling-borrow" in out
        ok = ok and not list(temporary.iterdir()) and before == sorted(p for p in here.rglob("*") if p != temporary)
        bad |= not ok
        print(("ok: " if ok else "FAIL: ") + name + ("" if ok else f"\nexit {done.returncode}\n{out}"))


project("those of the build are used if they are right", "marked", 1)
project("built without the macros", "built", 1, "the validator compiled 3, because those of the build were compiled without __auxid_validator__")
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    # A precompiled header as CMake makes it. The validator cannot use one without its macro, and reads the text instead.
    here = pathlib.Path(tmp).resolve()
    (here / "all.hxx").write_text(f'/* generated by CMake */\n\n#pragma clang system_header\n#ifdef __cplusplus\n#include "{(ROOT / "include/auxid/validator.hpp").as_posix()}"\n#include <string>\n#include <string_view>\n#endif // __cplusplus\n')
    (here / "a.cpp").write_text('AU_PROFILE(strict);\nauto f() -> std::size_t { std::string s = "a"; const std::string_view v = s; s = "b"; return v.size(); }\n')
    for name, more in (("without the macro", []), ("with it", ["-D__auxid_validator__"])):
        subprocess.run([CLANG, *FLAGS, *more, "-x", "c++-header", here / "all.hxx", "-o", here / "all.pch"], check=True)
        include = ["-Xclang", "-include-pch", "-Xclang", str(here / "all.pch"), "-Xclang", "-include", "-Xclang", str(here / "all.hxx")]
        (here / "compile_commands.json").write_text(json.dumps([{"directory": str(here), "file": "a.cpp", "arguments": [str(CLANG), *FLAGS, *more, *include, "-c", "a.cpp"]}]))
        done = subprocess.run([TOOL, "check", "--compliance=off", "-p", here, here / "a.cpp"], capture_output=True, text=True)
        ok = done.returncode == 1 and done.stdout.count(" error: ") == 1 and "invalidated-borrow" in done.stdout
        bad |= not ok
        print(("ok: " if ok else "FAIL: ") + f"a precompiled header, {name}" + ("" if ok else f"\nexit {done.returncode}\n{done.stdout}{done.stderr}"))
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    # Like the Clang of a Linux system that has one builtin function less.
    other = pathlib.Path(tmp) / "clang++"
    other.write_text(f"#!/bin/sh\nexec '{CLANG}' -fno-builtin-strlcat \"$@\"\n")
    other.chmod(0o755)
    if os.name != "nt":
        project("built by a Clang with other builtin functions", "marked", 1, "because the Clang of the build has other builtin functions", compiler=other)
project("only configured", "configured", 1, "because the build has none yet that Clang can read")
project("configured for GCC", "gcc", 1, "because the build has none yet that Clang can read")
project("a header has changed", "marked", 1, "because those of the build are older than size.hpp", "size.hpp")
project("the module itself is checked too", "configured", 1, "because", None, ("text.ixx", "part.ixx", "own.ixx", "text.cpp", "use.cpp"))
USE = PROJECT["use.cpp"]
PROJECT["use.cpp"] = USE.replace("import text;", '#include "import.hpp"')
PROJECT["import.hpp"] = "#pragma once\nimport text;\n"
project("the import is in a header", "built", 1, "because those of the build were compiled without __auxid_validator__")
PROJECT["use.cpp"] = USE
PROJECT["part.ixx"] += "#error broken\n"


def never_built():
    """A target that the build leaves out, so nothing says which of two targets compiles its module. Only one of them fits."""
    global bad
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
        here = pathlib.Path(tmp).resolve()
        (here / "size.ixx").write_text("export module size;\nexport constexpr bool has_system = __STDC_HOSTED__ == 1;\n")
        (here / "tool.cpp").write_text("import size;\nstatic_assert(has_system);\nauto main() -> int { return 0; }\n")
        # The kernel one comes first, and has fewer other flags.
        commands = [("kernel", "size.ixx", ["-ffreestanding"]), ("hosted", "size.ixx", ["-fvisibility=hidden", "-fno-common", "-DHOSTED"]),
                    ("tool", "tool.cpp", ["@CMakeFiles/tool.dir/tool.cpp.o.modmap"])]
        (here / "compile_commands.json").write_text(json.dumps([
            {"directory": str(here), "file": str(here / file), "output": f"CMakeFiles/{target}.dir/{file}.o",
             "arguments": [str(CLANG), *FLAGS, *flags, "-o", f"CMakeFiles/{target}.dir/{file}.o", "-c", str(here / file)]}
            for target, file, flags in commands]))
        done = subprocess.run([TOOL, "check", "--compliance=off", "-p", here, here / "tool.cpp"], capture_output=True, text=True)
        ok = done.returncode == 0 and "compiled 1," in done.stdout + done.stderr
        bad |= not ok
        print(("ok: " if ok else "FAIL: ") + "a target that is never built" + ("" if ok else f"\nexit {done.returncode}\n{done.stdout}{done.stderr}"))


def kept():
    """What --keep-modules keeps is used again, but only as long as nothing has changed."""
    global bad
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
        here = pathlib.Path(tmp).resolve()
        (here / "b").mkdir()
        old = time.time() - 100

        def write(file, text, at=old):
            (here / file).write_text(text)
            os.utime(here / file, (at, at))

        write("half.hpp", "#pragma once\ninline auto half(int n) -> int { return n / 2; }\n")
        write("one.ixx", 'module;\n#include <auxid/validator.hpp>\n#include "half.hpp"\nexport module one;\nAU_PROFILE(strict);\n'
                         "export auto pick(const int &AU_IN(a) x, const int &y) -> const int &AU_IN(a);\n")
        write("two.ixx", "module;\n#include <auxid/validator.hpp>\nexport module two;\nexport import one;\nAU_PROFILE(strict);\n")
        write("use.cpp", HEAD + "import two;\nauto f(const int &AU_IN(a) x) -> const int &AU_IN(a)\n{\n  const int y = 2;\n  return pick(x, y);\n}\n")

        def configure(*more):
            (here / "b/compile_commands.json").write_text(json.dumps([
                {"directory": str(here / "b"), "file": str(here / f), "output": f"{f}.o",
                 "arguments": [str(CLANG), *FLAGS, *more, "-o", f"{f}.o", "-c", str(here / f)]} for f in ("one.ixx", "two.ixx", "use.cpp")]))

        def look(name, compiled, wanted=0, env=None):
            global bad
            done = subprocess.run([TOOL, "check", "--compliance=off", "-p", here / "b", f"--keep-modules={here}/kept", here / "use.cpp"],
                                  capture_output=True, text=True, env={**os.environ, **(env or {})})
            out = done.stdout + done.stderr
            ok = done.returncode == wanted and (f"compiled {compiled}," in out if compiled else "modules: " not in out)
            ok = ok and not list(here.glob("kept/*/new-*"))
            bad |= not ok
            print(("ok: " if ok else "FAIL: ") + "kept modules: " + name + ("" if ok else f"\nexit {done.returncode}\n{out}"))

        configure()
        look("the first time", 2)
        look("the next time", 0)
        one = (here / "one.ixx").read_text()
        write("one.ixx", one.replace("&AU_IN(a);", "&;").replace("&AU_IN(a) x", "& x").replace("-> const int &", "-> const int &AU_IN(static)"), old)
        look("another text of the same time", 2, 0)
        write("one.ixx", one.replace("&AU_IN(a) x, const int &y", "&x, const int &AU_IN(a) y"), old + 1)
        look("a mistake from the changed module", 2, 1)
        look("the mistake is still there", 0, 1)
        write("one.ixx", one)
        look("the first text is back", 2)
        os.utime(here / "half.hpp", (old + 5, old + 5))
        look("a header was touched", 2)
        write("half.hpp", "#pragma once\ninline auto half(int n) -> int { return n / 3; }\n", old + 5)
        look("a header with another text", 2)
        look("and again", 0)
        write("half.hpp", (here / "half.hpp").read_text(), time.time() + 1)
        look("a file that is too new", 2)
        look("is not kept", 2)
        write("half.hpp", (here / "half.hpp").read_text())
        configure("-DOTHER")
        look("other flags", 2)
        look("another environment", 2, env={"CPATH": str(here)})
        look("the flags again", 0)
        for f in here.glob("kept/*/*.pcm"):
            if str(here / "two.ixx") not in f.with_name(f.name.split("-")[0] + ".txt").read_text():
                f.unlink()
        look("one is gone, and the other imports it", 2)
        for f in here.glob("kept/*/*.txt"):
            f.write_text("")
        look("the lists are empty", 2)
        look("and fine again", 0)
        write("bad", "")
        done = subprocess.run([TOOL, "check", "--compliance=off", "-p", here / "b", f"--keep-modules={here}/bad/x", here / "use.cpp"], capture_output=True, text=True)
        ok = done.returncode == 0 and "compiled 2," in done.stdout
        bad |= not ok
        print(("ok: " if ok else "FAIL: ") + "kept modules: a directory that cannot be made" + ("" if ok else done.stdout + done.stderr))


kept()
never_built()
project("a module that cannot be compiled", "configured", 2)
sys.exit(bad)
