#!/usr/bin/env python3
"""Checks what the validator knows beyond one compile_commands.json: the modules of an installed library, what a custom command
compiles, and several build directories at once."""
import pathlib
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
from common import CHECKED, CLANG, EXE, HARDENED, INCLUDE, SDK

TOOL = pathlib.Path(sys.argv[1])
FLAGS = " ".join(f'"{f}"' if " " in str(f) else str(f) for f in ["-fno-exceptions", "-fno-rtti", *HARDENED, *CHECKED, INCLUDE, *SDK])
HEAD = "#include <auxid/validator.hpp>\nAU_PROFILE(strict);\n"
CMAKE = "cmake_minimum_required(VERSION 3.28)\nset(CMAKE_CXX_STANDARD 20)\nset(CMAKE_CXX_EXTENSIONS OFF)\nset(CMAKE_EXPORT_COMPILE_COMMANDS ON)\n"
# The mistake is only visible with the lifetimes that are in the library's module.
USE = """auto f() -> int
{
  const int *p = nullptr;
  const int x = 1;
  {
    const int y = 2;
    p = &pick(y, x);
  }
  return *p;
}
"""
FILES = {
    "lib/CMakeLists.txt": CMAKE + """project(shapes CXX)
add_library(shapes)
target_compile_features(shapes PUBLIC cxx_std_20)
target_sources(shapes PUBLIC FILE_SET CXX_MODULES FILES shapes.cppm)
install(TARGETS shapes EXPORT shapes FILE_SET CXX_MODULES DESTINATION modules)
install(EXPORT shapes FILE shapes-config.cmake DESTINATION cmake CXX_MODULES_DIRECTORY m)
""",
    "lib/shapes.cppm": "module;\n#include <auxid/validator.hpp>\nexport module shapes;\nAU_PROFILE(strict);\n"
                       "export auto pick(const int &AU_IN(a) x, const int &y) -> const int &AU_IN(a) { return y > 1 ? x : x; }\n",
    "app/CMakeLists.txt": CMAKE + "project(app CXX)\nfind_package(shapes REQUIRED PATHS ${LIB}/cmake NO_DEFAULT_PATH)\nadd_library(app use.cpp)\ntarget_link_libraries(app shapes)\n",
    "app/use.cpp": HEAD.replace("\nAU_PROFILE", "\nimport shapes;\nAU_PROFILE") + USE,
    "other/CMakeLists.txt": CMAKE + """project(other CXX)
separate_arguments(FLAGS NATIVE_COMMAND "${CMAKE_CXX_FLAGS}")
add_library(other other.cpp)
add_custom_command(OUTPUT own.o DEPENDS own.cpp COMMAND ${CMAKE_CXX_COMPILER} -std=c++20 ${FLAGS} -DOWN=1 -c ${CMAKE_CURRENT_SOURCE_DIR}/own.cpp -o own.o)
add_custom_target(own ALL DEPENDS own.o)
""",
    "other/other.cpp": HEAD + "auto other() -> int { return 1; }\n",
    "other/own.cpp": HEAD + "static_assert(OWN == 1);\nauto own(const int *p) -> int { return *p; }\n",
}
bad = False


def expect(name, ok, detail=""):
    global bad
    bad |= not ok
    print(("ok: " if ok else "FAIL: ") + name + ("" if ok else f"\n{detail}"))


if not shutil.which("ninja"):
    print("skipped: there is no ninja")
    sys.exit(0)

with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    here = pathlib.Path(tmp).resolve()
    for name, text in FILES.items():
        (here / name).parent.mkdir(exist_ok=True)
        (here / name).write_text(text)

    def run(*args):
        return subprocess.run([str(a) for a in args], cwd=here, capture_output=True, text=True)

    def configure(name, *more):
        done = run("cmake", "-G", "Ninja", "-S", name, "-B", f"b-{name}", f"-DCMAKE_CXX_COMPILER={CLANG}", f"-DCMAKE_CXX_FLAGS={FLAGS}", "-DCMAKE_BUILD_TYPE=Release", *more)
        expect(f"{name} configures", done.returncode == 0, done.stdout + done.stderr)

    def check(*args):
        done = run(TOOL, "check", "--compliance=off", *args)
        return done.returncode, done.stdout + done.stderr

    configure("lib")
    done = run("cmake", "--build", "b-lib")
    expect("lib builds", done.returncode == 0, done.stdout)
    done = run("cmake", "--install", "b-lib", "--prefix", here / "installed")
    expect("lib is installed", done.returncode == 0, done.stdout + done.stderr)
    configure("app", f"-DLIB={(here / 'installed').as_posix()}")
    configure("other")

    # Never built, and compile_commands.json does not name the module.
    code, out = check("-p", "b-app", "app/use.cpp")
    expect("the module of an installed library", code == 1 and "dangling-borrow" in out and "[module]" not in out, out)
    code, out = check("-p", "b-app", "-p=b-other", "app/use.cpp", "other/other.cpp")
    expect("two builds", code == 1 and "dangling-borrow" in out and "3 Strict functions checked, 2 errors" in out, out)
    code, out = check("-p", "b-other", "other/other.cpp")
    expect("nothing changes for a build that has everything", code == 0, out)

    (here / "b-other/compile_commands.json").unlink()
    code, out = check("-p", "b-other", "other/other.cpp", "other/own.cpp")
    expect("a build without compile_commands.json, with a custom command", code == 1 and "own.cpp:4" in out and "2 Strict functions checked, 1 error" in out, out)
    done = run(TOOL.with_name("auxid-migrate" + EXE), "report", "-p=b-other", "--agent")
    expect("the same for auxid-migrate", done.returncode == 0 and "in 2 files" in done.stdout, done.stdout + done.stderr)
    code, out = check("-p", "b-app", "-p", "nowhere", "app/use.cpp")
    expect("a build that is not there", code == 2 and "nowhere has no compile_commands.json" in out, out)
    code, out = check("-p", "b-app", "-p", "b-other", "--sanitize", "app/use.cpp")
    expect("sanitizers want one build", code == 2 and "one -p" in out, out)

sys.exit(bad)
