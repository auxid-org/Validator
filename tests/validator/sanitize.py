#!/usr/bin/env python3
"""Checks that --sanitize finds what only shows when the code runs, in single files and in CMake projects.

usage: sanitize.py <auxid-validator>
"""
import json
import os
import pathlib
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
from common import CHECKED, CLANG, HARDENED, INCLUDE, ROOT, SDK, WINDOWS

TOOL = pathlib.Path(sys.argv[1]).resolve()
FLAGS = ["-std=c++20", "-fno-exceptions", INCLUDE, *HARDENED, *CHECKED]
FLAGS += SDK
START = "#include <auxid/validator.hpp>\n#include <memory>\n#include <thread>\n#include <vector>\nAU_PROFILE(strict);\n"

# All of these pass the other checks, because the mistake is in trusted code.
FREED = START + '''auto f() -> int
{
  int *p = nullptr;
  AU_TRUSTED("wrong on purpose")
  {
    p = new int(1);
    delete p;
    return *p;
  }
}
'''
OVERFLOW = START + '''auto f(int x) -> int
{
  return x + 1;
}
'''
RACE = START + '''int g_n = 0;
AU_TRUSTED("wrong on purpose") auto f() -> int
{
  std::thread a([] { ++g_n; });
  std::thread b([] { ++g_n; });
  a.join();
  b.join();
  return g_n;
}
'''
# One is right. The others forget that a call can fail, one of them only the second time, and one breaks its promise.
FAILS = START + '''#include <cstdlib>
#include <fcntl.h>
#include <unistd.h>
AU_TRUSTED("wrong on purpose") auto right() -> int
{
  int *p = static_cast<int *>(std::malloc(4));
  if (!p)
    return 1;
  std::free(p);
  return 0;
}
AU_TRUSTED("wrong on purpose") auto careless() -> void
{
  int *p = static_cast<int *>(std::malloc(4));
  *p = 5;
  std::free(p);
}
AU_TRUSTED("wrong on purpose") auto second() -> int
{
  int sum = 0;
  for (int i = 0; i < 2; ++i)
  {
    int *p = new (std::nothrow) int(i);
    if (!p && i == 0)
      return 0;
    sum += *p;
    delete p;
  }
  return sum;
}
AU_TRUSTED("wrong on purpose") auto size() -> int
{
  AU_ENSURES(r, r >= 0);
  const int f = ::open("/dev/null", O_RDONLY);
  if (f < 0)
    return -1;
  ::close(f);
  return 0;
}
AU_TRUSTED("wrong on purpose") auto f(int) -> int
{
  careless();
  return right() + second() + size();
}
'''
# Each step is atomic, but not all of them together. Only seen if one thread waits in the middle.
LOST = START + '''#include <atomic>
AU_TRUSTED("wrong on purpose") auto f() -> int
{
  static std::atomic<int> n = 0;
  const auto add = [] {
    const int old = n.load();
    if (old >= 0)
      n.store(old + 1);
  };
  std::thread a(add);
  std::thread b(add);
  a.join();
  b.join();
  return n;
}
'''
# A race that only happens if one thread looks while the other one works.
RARE = START + '''#include <atomic>
AU_TRUSTED("wrong on purpose") auto f() -> int
{
  static std::atomic<int> state = 0;
  static int data = 0;
  for (int i = 0; i < 20; ++i)
  {
    std::thread a([] {
      state.store(1);
      if (state.load() == 1)
        data = 1;
      state.store(2);
    });
    std::thread b([] {
      if (state.load() == 1)
        data = 2;
    });
    a.join();
    b.join();
  }
  return data;
}
'''
ENDS = "\nAU_TRUSTED(\"the program\") auto main() -> int { return f() == 2 ? 0 : 1; }\n"
RETRIES = START + '''#include <cstdlib>
AU_TRUSTED("tries again") auto f() -> int
{
  static bool failed = false;
  int tries = 0;
  do
  {
    void *p = failed ? nullptr : std::malloc(4);
    failed = !p;
    std::free(p);
  } while (failed && ++tries < 3);
  return tries;
}
'''
CLEAN = START + '''auto f() -> int
{
  std::vector<int> v(3);
  return v[2];
}
'''
# The memory is fine in both, so only the runtime checks notice.
REQUIRES = START + '''class Text
{
public:
  AU_NEEDS_TRUSTED("i is below 4") AU_TRUSTED("the caller promises it") auto at(int i) const -> char
  {
    AU_REQUIRES(i < 4);
    return m_text[i];
  }

private:
  char m_text[8] = "abc";
};
auto f(const Text &t, int i) -> int
{
  AU_TRUSTED("wrong on purpose")
  {
    return t.at(i);
  }
}
'''
ASSERTS = START + '''auto f(int x) -> int
{
  const int y = x / 2;
  AU_ASSERT(y * 2 == x);
  return y;
}
'''
# Changes its parameter, so the promise has to remember what it was.
ENSURES = START + '''auto f(int x) -> int
{
  AU_ENSURES(r, r > x);
  if (x == 7)
    return x;
  x += 1;
  return x;
}
'''
# Every kind of function that can be changed so that AU_ENSURES is checked.
PROMISES = (ROOT / "tests/validator/promises/good.cpp").read_text()
INVARIANTS = (ROOT / "tests/validator/promises/invariants.cpp").read_text()
# Wrong from the second call on, and seen when it returns.
INVARIANT = START + """class Count
{
  int m_n = 0;
  AU_INVARIANT(m_n < 2);

public:
  auto add() -> void
  {
    ++m_n;
  }
  auto get() const -> int { return m_n; }
};
auto f(int times) -> int
{
  Count c;
  for (int i = 0; i < times; ++i)
    c.add();
  return c.get();
}
"""
INVARIANT_LEFT = START + """class Node
{
  int m_n = 0;
  AU_INVARIANT(m_n == 0);

public:
  AU_TRUSTED("made with new") auto release() -> void
  {
    delete this;
  }
};
AU_TRUSTED("a test") auto f() -> int
{
  (new Node())->release();
  return 1;
}
"""
UNCHECKED = START + """auto f(int x) -> int
{
  AU_ENSURES(r, r > 0);
  return x;
}
AU_TRUSTED("makes a pointer that is not moved out") auto g(std::unique_ptr<int> p) -> int
{
  AU_ENSURES(r, r == *p);
  return 1;
}
AU_TRUSTED("old style") int h(int x)
{
  AU_ENSURES(r, r > x);
  return x;
}
"""
# Cannot be moved out of the function that checks it, so the program is built without that check.
IMMOVABLE = START + """struct Fixed
{
  explicit Fixed(int n) : x(n) {}
  Fixed(const Fixed &) = delete;
  auto operator=(const Fixed &) -> Fixed & = delete;
  int x;
};
auto make(int n) -> Fixed
{
  AU_ENSURES(r, r.x == n);
  return Fixed(n);
}
"""
MAIN = "\nAU_TRUSTED(\"the program\") auto main() -> int\n{\n  return %s == 12345;\n}\n"
MAX = "f(2147483647)"

