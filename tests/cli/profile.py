#!/usr/bin/env python3
"""Checks `auxid profile` with a small CMake project: whether it finds the functions and lines that cost the most.

usage: profile.py <auxid-validator>
"""
import os
import pathlib
import re
import subprocess
import sys
import tempfile


VALIDATOR = pathlib.Path(sys.argv[1]).resolve()
TOOL = VALIDATOR.with_name("auxid" + VALIDATOR.suffix)
failures = []


def expect(name, ok, detail=""):
    if not ok:
        failures.append(f"{name}\n{detail[-3000:]}")


def run(cwd, *args, code=0):
    done = subprocess.run([TOOL, *args], capture_output=True, text=True, cwd=cwd, timeout=300)
    out = done.stdout + done.stderr
    expect(f"exit code of {args}", done.returncode == code, f"{done.returncode}\n{out}")
    return out


MAIN = """#include "other.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

namespace work
{
  template<typename T> __attribute__((noinline)) auto spin(T n) -> T
  {
    T x = 1;
    for (T i = 0; i < n; ++i)
      x = x * 31 + (x >> 7); // Here.
    return x;
  }

  __attribute__((noinline)) auto keep(int n) -> std::vector<std::string>
  {
    std::vector<std::string> v;
    v.reserve(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i)
      v.push_back(std::string(1000, 'a')); // Many.
    return v;
  }
} // namespace work

int main(int n, char **a)
{
  const std::string what = n > 1 ? a[1] : "";
  if (what == "wait")
    for (;;)
      usleep(10000);
  if (what == "crash")
    std::abort();
  if (what == "leave")
    _exit(0);
  if (what == "memory")
  {
    const auto big = work::keep(10000);
    for (int i = 0; i < 2000; ++i)
    {
      void *volatile p = std::malloc(10000); // Often, but never much.
      std::free(p);
    }
    std::printf("%zu\\n", big.size());
    return 0;
  }
  std::thread t([] { std::printf("%u\\n", work::spin(600000000U)); });
  std::printf("%u\\n", library_spin(300000000U)); // In a library.
  t.join();
  return 3;
}
"""
FILES = {
    "auxid.toml": '[project]\nname = "Slow"\n[libraries]\nexclude = ["other/"]\n',
    "CMakeLists.txt": "cmake_minimum_required(VERSION 3.28)\nproject(Slow CXX)\nset(CMAKE_CXX_STANDARD 20)\nfind_package(Threads REQUIRED)\n"
                      "add_library(other other/other.cpp)\ntarget_include_directories(other PUBLIC other)\n"
                      "add_executable(Slow src/main.cpp)\ntarget_link_libraries(Slow other Threads::Threads)\n",
    "other/other.hpp": "unsigned library_spin(unsigned n);\n",
    "other/other.cpp": '#include "other.hpp"\nunsigned library_spin(unsigned n)\n{\n  unsigned x = 1;\n  for (unsigned i = 0; i < n; ++i)\n'
                       "    x = x * 33 + (x >> 5);\n  return x;\n}\n",
    "src/main.cpp": MAIN,
}


def line_of(text):
    return next(i for i, l in enumerate(MAIN.split("\n"), 1) if text in l)


def share(out, text):
    """The first percentage on the first line that has this in it."""
    for l in out.splitlines():
        if text in l and (m := re.match(r" *([0-9.]+)%", l)):
            return float(m[1])
    return 0


if sys.platform == "win32":
    print("0 problems (not on Windows yet)")
    sys.exit()

with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    d = pathlib.Path(tmp).resolve() / "Slow"
    for name, text in FILES.items():
        (d / name).parent.mkdir(parents=True, exist_ok=True)
        (d / name).write_text(text)

    out = run(d / "src", "profile", "--agent")
    # Two parts of three are in the thread, and one in the library, which counts for the line that calls it.
    expect("functions", 45 < share(out, "work::spin") < 85 and "work::spin<unsigned int>  src/main.cpp:" in out, out)
    expect("lines", 45 < share(out, f"src/main.cpp:{line_of('// Here')}  ") + share(out, f"src/main.cpp:{line_of('// Here') - 1}  ") < 85, out)
    expect("a library", 15 < share(out, f"src/main.cpp:{line_of('// In a library')}  ") < 55 and "in library_spin" in out
           and "other/other.cpp" not in out, out)
    expect("the exit code of the program", "ended with exit code 3" in out, out)
    expect("no colors", "\x1b" not in out, out)

    out = run(d, "profile", "--memory", "--agent", "--", "memory")
    many = next((l for l in out.splitlines() if f"src/main.cpp:{line_of('// Many')}  " in l), "")
    expect("the peak", re.search(r"profile: (9\.[5-9]|1[01]\.[0-9]) MiB at the peak", out) and share(out, "work::keep") > 90, out)
    expect("memory of a line", share(many, "main.cpp") > 80 and "10000x" in many, out)
    often = out.split("allocate most often")[-1]
    expect("often", "10000x" in often and f"2000x  src/main.cpp:{line_of('// Often')}" in often, out)

    out = run(d, "profile", "--seconds=1", "--", "wait")
    expect("the end after some time", "It mostly waited" in out, out)
    expect("a crash", "crashed" in run(d, "profile", "--", "crash", code=2))
    expect("_exit", "_exit" in run(d, "profile", "--", "leave", code=2))
    run(d, "profile", "--seconds=x", code=2)
    expect("not for others", "no option" in run(d, "run", "--memory", code=2))
    # A library only has its tests.
    lists = d / "CMakeLists.txt"
    lists.write_text(lists.read_text().replace("(Slow src", "(TestSuite src").replace("(Slow other", "(TestSuite other"))
    expect("the tests of a library", "main.cpp" in run(d, "profile"))
    lists.write_text(FILES["CMakeLists.txt"])
    # The other commands have their own build.
    expect("run", "\n" in run(d, "run", "--release", code=3) and (d / "out/build/auxid/Release/Slow").exists())

print(f"{len(failures)} problems")
print("\n".join(failures))
sys.exit(bool(failures))
