#!/usr/bin/env python3
"""Checks `auxid build`, `test` and `run` with small CMake projects. cli.py does it with the real Auxid.

usage: build.py <auxid-validator>
"""
import json
import os
import pathlib
import platform
import subprocess
import sys
import tempfile


VALIDATOR = pathlib.Path(sys.argv[1]).resolve()
TOOL = VALIDATOR.with_name("auxid" + VALIDATOR.suffix)
failures = []


EXE = ".exe" if sys.platform == "win32" else ""


def expect(name, ok, detail=""):
    if not ok:
        failures.append(f"{name}\n{detail[-3000:]}")


def run(cwd, *args, code=0, **variables):
    done = subprocess.run([TOOL, *args], capture_output=True, text=True, cwd=cwd, env={**os.environ, **variables})
    out = done.stdout + done.stderr
    expect(f"exit code of {args}", done.returncode == code, f"{done.returncode}\n{out}")
    return out


CMAKE = """cmake_minimum_required(VERSION 3.28)
project(Small CXX)
set(CMAKE_CXX_STANDARD 20)
add_subdirectory(other)
add_library(code src/code.cpp)
target_compile_options(code PRIVATE -Wall)
add_executable(Small src/main.cpp)
target_link_libraries(Small code other)
add_executable(second src/second.cpp)
enable_testing()
add_test(NAME alpha COMMAND second)
add_test(NAME beta COMMAND second bad)
set_tests_properties(beta PROPERTIES DISABLED ${NO_BETA})
"""
FILES = {
    "auxid.toml": '[project]\nname = "Small"\n[libraries]\nexclude = ["other/"]\n[build]\ncmake = ["-DNO_BETA=ON"]\n',
    "CMakeLists.txt": CMAKE,
    "other/CMakeLists.txt": "add_library(other other.cpp)\ntarget_compile_options(other PRIVATE -Wall)\nadd_executable(tool tool.cpp)\n",
    "other/other.cpp": "static int unused_there() { return 1; }\nint other() { return 0; }\n",
    "other/tool.cpp": "int main() {}\n",
    "src/code.hpp": "int twice(int x);\n",
    "src/code.cpp": '#include "code.hpp"\nint twice(int x) { return 2 * x; }\n',
    "src/main.cpp": '#include "code.hpp"\n#include <cstdio>\n#include <cstdlib>\n#include <filesystem>\n'
                    "int main(int n, char **a)\n{\n"
                    # Otherwise a debug build opens a window and waits. A project with Auxid does not need this.
                    "#ifdef _WIN32\n  _set_abort_behavior(0, _WRITE_ABORT_MSG);\n#endif\n"
                    '  if (n > 1 && a[1][0] == \'!\')\n    std::abort();\n'
                    '  std::printf("%d %s %s\\n", twice(n), n > 1 ? a[n - 1] : "-", std::filesystem::current_path().filename().string().c_str());\n'
                    "#ifdef NDEBUG\n  std::puts(\"release\");\n#endif\n  return n - 1;\n}\n",
    "src/second.cpp": '#include <cstdio>\nint main(int n, char **)\n{\n  std::puts("it says this");\n  return n - 1;\n}\n',
}


def make(d):
    for name, text in FILES.items():
        (d / name).parent.mkdir(parents=True, exist_ok=True)
        (d / name).write_text(text)