CMAKE = '''cmake_minimum_required(VERSION 3.28)
project(p CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
enable_testing()
option(EXTRA "" OFF)
if(EXTRA)
  add_compile_definitions(EXTRA=1)
endif()
add_executable(t a.cpp)
target_include_directories(t PRIVATE "%s/include")
%s
'''
TEST = "add_test(NAME t COMMAND t)"
HIDDEN = """file(WRITE "${CMAKE_BINARY_DIR}/quiet.cmake" "execute_process(COMMAND \\${PROGRAM} OUTPUT_QUIET ERROR_QUIET)")
add_test(NAME t COMMAND ${CMAKE_COMMAND} -DPROGRAM=$<TARGET_FILE:t> -P "${CMAKE_BINARY_DIR}/quiet.cmake")"""

failures = []


def tool(args, cwd, env=None):
    return subprocess.run([TOOL, "check", "--compliance=off", *args], capture_output=True, text=True, cwd=cwd, env={**os.environ, **(env or {})})


def judge(name, done, code, wanted, place=None):
    out = done.stdout + done.stderr
    if done.returncode != code or wanted not in out or (place and place not in out):
        failures.append(f"{name}: exit {done.returncode} instead of {code}, or no '{wanted}' at '{place}'\n{out[-1500:]}")


