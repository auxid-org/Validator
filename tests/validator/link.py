#!/usr/bin/env python3
"""Checks that files of one program which disagree are refused, and that files which agree are not."""
import concurrent.futures
import json
import pathlib
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
from common import CHECKED, HARDENED, INCLUDE, ROOT

TOOL = pathlib.Path(sys.argv[1]).resolve()
HERE = ROOT / "tests/validator/link"
BASE = ["-std=c++20", INCLUDE, *HARDENED]
FLAGS = [*BASE, *CHECKED]
STRICT = "#include <auxid/validator.hpp>\nAU_PROFILE(strict);\n"
TRUSTED = '#include <auxid/validator.hpp>\nAU_PROFILE(trusted, "a test");\n'
bad = []


def run(args, cwd):
    done = subprocess.run([TOOL, "check", "--json", *args], capture_output=True, text=True, cwd=cwd)
    if done.returncode not in (0, 1):
        return done.returncode, [("crash", done.stderr[-500:])]
    return done.returncode, [(d["rule"], d["text"]) for d in json.loads(done.stdout)["diagnostics"]]


# Name: (files, the rules that must be reported). Rules of a single file are not listed, so they fail the test too.
PAIRS = {
    "tu_life": {"link-mismatch"},
    "tu_ret": {"link-mismatch"},
    "tu_odr": {"link-mismatch"},
    "tu_legacy": {"profile", "not-checked"},
    "glob": {"unchecked-global", "not-checked"},
    "initorder": {"init-order"},
}
SHARED = """#pragma once
#include <auxid/validator.hpp>
#include <string_view>
AU_PROFILE(strict);
struct Point { int x = 0; int y = 0; };
enum class Color { Red, Blue };
template <typename T> struct Box { T value; auto get() const -> const T & { return value; } };
inline auto twice(int x) -> int { return x + x; }
template <typename T> auto same(const T &x) -> const T & { return x; }
extern const int limit;
auto pick(std::string_view AU_IN(a) x, std::string_view AU_IN(b) y) -> std::string_view AU_IN(a);
auto sum(const Point &p) -> int;
"""
ENDS = "#pragma once\n#include <string>\n" + STRICT + """struct Log { ~Log(); };
extern const std::string name;
auto length() -> std::size_t;
"""
COUNTER = "#pragma once\n" + STRICT + """struct Counter { long n = 0; auto hit() const -> void; };
AU_TRUSTED("stands for a thread") inline auto go(AU_NEEDS_SEND Counter) -> void {}
"""
CASES = {
    "a destructor that reads a global of another file": (
        {
            "s.hpp": ENDS,
            "a.cpp": '#include "s.hpp"\nAU_PROFILE(strict);\nconstinit const Log trace{};\nauto main() -> int { return 0; }\n',
            "b.cpp": '#include "s.hpp"\nAU_PROFILE(strict);\nLog::~Log() { if (length() == 4) return; }\n',
            "c.cpp": '#include "s.hpp"\nAU_PROFILE(strict);\nconstinit const std::string name{"abc"};\nauto length() -> std::size_t { return name.size(); }\n',
        },
        {"destroyed-global"},
    ),
    "the same, but nothing is destroyed at the end": (
        {
            "s.hpp": ENDS,
            "a.cpp": '#include "s.hpp"\nAU_PROFILE(strict);\nauto main() -> int { const Log log{}; return 0; }\n',
            "b.cpp": '#include "s.hpp"\nAU_PROFILE(strict);\nLog::~Log() { if (length() == 4) return; }\n',
            "c.cpp": '#include "s.hpp"\nAU_PROFILE(strict);\nconstinit const std::string name{"abc"};\nauto length() -> std::size_t { return name.size(); }\n',
        },
        set(),
    ),
    "a lent result that only the file with the definition makes": (
        {
            "s.hpp": "#pragma once\n" + STRICT + """template <typename T> class AU_LIFETIME(a) Lent
{
public:
  explicit Lent(const T &AU_IN(a) value) : m_value(value) {}
  auto get() const -> const T &AU_IN(a) { return m_value; }
private:
  const T &AU_IN(a) m_value;
};
template <typename T> struct Maybe { T value; };
class Shelf
{
public:
  auto first() const -> Lent<int> AU_IN(self);
  auto maybe() const -> Maybe<Lent<int> AU_IN(self)>;
private:
  int m_book = 1;
};
""",
            "a.cpp": '#include "s.hpp"\nAU_PROFILE(strict);\nauto Shelf::first() const -> Lent<int> AU_IN(self) { return Lent<int>(m_book); }\n'
                     "auto Shelf::maybe() const -> Maybe<Lent<int> AU_IN(self)> { return {first()}; }\n"
                     "auto read(const Shelf &shelf) -> int { return shelf.first().get(); }\n",
            "b.cpp": '#include "s.hpp"\nAU_PROFILE(strict);\nauto main() -> int { const Shelf shelf; return 0; }\n',
        },
        set(),
    ),
    "a template that only one of the files uses": (
        {
            "s.hpp": "#pragma once\n" + STRICT + "template <typename T> auto same(T x) -> T { return x; }\n"
            "template <typename T> struct Box { T value; auto get() const -> const T & { return value; } };\n",
            "a.cpp": '#include "s.hpp"\nAU_PROFILE(strict);\nauto one() -> int { return 1; }\n',
            "b.cpp": '#include "s.hpp"\nAU_PROFILE(strict);\nauto two() -> int { const Box<int> b{same(2)}; return b.get(); }\n',
            "c.cpp": '#include "s.hpp"\nAU_PROFILE(strict);\nauto three() -> int { return 3; }\n',
        },
        set(),
    ),
    "a template that none of the files uses": (
        {
            "s.hpp": "#pragma once\n" + STRICT + "template <typename T> auto same(T x) -> T { return x; }\n",
            "a.cpp": '#include "s.hpp"\nAU_PROFILE(strict);\nauto one() -> int { return 1; }\n',
            "b.cpp": '#include "s.hpp"\nAU_PROFILE(strict);\nauto two() -> int { return 2; }\n',
        },
        {"not-instantiated"},
    ),
    "files that agree": (
        {
            "s.hpp": SHARED,
            "a.cpp": '#include "s.hpp"\nAU_PROFILE(strict);\nstatic auto hidden() -> int { return 1; }\n'
            "auto main() -> int { const Box<int> b{limit}; const Point p; return twice(same(b.get())) + sum(p) + hidden(); }\n",
            "b.cpp": '#include "s.hpp"\nAU_PROFILE(strict);\nstatic auto hidden() -> long { return 1; }\nconst int limit = 7;\n'
            "auto pick(std::string_view AU_IN(a) x, std::string_view AU_IN(b) y) -> std::string_view AU_IN(a) { return x; }\n"
            "auto sum(const Point &p) -> int { const Box<int> b{twice(p.x)}; return same(b.get()) + static_cast<int>(hidden()); }\n",
        },
        set(),
    ),
    "an inline function that a macro changes": (
        {
            "s.hpp": STRICT + "inline auto size() -> int {\n#ifdef BIG\n  return 64;\n#else\n  return 1;\n#endif\n}\n",
            "a.cpp": '#define BIG\n#include "s.hpp"\nAU_PROFILE(strict);\nauto main() -> int { return size(); }\n',
            "b.cpp": '#include "s.hpp"\nAU_PROFILE(strict);\nauto other() -> int { return size(); }\n',
        },
        {"link-mismatch"},
    ),
    "a class that a macro changes": (
        {
            "s.hpp": "#pragma once\n" + STRICT + "struct S { int a = 0;\n#ifdef BIG\n  int b = 0;\n#endif\n};\n",
            "a.cpp": '#define BIG\n#include "s.hpp"\nAU_PROFILE(strict);\nauto main() -> int { const S s; return s.b; }\n',
            "b.cpp": '#include "s.hpp"\nAU_PROFILE(strict);\nauto other() -> int { const S s; return s.a; }\n',
        },
        {"link-mismatch"},
    ),
    "a class of another library that a macro changes": (
        {
            "s.hpp": "#pragma once\n#pragma GCC system_header\nstruct S {\n#ifdef BIG\n  int b;\n#endif\n  int a; };\n",
            "a.cpp": '#define BIG\n#include "s.hpp"\n' + STRICT + "auto main() -> int { const S s{}; return s.b; }\n",
            "b.cpp": '#include "s.hpp"\n' + STRICT + "auto other() -> int { const S s{}; return s.a; }\n",
        },
        {"link-mismatch"},
    ),
    "a class of another library whose functions a macro changes": (
        {
            "s.hpp": "#pragma once\n#pragma GCC system_header\nstruct S { int a;\n#ifdef BIG\n  auto f() -> int { return a; }\n#endif\n};\n",
            "a.cpp": '#define BIG\n#include "s.hpp"\n' + STRICT + "auto main() -> int { const S s{}; return s.a; }\n",
            "b.cpp": '#include "s.hpp"\n' + STRICT + "auto other() -> int { const S s{}; return s.a; }\n",
        },
        set(),
    ),
    "an enum with other values": (
        {
            "a.cpp": STRICT + "enum class E { A, B };\nauto main() -> int { return static_cast<int>(E::B); }\n",
            "b.cpp": STRICT + "enum class E { B, A };\nauto other() -> int { return static_cast<int>(E::B); }\n",
        },
        {"link-mismatch"},
    ),
    "a global with another type": (
        {
            "a.cpp": STRICT + "extern const long g;\nauto main() -> int { return static_cast<int>(g & 1); }\n",
            "b.cpp": STRICT + "extern const int g;\nconst int g = 1;\n",
        },
        {"link-mismatch"},
    ),
    "a C function with another type": (
        {
            "a.cpp": STRICT + 'extern "C" auto f(long x) -> int;\nauto main() -> int { return f(1); }\n',
            "b.cpp": STRICT + 'extern "C" auto f(const int &x) -> int;\nauto f(const int &x) -> int { return x; }\n',
        },
        {"link-mismatch", "unchecked-call"},
    ),
    "a function that does return": (
        {
            "a.cpp": STRICT + "[[noreturn]] auto stop() -> void;\nauto main() -> int { stop(); }\n",
            "b.cpp": STRICT + "auto stop() -> void {}\n",
        },
        {"link-mismatch"},
    ),
    "a Trusted definition": (
        {
            "a.cpp": STRICT + "auto f() -> int;\nauto main() -> int { return f(); }\n",
            "b.cpp": TRUSTED + "auto f() -> int { return 1; }\n",
        },
        set(),
    ),
    "special functions that the compiler writes in another file": (
        {
            "s.hpp": "#pragma once\n" + STRICT + "struct T { T(); ~T(); int x = 1; };\n",
            "a.cpp": '#include "s.hpp"\nAU_PROFILE(strict);\nauto main() -> int { const T t; return t.x; }\n',
            "b.cpp": '#include "s.hpp"\nAU_PROFILE(strict);\nT::T() = default;\nT::~T() = default;\n',
        },
        set(),
    ),
    "a definition that is nowhere": (
        {
            "a.cpp": STRICT + "auto f() -> int;\nauto main() -> int { return f(); }\n",
            "b.cpp": STRICT + "auto g() -> int { return 1; }\n",
        },
        {"not-linked"},
    ),
    "a class with trusted code in another file": (
        {
            "s.hpp": COUNTER,
            "a.cpp": '#include "s.hpp"\nAU_PROFILE(strict);\nauto main() -> int { const Counter c; c.hit(); go(c); return 0; }\n',
            "b.cpp": '#include "s.hpp"\nAU_PROFILE(strict);\nauto Counter::hit() const -> void { AU_TRUSTED("x") const_cast<long &>(n)++; }\n',
        },
        {"not-send"},
    ),
    "a class with checked code in another file": (
        {
            "s.hpp": COUNTER,
            "a.cpp": '#include "s.hpp"\nAU_PROFILE(strict);\nauto main() -> int { const Counter c; c.hit(); go(c); return 0; }\n',
            "b.cpp": '#include "s.hpp"\nAU_PROFILE(strict);\nauto Counter::hit() const -> void {}\n',
        },
        set(),
    ),
    "a class with a mark in one file": (
        {
            "a.cpp": STRICT + 'class AU_SYNC("x") C { int n = 0; };\nauto main() -> int { const C c; static_cast<void>(c); return 0; }\n',
            "b.cpp": STRICT + "class C { int n = 0; };\nauto f() -> void { const C c; static_cast<void>(c); }\n",
        },
        {"link-mismatch"},
    ),
    "a parameter that says less elsewhere": (
        {
            "a.cpp": STRICT + "auto f(const int &x) -> int;\nauto main() -> int { return f(1); }\n",
            "b.cpp": STRICT + "auto f(AU_NEEDS_SYNC const int &x) -> int { return x; }\n",
        },
        {"link-mismatch"},
    ),
    "a local static": (
        {"a.cpp": STRICT + "static auto five() -> int { return 5; }\n"
         "auto main() -> int { static const int n = five(); return n - 5; }\n"},
        None,
    ),
}


