#!/usr/bin/env python3
"""Checks that Strict refuses a standard library built without its own checks, however the build says so.

usage: hardening.py <auvld>
"""
import pathlib
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = pathlib.Path(__file__).resolve().parent.parent
TOOL = sys.argv[1]
START = "#include <auxid/validator.hpp>\nAU_PROFILE(strict);\n"
MODE = "-D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_"
ARITHMETIC = "signed-integer-overflow,integer-divide-by-zero,shift-exponent,float-cast-overflow"
WHAT = "-D_LIBCPP_ASSERTION_SEMANTIC=_LIBCPP_ASSERTION_SEMANTIC_"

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
    with tempfile.TemporaryDirectory() as d:
        path = pathlib.Path(d) / "a.cpp"
        path.write_text(source)
        done = subprocess.run([TOOL, "check", path, "--", "-std=c++20", "-fno-exceptions", f"-fsanitize={ARITHMETIC}", f"-fsanitize-trap={ARITHMETIC}", f"-I{ROOT}/include", *flags],
                              capture_output=True, text=True)
    reports = done.stdout.count("[unhardened]")
    if done.returncode != int(refused) or reports != int(refused):
        return f"FAILED: {what}: exit {done.returncode}, {reports} reports\n{(done.stdout + done.stderr)[:1500]}"
    return ""


for source in ALL:
    call = source.splitlines()[-2].strip()
    head = source.splitlines()[-4]
    expect(f"{head} {call} with checks", source, [MODE + "FAST"], False)
    expect(f"{head} {call} without checks", source, [MODE + "NONE"], True)
one = ALL[0]
for mode in ["EXTENSIVE", "DEBUG"]:
    expect(mode, one, [MODE + mode], False)
expect("no flag at all", one, [], True)
expect("a failed check is ignored", one, [MODE + "FAST", WHAT + "IGNORE", "-fexperimental-library"], True)
expect("a failed check is only logged", one, [MODE + "FAST", WHAT + "OBSERVE", "-fexperimental-library"], True)
expect("a failed check aborts", one, [MODE + "FAST", WHAT + "ENFORCE", "-fexperimental-library"], False)
if sys.platform == "darwin":
    expect("the macro of the other library does not help", one, ["-D_GLIBCXX_ASSERTIONS"], True)
expect("nothing needs the checks", SAFE, [MODE + "NONE"], False)
expect("two calls, one report", one + "auto g(const std::vector<int> &v) -> int\n{\n  return v[1] + v[2];\n}\n", [], True)
expect("a loop", START + "#include <vector>\nauto f(const std::vector<int> &v) -> int\n{\n  int n = 0;\n"
       "  for (int i = 0; i < 3; ++i)\n    n += v[0];\n  return n;\n}\n", [], True)

with ThreadPoolExecutor(8) as pool:
    failed = [f for f in pool.map(run, cases) if f]
print(f"{len(cases)} programs, {len(failed)} problems")
print("\n".join(failed))
sys.exit(bool(failed))
