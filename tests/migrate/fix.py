#!/usr/bin/env python3
"""Checks 'auxid-migrate fix': it writes what follows from the code, the right one, and nothing else.

usage: fix.py <auxid-validator>
"""
import json
import pathlib
import subprocess
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
from common import CLANG, HARDENED, ROOT, SDK

VALIDATOR = pathlib.Path(sys.argv[1]).resolve()
TOOL = VALIDATOR.with_name("auxid-migrate" + VALIDATOR.suffix)
CHECKED = ["-fsanitize=signed-integer-overflow,integer-divide-by-zero,shift-exponent,float-cast-overflow,array-bounds",
           "-fsanitize-trap=all", "-fno-finite-loops",
           *(["-fstack-clash-protection"] if sys.platform == "linux" else [])]
failures = []

# What is between « and » is what it has to write.
TEXT_H = """// A comment.
#ifndef TEXT_H
#define TEXT_H

#include <string>
#include <string_view>
«#include <auxid/validator.hpp>

AU_PROFILE(strict);
»
const std::string &«AU_IN(a) »pick(const std::string &«AU_IN(a) »a, const std::string &b);
std::string_view «AU_IN(a) »longer(std::string_view «AU_IN(a) »a, std::string_view «AU_IN(a) »b);
const std::string &«AU_IN(a) »twice(const std::string &a, const std::string &«AU_IN(a)»);
inline auto title(int n) -> const char *
{
  return n == 0 ? "none" : "some";
}

template<typename T> const T &«AU_IN(a) »larger(const T &«AU_IN(a) »x, const T &«AU_IN(a) »y)
{
  return x < y ? y : x;
}

class «AU_LIFETIME(a) »View
{
  std::string_view «AU_IN(a) »m_text;
  std::string m_note;

public:
  View(std::string_view «AU_IN(a) »t, const std::string &note);
  std::string_view «AU_IN(a) »text() const { return m_text; }
  const std::string &note() const { return m_note; }
};

#endif
"""
TEXT_CPP = """#include "text.h"
«#include <auxid/validator.hpp>

AU_PROFILE(strict);
»
const std::string &«AU_IN(a) »pick(const std::string &«AU_IN(a) »first, const std::string &)
{
  return first;
}

std::string_view «AU_IN(a) »longer(std::string_view «AU_IN(a) »x, std::string_view «AU_IN(a) »y)
{
  return x.size() < y.size() ? y : x;
}

const std::string &«AU_IN(a) »twice(const std::string &a, const std::string &«AU_IN(a) »b)
{
  return pick(b, a);
}

View::View(std::string_view «AU_IN(a) »t, const std::string &note) : m_text(t), m_note(note) {}
"""
MAIN = """«#include <auxid/validator.hpp>

AU_PROFILE(strict);

»int line();
int main() { return line() == 9 ? 0 : 1; }
"""
LINE = """#pragma once

#include "text.h"
«#include <auxid/validator.hpp>

AU_PROFILE(strict);
»
inline int line()
{
  const std::string p = "p", q = "q";
  const View v(p, q);
  return pick(p, q).size() == larger(1, 1) && v.text() == "p" ? __LINE__ : 0;
}
"""


def written(text):
    return text.replace("«", "").replace("»", "")


def clean(text):
    while "«" in text:
        a = text.index("«")
        text = text[:a] + text[text.index("»") + 1:]
    return text


def expect(name, ok, detail=""):
    if not ok:
        failures.append(f"{name}\n{detail[-3500:]}")


def project(d, files, flags=(), relative=False, include=True):
    (d / "build").mkdir(parents=True)
    for name, text in files.items():
        (d / name).parent.mkdir(parents=True, exist_ok=True)
        (d / name).write_bytes(text.encode())
    (d / "build/compile_commands.json").write_text(json.dumps([{
        "directory": str(d / "build"), "file": f"../{s}" if relative else str(d / s),
        "arguments": [CLANG, "-std=c++20", "-O1", "-fno-exceptions", "-fno-rtti", *HARDENED, *CHECKED, *SDK,
                      *([f"-I{ROOT}/include"] if include else []), *flags, "-o", "x.o", "-c",
                      f"../{s}" if relative else str(d / s)]} for s in files if s.endswith(".cpp")]))


def run(d, command, *args):
    done = subprocess.run([TOOL, command, *args], capture_output=True, text=True, cwd=d)
    return done.returncode, done.stdout + done.stderr


def check_files(name, d, files, out):
    for file, text in files.items():
        got = (d / file).read_bytes().decode()
        first = next((f"line {i}: {g!r}, wanted {w!r}" for i, (g, w) in
                      enumerate(zip(got.split("\n") + [None], written(text).split("\n") + [None]), 1) if g != w), "")
        expect(f"{name}: {file}", got == written(text), first + "\n" + out)