def pair(name):
    files = [HERE / f"{name}_a.cpp", HERE / f"{name}_b.cpp"]
    return name, PAIRS[name], run(["--compliance=off", *files, "--", *FLAGS, "-fno-exceptions"], ROOT)


def case(name):
    files, want = CASES[name]
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
        for f, text in files.items():
            (pathlib.Path(tmp) / f).write_text(text)
        cpp = [f for f in files if f.endswith(".cpp")]
        return name, want, run([*cpp, "--", *FLAGS, "-fno-exceptions", "-fno-rtti"], tmp)


def project(name, want, files, objects, links, options=()):
    """A project that Ninja builds. `objects` maps each object to its source and flags."""
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
        tmp = pathlib.Path(tmp).resolve()
        for f, text in files.items():
            (tmp / f).write_text(text)
        commands = [{"directory": str(tmp), "file": str(tmp / src), "output": o,
                     "arguments": ["clang++", "-fno-exceptions", *flags, "-fno-rtti", "-c", src, "-o", o]}
                    for o, (src, flags) in objects.items()]
        (tmp / "compile_commands.json").write_text(json.dumps(commands))
        rules = {"EXECUTABLE": "exe", "STATIC_LIBRARY": "a"}
        text = "rule CC\n  command = false\n" + "".join(f"rule CXX_{r}_LINKER__x\n  command = false\n" for r in rules)
        text += "".join(f"build {o}: CC {src}\n" for o, (src, _) in objects.items())
        text += "".join(f"build {t}: CXX_{'STATIC_LIBRARY' if t.endswith('.a') else 'EXECUTABLE'}_LINKER__x "
                        f"{' '.join(i)}\n" for t, i in links.items())
        (tmp / "build.ninja").write_text(text)
        return name, want, run([*options, "-p", ".", *sorted({s for s, _ in objects.values()})], tmp)


