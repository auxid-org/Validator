#!/usr/bin/env python3
"""Checks 'auxid-migrate remove': the files have to be as if the annotations had never been there.

usage: remove.py <auxid-validator>
"""
import json
import pathlib
import subprocess
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
from common import CLANG, ROOT, SDK

VALIDATOR = pathlib.Path(sys.argv[1]).resolve()
TOOL = VALIDATOR.with_name("auxid-migrate" + VALIDATOR.suffix)
failures = []

# What is between « and » is an annotation. Without those parts, this is the file that has to come back.
MAIN = r'''// AU_IN in a comment, and "AU_TRUSTED" in a string, stay.
#include "part.hpp"
«#include <auxid/validator.hpp>
»#include <cstdio>

«AU_PROFILE(strict);

»/* A comment. */
struct «AU_LIFETIME(text) »View
{
  const char *«AU_IN(text) »m_text;
  int m_size = 0;

  auto text() const -> const char *« AU_IN(text)»
  {
    return m_text;
  }
};

class «AU_SEND("owns it", send) AU_SYNC("only reads (really)") »Box
{
public:
  «AU_INVARIANT(m_v > 0);
  »«AU_IMPLICIT »Box(int v) : m_v(v)
  {
  }

  int m_v;
};

«AU_TRUSTED("the reason has (brackets), \"quotes\"\
 and two lines")
»static auto twice(«AU_NULL_TERMINATED »const char *s, int «AU_IN(self) »v) -> int
{
«  AU_REQUIRES(v > 0);
  AU_REQUIRES(s != nullptr && [&] { return v < 100; }());
  AU_ENSURES(r, r == 2 * v);
  AU_PROVEN;
»  «AU_TRUSTED("prints") »std::printf("%s AU_IN(x)\n", s);

  «AU_UNSAFE »{
    v += v;
  }
  if (v > 5)
    «AU_ASSERT(v > 6)»;
  else
    «AU_ASSERT(v < 6)»;
  switch (v)
  {
  case 1:
    «AU_ASSERT(v == 1)»;
  }
  «AU_TRUSTED("x") AU_UNSAFE »return v;
}

#define GUARD(x) «AU_TRUSTED("macro") »(x)
#if defined(NEVER)
«AU_NEEDS_SEND »int never;
#endif

auto main() -> int
{
  const View v{"text", 4};
  const char *raw = R"(AU_TRUSTED("in a raw string") {)";
  return GUARD(twice(v.text(), Box(3).m_v)) + part(raw) - 7«; AU_ASSERT(true)»;
}
«
AU_PROFILE(strict);
»'''
PART = r'''#pragma once
«
#include "auxid/validator.hpp"
»
«AU_NEEDS_TRUSTED("s != nullptr")
»inline auto part(const char *s) -> int
{
  return s[0] == 'A';« AU_ASSERT(true);»
}
'''


def annotated(text):
    return text.replace("«", "").replace("»", "")


def clean(text):
    while "«" in text:
        a = text.index("«")
        text = text[:a] + text[text.index("»") + 1:]
    return text


def expect(name, ok, detail=""):
    if not ok:
        failures.append(f"{name}\n{detail[-3000:]}")


def project(d, files, flags=(), sources=("src/main.cpp",)):
    d.mkdir(parents=True)
    for name, text in files.items():
        (d / name).parent.mkdir(parents=True, exist_ok=True)
        (d / name).write_bytes(text.encode())
    (d / "build").mkdir()
    (d / "build/CMakeCache.txt").write_text("")
    (d / "build/old.cpp").write_text("AU_PROFILE(strict);\n")
    (d / "build/compile_commands.json").write_text(json.dumps([{
        "directory": str(d / "build"), "file": str(d / s),
        "arguments": [CLANG, "-std=c++20", "-g", "-O1", *SDK, f"-I{ROOT}/include", "-DAU_UNSAFE=", "-DAU_IMPLICIT=", *flags, "-MD", "-MF", "x.d",
                      "-o", "x.o", "-c", f"../{s}"]} for s in sources]))


def run(d, *args):
    done = subprocess.run([TOOL, "remove", *args], capture_output=True, text=True, cwd=d)
    return done.returncode, done.stdout + done.stderr