with tempfile.TemporaryDirectory() as tmp:
    top = pathlib.Path(tmp)  # Often behind a symbolic link, so files have two names.
    ALL = {"src/text.h": TEXT_H, "src/text.cpp": TEXT_CPP, "src/line.h": LINE,
           "src/main.cpp": MAIN.replace("int line();\n", '#include "line.h"\n').replace(
               "«#include <auxid/validator.hpp>\n\nAU_PROFILE(strict);\n\n»#include \"line.h\"\n",
               "#include \"line.h\"\n«#include <auxid/validator.hpp>\n\nAU_PROFILE(strict);\n\n»")}
    for name, change, relative in (("all", lambda t: t, False), ("relative", lambda t: t, True),
                                   ("windows", lambda t: t.replace("\n", "\r\n"), False)):
        d = top / name
        files = {n: change(t) for n, t in ALL.items()}
        project(d, {n: clean(t) for n, t in files.items()}, relative=relative)
        code, out = run(d, "fix")
        expect(f"{name}: shown first", code == 0 and "Add --write" in out and "5 lifetimes follow" in out
               and "4 files can be Strict" in out and "2 compiled files have exactly the same machine code" in out
               and all((d / n).read_bytes().decode() == clean(t) for n, t in files.items()), out)
        code, out = run(d, "fix", "--write")
        expect(f"{name}: written", code == 0 and "Done" in out, out)
        check_files(name, d, files, out)
        code, out = run(d, "fix")
        expect(f"{name}: nothing is left", code == 0 and "nothing that follows" in out, out)
        code, out = run(d, "report")
        expect(f"{name}: all pass", code == 0 and "(100%)" in out and "4 files, " in out, out)
        code, out = run(d, "remove", "--write")
        expect(f"{name}: and out again", code == 0 and all("AU_" not in (d / n).read_text() for n in files), out)

    # What does not follow from the code, or not from code that passes.
    LEFT = """#include <string>
#include <string_view>
struct Two { std::string_view a; std::string_view b; };
struct Has { std::string own; std::string_view view;
  std::string_view either(bool x) const { return x ? std::string_view(own) : view; } };
const std::string &wrong(const std::string &a, const std::string &b)
{
  const int *p = nullptr;
  (void)p;
  std::string c = a + b;
  return c;
}
const std::string &stuck(const std::string &a, const std::string &b)
{
  union { int x; float y; } u;
  u.x = 1;
  return u.x == 1 ? a : b;
}
const std::string &unknown(const std::string &a, const std::string &b);
#define REF const std::string &
REF macro(const std::string &a, REF b) { return a.empty() ? a : b; }
#define DEFINE(name) const std::string &name(const std::string &a, const std::string &b) { return a.empty() ? a : b; }
DEFINE(whole)
int main() { std::string s; return int(unknown(s, s).size() + macro(s, s).size() + whole(s, s).size()); }
"""
    d = top / "left"
    project(d, {"src/main.cpp": LEFT})
    code, out = run(d, "fix", "--write", "--limit=0")
    text = (d / "src/main.cpp").read_text()
    for name in ("Two", "Has", "wrong", "stuck", "unknown", "whole"):
        line = next(x for x in LEFT.splitlines() if f" {name}" in x or f"({name})" in x or f"&{name}" in x)
        expect(f"left alone: {name}", line in text, f"{line}\n{out}")
    expect("left alone: static", "static" not in text and "strict" not in text, text)

    # A real mistake that could not be seen before.
    d = top / "visible"
    project(d, {"src/main.cpp": """#include <string>
#include <string_view>
static std::string_view longer(std::string_view x, std::string_view y) { return x.size() < y.size() ? y : x; }
int main() { const std::string s = "s"; const std::string_view v = longer(s, std::string("gone")); return v.empty(); }
"""})
    code, out = run(d, "fix")
    expect("shows what was hidden", code == 0 and "1 problem can be seen now" in out and "dangling-borrow" in out
           and "1 lifetime follows" in out and "0 files can be Strict" in out, out)

    d = top / "header"
    project(d, {"src/main.cpp": "int main() { return 0; }\n"}, include=False)
    code, out = run(d, "fix", "--write")
    expect("no header", code == 2 and "auxid/validator.hpp" in out and "include" in out
           and "AU_" not in (d / "src/main.cpp").read_text(), out)

    d = top / "stated"
    text = "#include <auxid/validator.hpp>\nAU_PROFILE(legacy);\nint main() { return 0; }\n"
    project(d, {"src/main.cpp": text})
    code, out = run(d, "fix", "--write")
    expect("a stated profile stays", code == 0 and (d / "src/main.cpp").read_text() == text, out)

    d = top / "some"
    project(d, {"src/a.cpp": "int a() { return 1; }\n", "lib/b.cpp": "int b() { return 1; }\n"})
    code, out = run(d, "fix", "--write", "src")
    expect("only what was asked for", code == 0 and "strict" in (d / "src/a.cpp").read_text()
           and (d / "lib/b.cpp").read_text() == "int b() { return 1; }\n", out)

print(f"{len(failures)} problems")
print("\n".join(failures))
sys.exit(bool(failures))