ONE = STRICT + "auto f() -> int;\nauto main() -> int { return f(); }\n"
TWO = {"a.cpp": ONE, "b.cpp": STRICT + "auto f() -> int { return 1; }\n", "c.cpp": STRICT + "auto f() -> long { return 1; }\n"}
OBJ = {"a.o": ("a.cpp", FLAGS), "b.o": ("b.cpp", FLAGS), "c.o": ("c.cpp", FLAGS), "m.o": ("m.cpp", FLAGS)}
TWO["m.cpp"] = STRICT + "auto f() -> long;\nauto main() -> int { return static_cast<int>(f()); }\n"


def old_code(flags, mark):
    """A program with a main() that catches exceptions, and a Strict file."""
    return ({"a.cpp": TRUSTED + "auto f() X-> int;\nauto main() noexcept -> int { try { return f(); } catch (...) { return 1; } }\n".replace("X", mark),
             "b.cpp": STRICT + f"auto f() {mark}-> int {{ return 1; }}\n"},
            {"a.o": ("a.cpp", [*FLAGS, "-fexceptions"]), "b.o": ("b.cpp", [*FLAGS, *flags])}, {"one": ["a.o", "b.o"]})


PROJECTS = [
    ("two programs that each agree", set(), TWO, OBJ, {"one": ["a.o", "b.o"], "two": ["m.o", "c.o"]}),
    ("a program with the wrong library", {"link-mismatch"}, TWO, OBJ,
     {"x.a": ["c.o"], "one": ["a.o", "x.a"], "two": ["m.o", "c.o"], "three": ["a.o", "b.o"]}),
    ("a file built without the checks", {"build-mismatch"},
     {"a.cpp": ONE, "b.cpp": TRUSTED + "auto f() -> int { return 1; }\n"},
     {"a.o": ("a.cpp", FLAGS), "b.o": ("b.cpp", BASE)}, {"one": ["a.o", "b.o"]}),
    ("exceptions in old code", {"exception-border"}, *old_code(["-fasynchronous-unwind-tables"], "")),
    ("exceptions in old code, without unwind tables", set(), *old_code(["-fno-asynchronous-unwind-tables"], "")),
    ("exceptions everywhere", {"exception-border"}, *old_code(["-fexceptions"], "")),
    ("exceptions everywhere, and noexcept", set(), *old_code(["-fexceptions"], "noexcept ")),
    ("one source built in two ways", {"link-mismatch"},
     {"a.cpp": ONE, "b.cpp": STRICT + "#ifdef LONG\nauto f() -> long { return 1; }\n#else\nauto f() -> int { return 1; }\n#endif\n"},
     {"a.o": ("a.cpp", FLAGS), "b1.o": ("b.cpp", FLAGS), "b2.o": ("b.cpp", [*FLAGS, "-DLONG"])},
     {"one": ["a.o", "b1.o"], "two": ["a.o", "b2.o"]}),
]