with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    top = pathlib.Path(tmp)  # Often behind a symbolic link, so files have two names.
    both = {"src/main.cpp": annotated(MAIN), "src/part.hpp": annotated(PART)}

    d = top / "all"
    project(d, both | {"src/not_used.hpp": "AU_TRUSTED(\"r\") auto f() -> int;\n", "lib/theirs.hpp": "AU_PROVEN;\n",
                      "sub/.git": "gitdir: x\n", "sub/a.hpp": "AU_PROVEN;\n"})
    code, out = run(d, "--exclude=lib")
    expect("shown first", code == 0 and "1 compiled file has exactly the same machine code" in out and "Add --write" in out
           and "src/not_used.hpp" in out and (d / "src/main.cpp").read_text() == both["src/main.cpp"], out)
    expect("nothing stays behind", not (d / "build/x.o").exists() and not (d / "build/x.d").exists())
    code, out = run(d, "--exclude=lib", "--write")
    expect("written", code == 0 and "Done" in out, out)
    for name, text in (("src/main.cpp", MAIN), ("src/part.hpp", PART)):
        got = (d / name).read_text()
        want = clean(text)
        first = next((f"line {i}: {g!r}, wanted {w!r}" for i, (g, w) in
                      enumerate(zip(got.split("\n") + [None], want.split("\n") + [None]), 1) if g != w), "")
        expect(f"{name} is back", got == want, first)
    expect("a file that nothing includes", (d / "src/not_used.hpp").read_text() == "auto f() -> int;\n")
    expect("another repository", (d / "sub/a.hpp").read_text() == "AU_PROVEN;\n")
    expect("others", (d / "lib/theirs.hpp").read_text() == "AU_PROVEN;\n" and "AU_" in (d / "build/old.cpp").read_text())
    expect("again", "there are no annotations" in run(d, "--exclude=lib")[1])

    d = top / "windows"
    project(d, {n: t.replace("\n", "\r\n") for n, t in both.items()})
    code, out = run(d, "--write")
    expect("other line ends", code == 0 and (d / "src/main.cpp").read_bytes() == clean(MAIN).replace("\n", "\r\n").encode()
           and (d / "src/part.hpp").read_bytes() == clean(PART).replace("\n", "\r\n").encode(), out)

    d = top / "some"
    project(d, both)
    code, out = run(d, "--write", "src/part.hpp")
    expect("one file", code == 0 and (d / "src/part.hpp").read_text() == clean(PART)
           and (d / "src/main.cpp").read_text() == both["src/main.cpp"], out)

    # Removal that changes the program, or that cannot be compared, does not happen.
    for name, text, flags, status, why in (
            ("checks that are on", both["src/main.cpp"], ["-DRIGID_RUNTIME_VALIDATION"], 1, "other machine code"),
            ("a name as text", '#include <auxid/validator.hpp>\n#define TEXT(x) #x\nextern const char *s;\n'
             'const char *s = TEXT(AU_NEEDS_SEND);\n', [], 1, "other machine code"),
            ("does not compile", "#include <auxid/validator.hpp>\nAU_PROFILE(strict);\nbroken\n", [], 2, "as it is"),
            ("compiles only with them", "#include <auxid/validator.hpp>\nstatic_assert(__LINE__ == 2);\n"
             "auto f(int x) -> void { AU_ASSERT(x); }\n", ["-Werror", "-Wunused-parameter"], 2, "does not compile without them")):
        d = top / name.replace(" ", "_")
        project(d, both | {"src/main.cpp": text}, flags)
        code, out = run(d, "--write")
        expect(name, code == status and why in out and "Nothing was changed" in out
               and (d / "src/main.cpp").read_text() == text, out)

    d = top / "own"
    text = "#if defined(X)\n#  define AU_IN(a) [[a]]\n#else\n#  define AU_IN(a)\n#endif\nint *AU_IN(a) p;\n"
    project(d, {"src/main.cpp": text})
    code, out = run(d, "--write")
    expect("definitions stay", code == 0 and "2 places stay" in out and "src/main.cpp:2" in out
           and (d / "src/main.cpp").read_text() == text.replace("*AU_IN(a) p", "*p"), out)
    expect("no build directory", run(d, "-p=none", "src")[0] in (0, 2))

print(f"{len(failures)} problems")
print("\n".join(failures))
sys.exit(bool(failures))