def file_case(name, source, option, code, wanted, place=None):
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
        temporary = pathlib.Path(d) / "tmp"
        temporary.mkdir()
        (pathlib.Path(d) / "a.cpp").write_text(source)
        done = tool([*option, "a.cpp", "--", *FLAGS], d, dict.fromkeys(["TMPDIR", "TMP", "TEMP"], str(temporary)))
        judge(name, done, code, wanted, place)
        if left := [p.name for p in temporary.iterdir() if p.name.startswith("auxid")]:
            failures.append(f"{name}: left {left} behind")


def project_case(name, source, rest, option, code, wanted, place=None, keep=False, folder="with spaces, ü and 日本"):
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
        root = pathlib.Path(d).resolve() / folder
        root.mkdir()
        (root / "a.cpp").write_text(source)
        (root / "CMakeLists.txt").write_text(CMAKE % (ROOT.as_posix(), rest))
        made = subprocess.run(["cmake", "-S", root, "-B", root / "b", "-G", "Ninja", f"-DCMAKE_CXX_COMPILER={CLANG}",
                               "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON", "-DCMAKE_BUILD_TYPE=Debug",
                               "-DCMAKE_CXX_FLAGS=-D__auxid_validator__ -fno-exceptions " + " ".join([*HARDENED, *CHECKED])], capture_output=True, text=True, errors="replace")
        if made.returncode:
            failures.append(f"{name}: {made.stderr}")
            return
        before = sorted(p.name for p in root.iterdir())
        option = [o.replace("KEEP", str(root / "kept")) for o in option]
        done = tool([*option, "-p", "b", "a.cpp"], root)
        judge(name, done, code, wanted, place)
        if keep:
            judge(name + ", again", tool([*option, "-p", "b", "a.cpp"], root), code, wanted, place)
            if not (root / "kept").is_dir():
                failures.append(f"{name}: the directory was not kept")
        elif before != sorted(p.name for p in root.iterdir()):
            failures.append(f"{name}: changed the project")


def json_case():
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
        (pathlib.Path(d) / "a.cpp").write_text(FREED + MAIN % "f()")
        found = json.loads(tool(["--json", "--sanitize", "a.cpp", "--", *FLAGS], d).stdout)["diagnostics"]
        if [(f["rule"], f["line"], len(f["notes"])) for f in found] != [("sanitizer", 13, 2)]:
            failures.append(f"json: {found}")


