#!/usr/bin/env python3
"""Checks that --hints finds likely bugs in code without lifetimes, and does not report code that is right.

usage: hints.py <auxid-validator>
"""
import json
import os
import pathlib
import subprocess
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
from common import CLANG, INCLUDE

TOOL = sys.argv[1]
START = """#include <auxid/validator.hpp>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
"""
# Every line marked "// bug" has to be reported, and no other.
LEGACY = START + """
void eat(std::string s);
int moved() { std::string s = "abc"; eat(std::move(s)); return s.size(); } // bug
int maybe_moved(bool b) { std::string s = "abc"; std::string t; if (b) t = std::move(s); return s.size(); } // bug
int &local() { int x = 1; return x; } // bug
std::string_view temporary() { std::string_view v = std::string("a long text") + "x"; return v; } // bug
int grown() { std::vector<int> v{1, 2}; int &r = v[0]; v.push_back(3); return r; } // bug
int grown_in_loop() { std::vector<int> v{1, 2}; for (int x : v) if (x == 1) v.push_back(x); return 0; } // bug
void grown_parameter(std::vector<int> &v) { for (int x : v) if (x == 1) v.push_back(x); } // bug
int no_value(bool b) { int x; if (b) x = 1; return x; } // bug
int freed(bool b) { int *p = new int(1); if (b) delete p; int r = *p; delete p; return r; } // bug
int null(int *p) { if (!p) std::puts("null"); return *p; } // bug
int zero(int n) { if (n == 0) std::puts("zero"); return 1 / n; } // bug

int filled_again(const std::string &a) {
  std::string s = a;
  std::string t = std::move(s);
  s = "x";
  return s.size() + t.size();
}
int moved_in_loop() {
  std::vector<std::string> out;
  std::string line;
  for (int i = 0; i < 3; ++i) {
    line += "x";
    out.push_back(std::move(line));
    line.clear();
  }
  return out.size();
}
int moved_pointer() {
  auto p = std::make_unique<int>(1);
  auto q = std::move(p);
  return p ? 1 : *q;
}
void appended(std::vector<std::string> &out, const std::string &s) {
  out.push_back("a" + s);
  out.push_back("b" + s);
}
bool cleared(std::string &why) {
  why.clear();
  return why.empty();
}
int silenced(int n) {
  if (n == 0)
    std::puts("zero");
  [[clang::suppress]] return 1 / n;
}
"""
# Trusted code is only as right as its reason, so it is looked at too.
TRUSTED = START + """
AU_PROFILE(strict);
AU_TRUSTED("the caller passes no null pointer") auto read(AU_NEEDS_TRUSTED("p is not null") const int *p) -> int {
  if (p == nullptr)
    std::puts("null");
  return *p; // bug
}
"""
bad = []


def expect(name, ok, detail=""):
    print(f"{'ok  ' if ok else 'FAIL'} {name}")
    if not ok:
        bad.append(f"{name}: {detail}")


def check(options, directory, compiler=CLANG):
    done = subprocess.run([TOOL, "check", "--compliance=off", *options], cwd=directory, capture_output=True, text=True,
                          env={**os.environ, "CXX": str(compiler)})
    try:
        return done.returncode, json.loads(done.stdout)["diagnostics"], done.stderr
    except ValueError:
        return done.returncode, [], done.stdout + done.stderr


def compare(name, code, options, directory, errors=False):
    status, found, text = check(options, directory)
    hints = [d for d in found if d["rule"] == "likely-bug"]
    want = [n for n, line in enumerate(code.split("\n"), 1) if line.endswith("// bug")]
    expect(name, status in ((0, 1) if errors else (0,)) and sorted(d["line"] for d in hints) == want,
           f"exit {status}, wanted {want}, got {[(d['line'], d['text']) for d in hints]}\n{text}")
    expect(f"{name}: only warnings", all(d["severity"] == "warning" for d in hints), hints)


with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as made:
    here = pathlib.Path(made).resolve()
    flags = ["-std=c++20", INCLUDE]
    (here / "legacy.cpp").write_text(LEGACY)
    (here / "trusted.cpp").write_text(TRUSTED)
    compare("a file without lifetimes", LEGACY, ["--json", "--hints", "legacy.cpp", "--", *flags], here)
    compare("trusted code", TRUSTED, ["--json", "--hints", "trusted.cpp", "--", *flags], here, errors=True)
    code, found, _ = check(["--json", "legacy.cpp", "--", *flags], here)
    expect("nothing without --hints", not [d for d in found if d["rule"] == "likely-bug"], found)

    # A project, whose commands have paths from their own directory, warnings as errors, and other outputs.
    for d in ("src", "build", "include"):
        (here / d).mkdir()
    (here / "src/a.cpp").write_text('#include "a.hpp"\n' + LEGACY)
    (here / "include/a.hpp").write_text("#pragma once\ninline int &header() { int x = 1; return x; }\n")
    line = f'"{CLANG}" -std=c++20 -Werror -Wall -I../include {INCLUDE} -MD -MF a.d -o a.o -c ../src/a.cpp'
    (here / "build/compile_commands.json").write_text(
        json.dumps([{"directory": str(here / "build"), "command": line, "file": "../src/a.cpp"}]))
    code, found, text = check(["--json", "--hints", "-p", "build", "src/a.cpp"], here)
    hints = {(pathlib.Path(d["file"]).name, d["line"]) for d in found if d["rule"] == "likely-bug"}
    want = {("a.cpp", n) for n, l in enumerate(LEGACY.split("\n"), 2) if l.endswith("// bug")} | {("a.hpp", 2)}
    expect("a project, and its header", hints == want, f"{hints ^ want}\n{text}")
    expect("nothing is written into the project", sorted(p.name for p in here.rglob("*") if p.is_file()) == sorted(
        ["legacy.cpp", "trusted.cpp", "a.cpp", "a.hpp", "compile_commands.json"]), list(here.rglob("*")))

    code, _, text = check(["--json", "--hints", "legacy.cpp", "--", *flags], here, here / "no-such-clang")
    expect("without Clang, nothing is known", code == 2 and "needs Clang" in text, f"exit {code}: {text}")

print(f"{len(bad)} problems")
print("\n".join(bad))
sys.exit(bool(bad))
