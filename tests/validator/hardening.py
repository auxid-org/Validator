#!/usr/bin/env python3
"""Checks that Strict refuses a standard library built without its own checks, however the build says so.

usage: hardening.py <auxid-validator>
"""
import pathlib
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
from common import CHECKED, CLANG, EXE, HARDENED, INCLUDE, MAC, SDK, WINDOWS, stopped

TOOL = sys.argv[1]
START = "#include <auxid/validator.hpp>\nAU_PROFILE(strict);\n"

# One of each call that is only right for some positions or for objects that are not empty.
CALLS = {
    "#include <vector>\nauto f(std::vector<int> &v) -> int": ["return v[0];", "return v.front();", "return v.back();",
                                                            "v.pop_back(); return 0;"],
    "#include <string>\nauto f(std::string &v) -> int": ["return v[0];", "return v.front();", "return v.back();",
                                                       "v.pop_back(); return 0;"],
    "#include <string_view>\nauto f(std::string_view v) -> int": ["return v[0];", "return v.front();", "return v.back();",
                                                                "v.remove_prefix(1); return 0;",
                                                                "v.remove_suffix(1); return 0;"],
    "#include <span>\n#include <vector>\nauto f(std::span<const int> v) -> int": [
        "return v[0];", "return v.front();", "return v.back();", "return v.first(1).empty();",
        "return v.last(1).empty();", "return v.subspan(1).empty();"],
    "#include <optional>\nstruct S { int x; };\nauto f(const std::optional<S> &v) -> int": ["return (*v).x;",
                                                                                       "return v->x;"],
}
ALL = [f"{START}{head}\n{{\n  {body}\n}}\n" for head, bodies in CALLS.items() for body in bodies]
SAFE = START + "#include <vector>\nauto f(const std::vector<int> &v) -> int\n{\n  int n = 0;\n" \
               "  for (const int x : v)\n    n += x;\n  return n + static_cast<int>(v.size());\n}\n"

cases = []


def expect(what, source, flags, refused):
    cases.append((what, source, flags, refused))


def run(case):
    what, source, flags, refused = case
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
        path = pathlib.Path(d) / "a.cpp"
        path.write_text(source)
        done = subprocess.run([TOOL, "check", path, "--", "-std=c++20", "-fno-exceptions", *CHECKED, INCLUDE, *flags],
                              capture_output=True, text=True)
    reports = done.stdout.count("[unhardened]")
    if done.returncode != int(refused) or reports != int(refused):
        return f"FAILED: {what}: exit {done.returncode}, {reports} reports\n{(done.stdout + done.stderr)[:1500]}"
    return ""


one = ALL[0]
LINUX = not MAC and not WINDOWS
if MAC:
    MODE = "-D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_"
    WHAT = "-D_LIBCPP_ASSERTION_SEMANTIC=_LIBCPP_ASSERTION_SEMANTIC_"
    OFF = [MODE + "NONE"]
    for mode in ["EXTENSIVE", "DEBUG"]:
        expect(mode, one, [MODE + mode], False)
    expect("a failed check is ignored", one, [MODE + "FAST", WHAT + "IGNORE", "-fexperimental-library"], True)
    expect("a failed check is only logged", one, [MODE + "FAST", WHAT + "OBSERVE", "-fexperimental-library"], True)
    expect("a failed check aborts", one, [MODE + "FAST", WHAT + "ENFORCE", "-fexperimental-library"], False)
    expect("the macro of the other library does not help", one, ["-D_GLIBCXX_ASSERTIONS"], True)
elif WINDOWS:
    OFF = ["-D_MSVC_STL_HARDENING=0"]
    expect("checks for another class", one, ["-D_MSVC_STL_HARDENING_SPAN=1"], True)
    expect("checks for this class", one, ["-D_MSVC_STL_HARDENING_VECTOR=1"], False)
    expect("no checks for this class", one, [*HARDENED, "-D_MSVC_STL_HARDENING_VECTOR=0"], True)
    expect("a failed check does something else", one, [*HARDENED, "-D_MSVC_STL_DOOM_FUNCTION(x)="], True)
    expect("defined in the file", "#define _MSVC_STL_HARDENING 1\n" + one, [], True)
else:
    OFF = ["-O1"]  # Since GCC 15, the library checks by itself in programs that are not optimized.
    expect("defined in the file, too late", one + "#define _GLIBCXX_ASSERTIONS 1\n", OFF, True)
for source in ALL:
    call = source.splitlines()[-2].strip()
    head = source.splitlines()[-4]
    expect(f"{head} {call} with checks", source, HARDENED, False)
    expect(f"{head} {call} without checks", source, OFF, True)
expect("no flag at all", one, OFF if LINUX else [], True)
expect("nothing needs the checks", SAFE, OFF, False)
expect("two calls, one report", one + "auto g(const std::vector<int> &v) -> int\n{\n  return v[1] + v[2];\n}\n", OFF, True)
expect("a loop", START + "#include <vector>\nauto f(const std::vector<int> &v) -> int\n{\n  int n = 0;\n"
       "  for (int i = 0; i < 3; ++i)\n    n += v[0];\n  return n;\n}\n", OFF, True)


# The checker believes that the library stops at these. Here the programs run, with an object that has room for a
# value but holds none, so that without the check nothing else would stop them.
EMPTY = {"vector<int>": "std::vector<int> v; v.reserve(4);", "string &": "std::string v;",
         "string_view": 'const std::string_view v("abc", 0);', "span": "const int x[2] = {}; const std::span<const int> v(x, 0);",
         "optional": "const std::optional<S> v;"}


def stops(source):
    call = source.splitlines()[-2].strip()
    if "string &" in source and "v[0]" in call:
        return ""  # Allowed: a string has a 0 at its end.
    empty = next(text for name, text in EMPTY.items() if name in source.split("auto f(")[1])
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
        path, program = pathlib.Path(d) / "a.cpp", pathlib.Path(d) / f"a{EXE}"
        path.write_text(source + f"auto main() -> int\n{{\n  {empty}\n  return f(v) & 1;\n}}\n")
        built = subprocess.run([CLANG, *SDK, "-std=c++20", "-fno-exceptions", "-w", INCLUDE, *HARDENED, path, "-o", program],
                               capture_output=True, text=True)
        if built.returncode:
            return f"FAILED: does not build: {built.stderr[:1500]}"
        code = subprocess.run([program], capture_output=True).returncode
    return "" if stopped(code) else f"FAILED: the library does not stop at '{call}' for {empty} It gave {code}"


with ThreadPoolExecutor(8) as pool:
    failed = [f for f in [*pool.map(run, cases), *pool.map(stops, ALL)] if f]
print(f"{len(cases)} programs checked, {len(ALL)} run, {len(failed)} problems")
print("\n".join(failed))
sys.exit(bool(failed))