with concurrent.futures.ThreadPoolExecutor(4) as pool:
    jobs = [pool.submit(pair, n) for n in PAIRS] + [pool.submit(case, n) for n in CASES]
    if shutil.which("ninja"):
        jobs += [pool.submit(project, *p) for p in PROJECTS]
    else:
        print("skip projects: no ninja")
    for name, want, (code, found) in (j.result() for j in jobs):
        got = {r for r, _ in found}
        if want is None:  # Other rules may refuse it, but not the ones that compare files.
            ok = not got & {"init-order", "link-mismatch", "unchecked-global", "crash"}
        else:
            ok = got == want and code == (1 if want - {"not-linked", "not-instantiated"} else 0)
        print(f"{'ok  ' if ok else 'FAIL'} {name}")
        if not ok:
            bad.append(f"{name}: wanted {want}, got {code} {found}")

# One report for a file names every function that has to be noexcept.
border = ROOT / "tests/validator/strict/exception_border.cpp"
done = subprocess.run([TOOL, "check", "--json", border, "--", *FLAGS, "-fexceptions"], capture_output=True, text=True)
noted = {n["line"] for d in json.loads(done.stdout)["diagnostics"] if d["rule"] == "exception-border" for n in d["notes"]}
wanted = {n for n, line in enumerate(border.read_text().splitlines(), 1) if line.endswith("// noted")}
if noted != wanted or not wanted:
    bad.append(f"the notes of exception-border are for lines {sorted(noted)}, not {sorted(wanted)}")

with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    (pathlib.Path(tmp) / "a.cpp").write_text(ONE)
    code, _ = run(["--compliance=error", "a.cpp", "--", *FLAGS, "-fno-exceptions", "-fno-rtti"], tmp)
    if code != 1:
        bad.append("--compliance=error must fail for a definition that was not checked")

for b in bad:
    print(b)
sys.exit(bool(bad))