ON = ["--sanitize", "--inputs=0"]  # That has a suite of its own.
F = (file_case,)
P = (project_case,)
CASES = [
    (*F, "not asked for", FREED + MAIN % "f()", [], 0, "0 errors"),
    (*F, "switched off", FREED + MAIN % "f()", ["--sanitize=off"], 0, "0 errors"),
    (*F, "freed memory", FREED + MAIN % "f()", ON, 1, "heap-use-after-free", "a.cpp:13"),
    (*F, "overflow", OVERFLOW + MAIN % MAX, ON, 1, "signed integer overflow", "a.cpp:8"),
    (*F, "overflow that does not happen", OVERFLOW + MAIN % "f(1)", ON, 0, "the program ran, 0 problems"),
    # The program is built to stop at it anyway, and here it says why.
    (*F, "overflow, but only address", OVERFLOW + MAIN % MAX, ["--sanitize=address"], 1, "signed integer overflow", "a.cpp:8"),
    (*F, "race", RACE + MAIN % "f()", ["--sanitize=thread"], 1, "data race", "a.cpp:"),
    (*F, "race, and both kinds", RACE + MAIN % "f()", ["--sanitize=address,thread"], 1, "sanitizers (thread)", "sanitizers (address)"),
    (*F, "clean", CLEAN + MAIN % "f()", ON, 0, "0 problems"),
    (*F, "no main", CLEAN, ON, 2, "could not be built into one program"),
    (*F, "unknown name", CLEAN + MAIN % "f()", ["--sanitize=adress"], 2, "does not know 'adress'"),
    (*F, "never ends", CLEAN + MAIN % "1 == 1 && [] { while (true) {} return 1; }()", [*ON, "--sanitize-timeout=2"], 1, "ended with an error"),
    (*P, "project", FREED + MAIN % "f()", TEST, ON, 1, "heap-use-after-free", "a.cpp:13"),
    (*P, "project, report hidden by the test", FREED + MAIN % "f()", HIDDEN, ON, 1, "heap-use-after-free", "a.cpp:13"),
    (*P, "clean project", CLEAN + MAIN % "f()", TEST, ON, 0, "1 tests ran, 0 problems"),
    (*P, "project without tests", CLEAN + MAIN % "f()", "", ON, 1, "no tests"),
    (*P, "failing test", CLEAN + "\nAU_TRUSTED(\"the program\") auto main() -> int { return 3; }\n", TEST, ON, 1, "although it reports nothing: t"),
    (*P, "failing test, both kinds", CLEAN + "\nAU_TRUSTED(\"the program\") auto main() -> int { return 3; }\n", TEST, ["--sanitize=address,thread"], 1,
     "sanitizers (thread): 1 tests ran, 1 problems", "sanitizers (address): 1 tests ran, 1 problems"),
    (*P, "skipped test", CLEAN + MAIN % "f()", TEST + "\nadd_test(NAME bad COMMAND ${CMAKE_COMMAND} -E false)", [*ON, "--sanitize-ctest=--exclude-regex=bad"], 0,
     "1 tests ran, 0 problems"),
    (*F, "requirement", REQUIRES + MAIN % "f(Text(), 5)", ON, 1, "AU_REQUIRES failed: i < 4 [runtime]", "a.cpp:11"),
    (*F, "requirement, caller", REQUIRES + MAIN % "f(Text(), 5)", ON, 1, "called from here", "a.cpp:22"),
    (*F, "requirement that holds", REQUIRES + MAIN % "f(Text(), 3)", ON, 0, "0 errors"),
    (*F, "assertion", ASSERTS + MAIN % "f(3)", ON, 1, "AU_ASSERT failed: y * 2 == x [runtime]", "a.cpp:9"),
    (*P, "requirement in a project", REQUIRES + MAIN % "f(Text(), 5)", TEST, ON, 1, "called from here", "a.cpp:22"),
    (*P, "requirement, hidden by the test", REQUIRES + MAIN % "f(Text(), 5)", HIDDEN.replace("ERROR_QUIET)", "ERROR_QUIET COMMAND_ERROR_IS_FATAL ANY)"), ON, 1, "AU_REQUIRES failed: i < 4 [runtime]", "a.cpp:11"),
    (*P, "panic that a test wants", REQUIRES + MAIN % "f(Text(), 5)", HIDDEN, ON, 0, "0 problems, and 1 runtime checks failed in tests that passed"),
    (*F, "promise", ENSURES + MAIN % "f(7)", ON, 1, "AU_ENSURES failed: r > x [runtime]", "a.cpp:8"),
    (*F, "promise, caller", ENSURES + MAIN % "f(7)", ON, 1, "called from here", "a.cpp:17"),
    (*F, "promise that no test breaks", ENSURES + MAIN % "f(8)", ["--sanitize"], 1, "because f(7) returns 7", "a.cpp:8"),
    (*F, "failing calls", FAILS + MAIN % "f(1)", [*ON, "--failures=20"], 1, "failures: 4 calls that can fail reached, 5 of 5 runs with one failing done, 3 problems", "a.cpp:19"),
    (*F, "failing call, the second time", FAILS + MAIN % "f(1)", [*ON, "--failures=20"], 1, "when this new (nothrow) fails, call 2 of it", "a.cpp:28"),
    (*F, "failing call, broken promise", FAILS + MAIN % "f(1)", [*ON, "--failures=20"], 1, "AU_ENSURES failed: r >= 0 [runtime]", "a.cpp:38"),
    (*F, "failing calls, not asked for", FAILS + MAIN % "f(1)", ON, 0, "ran, 0 problems"),
    (*F, "failing calls, only some", FAILS + MAIN % "f(1)", [*ON, "--failures=1"], 0, "1 of 5 runs"),
    (*F, "failing calls, but none can", CLEAN + MAIN % "f()", [*ON, "--failures=5"], 0, "the files have none that can"),
    (*F, "failing call, tried again", RETRIES + MAIN % "f()", [*ON, "--failures=5", "--sanitize-timeout=5"], 0, "0 problems"),
    (*F, "failing call that never ends", RETRIES.replace("++tries < 3", "true") + MAIN % "f()", [*ON, "--failures=5", "--sanitize-timeout=5"], 0, "the tests do not end if this malloc fails", "a.cpp:13:1: warning"),
    # With bad luck, these two already fail in the usual order.
    (*F, "lost update", LOST + ENDS, ["--orders=60", "--inputs=0"], 1, "with an error w"),
    (*F, "no lost update", LOST.replace("n.store(old + 1)", "++n") + ENDS, ["--orders=10", "--inputs=0"], 0, "orders: the tests ran 10 times more with threads in other orders, 0 new problems"),
    (*P, "lost update in a project", LOST + ENDS, TEST, ["--orders=60", "--inputs=0"], 1, "these tests fail w"),
    (*F, "rare race", RARE + MAIN % "f()", ["--orders=60", "--inputs=0"], 1, "data race"),
    (*F, "orders and the other sanitizers", LOST.replace("n.store(old + 1)", "++n") + ENDS, ["--sanitize", "--orders=1", "--inputs=0"], 0, "sanitizers (address,undefined): the program ran", "orders: "),
    (*P, "failing calls in a project", FAILS + MAIN % "f(1)", TEST, [*ON, "--failures=20"], 1, "3 problems", "a.cpp:19"),
    (*F, "promise that holds", ENSURES + MAIN % "f(8)", ON, 0, "0 errors"),
    (*F, "promises of all kinds", PROMISES, ON, 0, "ran, 0 problems\n1 file"),
    (*F, "requirement that nothing checks", REQUIRES.replace("    AU_REQUIRES(i < 4);\n", "\n") + MAIN % "f(Text(), 3)", ON, 0, "nothing checks while running that 'i is below 4'", "a.cpp:9:"),
    (*F, "invariant", INVARIANT + MAIN % "f(2)", ON, 1, "AU_INVARIANT failed: m_n < 2 [runtime]", "a.cpp:9"),
    (*F, "invariant, which function", INVARIANT + MAIN % "f(2)", ON, 1, "after this function", "a.cpp:13"),
    (*F, "invariant that holds", INVARIANT + MAIN % "f(1)", ON, 0, "0 errors"),
    (*F, "invariants of all kinds", INVARIANTS, ON, 0, "ran, 0 problems"),
    (*F, "invariants of all kinds, one broken", INVARIANTS.replace("m_high += n;", "m_high -= 9 * n;"), ON, 1, "AU_INVARIANT failed: m_low <= m_high [runtime]", "a.cpp:16"),
    (*F, "invariant of an object that is gone", INVARIANT_LEFT + MAIN % "f()", ON, 0, "it deletes its object", "a.cpp:12:1: warning"),
    (*P, "invariant in a project", INVARIANT + MAIN % "f(2)", TEST, ON, 1, "AU_INVARIANT failed: m_n < 2 [runtime]", "a.cpp:9"),
    (*F, "promise, wrong memory use in the same function", ENSURES.replace("x += 1;", "AU_TRUSTED(\"wrong\") { int *p = new int(x); delete p; x = *p; }") + MAIN % "f(1)", ON, 1, "heap-use-after-free", "a.cpp:11"),
    (*F, "promise that cannot be checked", UNCHECKED + MAIN % "f(1)", ON, 0, "'p' cannot be copied", "a.cpp:13:1: warning"),
    (*F, "promise with an old return type", UNCHECKED + MAIN % "f(1)", ON, 0, "trailing return type", "a.cpp:18:1: warning"),
    (*F, "promise that does not build", IMMOVABLE + MAIN % "make(1).x", ON, 0, "AU_ENSURES and AU_INVARIANT were not checked while running"),
    (*P, "promise in a project", ENSURES + MAIN % "f(7)", TEST, ON, 1, "AU_ENSURES failed: r > x [runtime]", "a.cpp:8"),
    (*P, "extra argument", CLEAN + "#ifndef EXTRA\n#error EXTRA is off\n#endif\n".replace("error", "warning") + "\nAU_TRUSTED(\"x\") auto main() -> int\n{\n#ifdef EXTRA\n  return 0;\n#else\n  return 1;\n#endif\n}\n",
     TEST, [*ON, "--sanitize-cmake=-DEXTRA=ON"], 0, "1 tests ran, 0 problems"),
    (*P, "kept directory", FREED + MAIN % "f()", TEST, [*ON, "--sanitize-dir=KEEP"], 1, "heap-use-after-free", "a.cpp:13", True, "with spaces"),
    (*P, "directory that is not there yet", FAILS + MAIN % "f(1)", TEST, [*ON, "--failures=1", "--sanitize-dir=KEEP"], 0, "1 of 5 runs", None, True),
    (*P, "does not build", CLEAN + "#ifndef __auxid_validator__\n#error no\n#endif\n" + MAIN % "f()", TEST, ON, 2, "could not be built with sanitizers"),
    (json_case,),
]
if WINDOWS:  # It has no ThreadSanitizer.
    CASES = [c for c in CASES if not any("thread" in o for a in c if isinstance(a, list) for o in a)]
    CASES.append((*P, "unreadable directory", CLEAN + MAIN % "f()", TEST, [*ON, "--sanitize-dir=KEEP"], 2, "plain ASCII", None, False, "ü"))
    # These replace functions of the system, which works another way there. FAILS needs unistd.h.
    CASES = [c for c in CASES if not any(FAILS in x for x in c if isinstance(x, str)) and not any(o.startswith(("--failures", "--orders")) for a in c if isinstance(a, list) for o in a)]
    CASES.append((*F, "no failing calls", CLEAN + MAIN % "f()", [*ON, "--failures=5"], 2, "do not work on Windows yet"))
    CASES.append((*F, "no other orders", CLEAN + MAIN % "f()", ["--orders=5"], 2, "do not work on Windows yet"))
    CASES.append((*F, "no such sanitizer", CLEAN + MAIN % "f()", ["--sanitize=thread"], 2, "does not work on Windows"))
# On a busy machine, threads hardly ever run at the same time, so --orders finds little. These run by themselves.
ALONE = [c for c in CASES if any(o.startswith("--orders") for a in c if isinstance(a, list) for o in a)]
with ThreadPoolExecutor(6) as pool:
    for done in [pool.submit(c[0], *c[1:]) for c in CASES if c not in ALONE]:
        done.result()
for c in ALONE:
    before = len(failures)
    c[0](*c[1:])
    # Few orders show the mistake, and other programs can be in the way. What has to find one may look twice.
    if len(failures) > before and 1 in c:
        del failures[before:]
        c[0](*c[1:])
print(f"{len(CASES)} cases, {len(failures)} problems")
print("\n".join(failures))
sys.exit(bool(failures))