with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    d = pathlib.Path(tmp).resolve() / "Small"
    make(d)

    # Without presets.
    out = run(d, "build", "--agent")
    expect("build", out.startswith("build: PASSED\n") and f"/Debug/Small{EXE}\n" in out and f"/Debug/second{EXE}\n" in out and "tool" not in out
           and "unused_there" not in out, out)
    out = run(d / "src", "run", "--", "--release", "last", code=2)
    expect("run gives arguments, from the folder of the person", out == "6 last src\n", out)
    out = run(d, "run", "--release")
    expect("a release", out == "2 - Small\nrelease\n", out)
    expect("another program", run(d, "run", "second") == "it says this\n")
    out = run(d, "run", "third", code=2)
    expect("no such program", "There are Small, second." in out or "There are second, Small." in out, out)
    if EXE:
        run(d, "run", "--", "!", code=3)  # On Windows, this is how abort() ends a program.
    else:
        out = run(d, "run", "--", "!", code=134)
        expect("a crash", "crashed" in out and "auxid debug why out/build/auxid/Debug/Small !" in out, out)
    expect("an option of the program", "come after --" in run(d, "run", "--verbose", code=2))
    out = run(d, "build", "second")
    expect("one target", "second" in out and "Small" not in out, out)

    # Tests.
    out = run(d, "test")
    expect("tests", out == "not run: beta\nPASSED: 1 passed, 0 failed\n", out)
    (d / "auxid.toml").write_text(FILES["auxid.toml"].replace("ON", "OFF"))
    out = run(d, "test", "--agent", code=1)
    expect("other settings, and a failed test", out == "failed beta: Failed\n  it says this\nwarning: nothing in tests/cases says "
           "what Small should print. 'auxid help cases' shows how\ntests: FAILED, 1 passed, 1 failed\n", out)
    expect("one test", run(d, "test", "alpha", "--agent") == "tests: PASSED, 1 passed, 0 failed\n")
    expect("no such test", "there is no test with 'gamma'" in run(d, "test", "gamma", code=2))
    expect("options of CTest", "1 passed, 0 failed" in run(d, "test", "--", "-E", "beta"))

    # What goes wrong. Everything is reported at once, and only what somebody here can change.
    (d / "src/code.cpp").write_text('#include "code.hpp"\nstatic int unused_here() { return 1; }\nint twice(int x) { return 2 * x; }\n')
    out = run(d / "src", "build", "--agent")
    expect("a warning", out.startswith("code.cpp:2:12 warning: unused function 'unused_here'") and "build: PASSED" in out, out)
    (d / "src/code.cpp").write_text('#include "code.hpp"\n\nint twice(int x) { return 2 * y; }\n')
    (d / "src/second.cpp").write_text("int main() { return none; }\n")
    out = run(d / "src", "build", "--agent", code=1)
    lines = sorted(out.splitlines())
    expect("errors", len(lines) == 3 and "build: FAILED, 2 errors" in lines and lines[1].startswith("code.cpp:3:31 error: ") and lines[2].startswith("second.cpp:1:21 error: "), out)
    out = run(d, "build", code=1)
    expect("errors for people", "src/code.cpp:3:31: error: " in out and "return 2 * y;" in out and "^" in out and "generated" not in out
           and "FAILED:" in out and "ninja" not in out and "-c " not in out, out)
    expect("nothing runs then", "it does not compile" in run(d, "run", code=1) and "it does not compile" in run(d, "test", code=1))
    make(d)
    (d / "src/code.cpp").write_text('#include "code.hpp"\n#error no\n#include "nowhere.hpp"\n')
    out = run(d, "build", "--agent", code=1)
    expect("a fatal error", "src/code.cpp:3:10 error: 'nowhere.hpp' file not found" in out, out)
    (d / "src/code.cpp").write_text("int nothing() { return 0; }\n")
    out = run(d, "build", "--agent", code=1)
    expect("the linker", "twice" in out and "build: FAILED\n" in out, out)
    make(d)
    (d / "CMakeLists.txt").write_text(CMAKE + "nonsense()\n")
    out = run(d, "build", "--agent", code=1)
    expect("CMake, again", 'Unknown CMake command "nonsense"' in out, out)
    (d / "auxid.toml").write_text(FILES["auxid.toml"].replace("ON", "0"))
    out = run(d, "build", "--agent", code=2)
    expect("CMake, first", 'Unknown CMake command "nonsense"' in out and "could not be configured" in out, out)
    make(d)
    run(d, "build")
    (d / "CMakeLists.txt").write_text(CMAKE + "add_executable(third src/second.cpp)\n")
    expect("a new program", run(d, "run", "third") == "it says this\n")
    make(d)

    # Presets: the one for this computer, the one of the project before that of a library, and others by name.
    cpu = "arm64" if platform.machine() in ("arm64", "aarch64") else "x64"
    here = f"{cpu}-{ {'darwin': 'darwin', 'win32': 'windows-clang'}.get(sys.platform, 'linux')}"
    preset = lambda name: {"name": name, "generator": "Ninja Multi-Config", "binaryDir": f"${{sourceDir}}/made/{name}",
                           "cacheVariables": {"NO_BETA": "ON"}}
    (d / "CMakePresets.json").write_text(json.dumps({"version": 4, "configurePresets": [
        preset(f"Small-{here}-shared"), preset(f"Small-{here}"), preset(here), preset("Small-mips-plan9")]}))
    out = run(d, "build", "--agent")
    expect("the preset", f"  made/Small-{here}/Debug/Small{EXE}\n" in out, out)
    expect("another preset", f"  made/{here}/Debug/Small{EXE}\n" in run(d, "build", f"--preset={here}"))
    expect("a target", f"  made/Small-mips-plan9/Release/Small{EXE}\n" in run(d, "build", "--target=mips-plan9", "--release"))
    expect("no such target", "there is no preset for z80" in run(d, "build", "--target=z80", code=2))
    run(d, "build", "--preset=none", code=2)
    (d / "CMakePresets.json").write_text("{")
    out = run(d, "build", code=2)
    expect("broken presets", "cannot read the presets: " in out and "CMakePresets.json" in out, out)
    (d / "CMakePresets.json").unlink()

    # A build directory that somebody else made, with only one configuration.
    subprocess.run(["cmake", "-S", d, "-B", d / "mine", "-G", "Ninja", "-DNO_BETA=ON", "-DCMAKE_BUILD_TYPE=Release"], check=True, capture_output=True)
    (d / "auxid.toml").write_text('[project]\nname = "Small"\n[build]\ndirectory = "mine"\n')
    out = run(d, "build", "--agent")
    expect("a directory", f"  mine/Small{EXE}\n" in out, out)
    expect("run it from there", "release" in run(d, "run"))
    expect("test it from there", "1 passed" in run(d, "test"))
    expect("no choice", "no choice" in run(d, "build", "--target=x", code=2))
    (d / "auxid.toml").write_text('[build]\ndirectory = "nowhere"\n')
    expect("no such directory", "was not made by CMake" in run(d, "build", code=2))

    empty = d.parent / "empty"
    empty.mkdir()
    expect("no project", "there is no CMakeLists.txt" in run(empty, "build", code=2))
    expect("help", all("usage: auxid build" in run(empty, c, "--help") for c in ("build", "test", "run")))
    expect("a typing mistake", "Did you mean 'build'?" in run(empty, "biuld", code=2))

print(f"{len(failures)} problems")
print("\n".join(failures))
sys.exit(bool(failures))
