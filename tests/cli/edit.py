#!/usr/bin/env python3
"""Checks `auxid edit` with a small CMake project. The names in it are made to be mixed up.

usage: edit.py <auxid-validator>
"""
import os
import pathlib
import subprocess
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
from common import CHECKED, CLANG, HARDENED, ROOT

VALIDATOR = pathlib.Path(sys.argv[1]).resolve()
TOOL = VALIDATOR.with_name("auxid" + VALIDATOR.suffix)
failures = []


def expect(name, ok, detail=""):
    if not ok:
        failures.append(f"{name}\n{detail[-3000:]}")


FILES = {
    "auxid.toml": '[libraries]\nexclude = ["other/"]\n[build]\ncmake = ["-DCMAKE_CXX_COMPILER=%s"]\n' % CLANG,
    "CMakeLists.txt": f"""cmake_minimum_required(VERSION 3.28)
project(Small CXX)
set(CMAKE_CXX_STANDARD 20)
include_directories("{(ROOT / 'include').as_posix()}" src)
add_library(code src/shapes.cpp src/strict.cpp)
target_compile_options(code PRIVATE -fno-exceptions -fno-rtti {' '.join(CHECKED + HARDENED)})
add_executable(small src/main.cpp tests/test_shapes.cpp)
target_link_libraries(small code)
""",
    "other/library.hpp": "#pragma once\nstruct Widget\n{\n  virtual ~Widget() = default;\n  virtual int paint() { return 0; }\n};\n",
    "src/shapes.hpp": """#pragma once
#include "../other/library.hpp"
#define CALL(object, function) (object).function()
#define SIZE_OF(object) (object).size()
#define MAKE(name) int get_##name()

namespace geo
{
  // The size is in points.
  struct Shape
  {
    virtual ~Shape() = default;
    [[nodiscard]] virtual int size() const = 0;
    virtual int area() const { return size() * size(); }
  };

  struct Square : Shape
  {
    explicit Square(int side) : side(side) {}
    int size() const override;
    int area() const override { return side * side; }
    int scaled(int by) const;
    int scaled(double by) const;
    int side;
  };

  template <typename T>
  struct Holder
  {
    T value;
    auto size() const { return value.size(); }
    auto twice() const -> int;
  };

  template <typename T>
  auto Holder<T>::twice() const -> int
  {
    return 2 * static_cast<int>(value.size());
  }

  struct Panel : Widget
  {
    int paint() override { return 1; }
  };

  struct Text
  {
    int size() const { return 7; }
    int length() const { return 7; }
  };

  using Box = Holder<Square>;
  MAKE(color);
  int plain(int x);
}
""",
    "src/shapes.cpp": """#include "shapes.hpp"

namespace geo
{
  int Square::size() const { return side; }

  int Square::scaled(int by) const
  {
    return side * by; // } not the end
  }

  int Square::scaled(double by) const { return static_cast<int>(side * by); }
  int get_color() { return 3; }

#ifdef __NOT_HERE__
  int elsewhere(const Square &s) { return s.size(); }
#endif

  int plain(int x) { return x; }
}
""",
    "src/strict.cpp": """#include <auxid/validator.hpp>
AU_PROFILE(strict);

auto larger(int a, int b) -> int
{
  return a > b ? a : b;
}
""",
    "src/main.cpp": """#include "shapes.hpp"
#include <string>

int test_shapes();
#define HERE
int pick(long) { return 1; }

int main()
{
  const geo::Square s(3);
  const geo::Box box{geo::Square(2)};
  const std::string text = "size";
  return CALL(s, size) + SIZE_OF(box) + static_cast<int>(text.size()) + geo::Text().size() + pick(1) - 17 + test_shapes();
}
""",
    "tests/test_shapes.cpp": '#include "shapes.hpp"\n\nint test_shapes()\n{\n'
                             "  const geo::Shape &shape = geo::Square(2);\n"
                             "  return shape.size() == 2 && geo::plain(1) == 1 ? 0 : 1;\n}\n",
}

with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    d = pathlib.Path(tmp).resolve() / "Small"
    for name, text in FILES.items():
        (d / name).parent.mkdir(parents=True, exist_ok=True)
        (d / name).write_text(text)
    subprocess.run(["git", "init", "-q"], cwd=d, check=True)
    (d / ".gitignore").write_text("out/\n")

    def run(*args, code=0, text="", cwd=d):
        done = subprocess.run([TOOL, "edit", *args], capture_output=True, text=True, cwd=cwd, input=text)
        out = done.stderr + done.stdout  # Progress first.
        expect(f"exit code of {args}", done.returncode == code, f"{done.returncode}\n{out}")
        return out

    def now(name):
        return (d / name).read_text()

    def unchanged(name, out=""):
        for f, text in FILES.items():
            expect(f"{name}: {f} is unchanged", now(f) == text, out + "\n" + now(f))

    # ---- show and uses
    out = run("show", "Square::size")
    expect("show", "src/shapes.cpp:5\n  int Square::size() const { return side; }\nit uses:\n" in out, out)
    expect("show what it uses", out.endswith("it uses:\nsrc/shapes.hpp:24: int side;\n"), out)
    out = run("show", "Shape::area")
    expect("show a function that it uses", out.endswith("it uses:\nsrc/shapes.hpp:13: [[nodiscard]] virtual int size() const = 0;\n"), out)
    out = run("show", "main")
    expect("show nothing of a library", "geo::" not in out.split("it uses:")[1] and "basic_string" not in out, out)
    expect("show each part once", out.count("struct Text") <= 1 and out.count("int pick(long)") == 1, out)
    out = run("show", "geo::Square::scaled", cwd=d / "src")
    expect("show has all overloads", "by) const\n  {\n    return side * by; // } not the end\n  }\n" in out and "double by" in out, out)
    out = run("show", "Square::scaled(double)")
    expect("show one overload", "double by" in out and "int by" not in out, out)
    out = run("show", "Holder<Square>::twice")
    expect("show a template", "  template <typename T>\n  auto Holder<T>::twice() const -> int\n  {\n" in out, out)
    expect("show with an alias", "Holder<T>::twice" in run("show", "Box::twice"))
    expect("show without the line above", run("show", "pick").endswith("src/main.cpp:6\nint pick(long) { return 1; }\n"))
    expect("show an attribute", "    [[nodiscard]] virtual int size() const = 0;\n" in run("show", "Shape::size"))
    expect("show a class", "  struct Text\n  {\n" in (out := run("show", "Text")) and out.endswith("  };\n"), out)
    expect("show a constructor", "explicit Square(int side) : side(side) {}" in run("show", "Square::Square"))
    out = run("show", "size", code=2)
    expect("show says what it can be", all(f"geo::{c}::size() const" in out for c in ("Shape", "Square", "Holder", "Text")), out)
    out = run("show", "Square::sizes", code=2)
    expect("show without such a name", "there is no 'Square::sizes'" in out, out)
    out = run("uses", "Text::size")
    expect("uses", "src/main.cpp:13: " in out and out.endswith("2 places in 2 files\n"), out)
    unchanged("only looking")

    # ---- rename
    out = run("rename", "Square::size", "extent")
    for line in ("[[nodiscard]] virtual int extent() const = 0;", "return extent() * extent(); }", "int extent() const override;",
                 "auto size() const { return value.extent(); }", "int size() const { return 7; }",
                 "#define SIZE_OF(object) (object).size()", "// The size is in points."):
        expect(f"rename: {line}", line in now("src/shapes.hpp"), out + now("src/shapes.hpp"))
    expect("rename: an argument of a macro", "CALL(s, extent) + SIZE_OF(box)" in now("src/main.cpp") and "text.size()" in now("src/main.cpp"), out)
    expect("rename: a test", "shape.extent() == 2" in now("tests/test_shapes.cpp"), out)
    expect("rename: what is compiled elsewhere comes first",
           "or used here:\n  src/shapes.cpp:16: int elsewhere(const Square &s) { return s.size(); }\n"
           "  src/shapes.hpp:38: return 2 * static_cast<int>(value.size());\n" in out, out)
    expect("rename: a comment", "src/shapes.hpp:9: // The size is in points." in out, out)
    expect("rename: the end", "it compiles\n" in out and "every changed place means the same as before\n" in out, out)
    out = run("undo")
    unchanged("undo", out)
    run("undo", code=2)

    out = run("rename", "Square", "Quad")
    expect("rename a class", "struct Quad : Shape" in now("src/shapes.hpp") and "explicit Quad(int side)" in now("src/shapes.hpp")
           and "Holder<Quad>" in now("src/shapes.hpp") and "int Quad::scaled(double by)" in now("src/shapes.cpp")
           and "geo::Box box{geo::Quad(2)}" in now("src/main.cpp"), out)
    run("undo")
    out = run("rename", "Square::side", "edge")
    expect("rename a field", "explicit Square(int side) : edge(side) {}" in now("src/shapes.hpp"), out + now("src/shapes.hpp"))
    run("undo")
    unchanged("undo twice")

    # The program still compiles, and calls another function.
    out = run("rename", "plain", "pick", code=0)
    run("undo")
    (d / "src/main.cpp").write_text(FILES["src/main.cpp"].replace("int main()", "int choose(int x) { return x; }\n\nint main()"))
    out = run("rename", "choose", "pick", code=1)
    expect("rename to a better match", "WRONG" in out and "+ pick(1) - 17" in out, out)
    run("undo")
    (d / "src/main.cpp").write_text(FILES["src/main.cpp"])

    out = run("rename", "Panel::paint", "draw", code=2)
    expect("rename what a library declares", "belongs to another library" in out or "not part of the project" in out, out)
    out = run("rename", "Text::size", "Text::int", code=1)
    expect("rename to a keyword", "error:" in out and "auxid edit undo" in out, out)
    run("undo")
    out = run("rename", "get_color", "get_colour", code=2)
    expect("rename what a macro spells", "macro" in out, out)
    out = run("rename", "Text::size", "a b", code=2)
    out = run("rename", "size", "extent", code=2)
    expect("rename needs one name", "Give more of the name" in out, out)
    unchanged("refused renames")

    # ---- replace
    out = run("replace", "Square::scaled(int)", text="int Square::scaled(int by) const\n{\n  return by * side;\n}\n")
    expect("replace, with its indent", "  int Square::scaled(int by) const\n  {\n    return by * side;\n  }\n\n  int Square::scaled(double" in now("src/shapes.cpp"),
           out + now("src/shapes.cpp"))
    expect("replace says that no test has it", "no test uses the name scaled" in out, out)
    (d / "new.txt").write_text("int plain(int x)\n{\n  return 0 + x;\n}")
    out = run("replace", "geo::plain", "--file=../new.txt", cwd=d / "src")
    expect("replace from a file", "\n  int plain(int x)\n  {\n    return 0 + x;\n  }\n}" in now("src/shapes.cpp"), out + now("src/shapes.cpp"))
    expect("replace says which test has it", "1 test file with the name plain, such as tests/test_shapes.cpp" in out, out)
    run("undo")
    run("undo")
    (d / "new.txt").unlink()
    unchanged("undo both")

    out = run("replace", "Square::scaled", code=2, text="int Square::scaled(int by) const { return 0; }")
    expect("replace needs one", "scaled(int) const  src/shapes.cpp:7" in out, out)
    out = run("replace", "plain", code=2, text="return 1;")
    expect("replace needs all of it", "does not define 'plain'" in out, out)
    run("replace", "plain", code=2, text="int plain(int x) { return x;")
    unchanged("refused replacements")

    # A step that does not compile can be followed by the next one.
    out = run("replace", "plain", code=1, text="int plain(int x, int y) { return x + y; }")
    out = run("replace", "Text::size", code=1, text="int size() const { return 8; }")
    expect("replace in a project that does not compile", "int size() const { return 8; }" in now("src/shapes.hpp"), out)
    run("undo")
    (d / "src/shapes.cpp").write_text(now("src/shapes.cpp") + "\n// more\n")
    out = run("undo", code=2)
    expect("undo keeps later changes", "was edited after that" in out, out)
    (d / "src/shapes.cpp").write_text(FILES["src/shapes.cpp"])

    # Strict files are checked.
    out = run("replace", "larger", text="auto larger(int a, int b) -> int\n{\n  return b > a ? b : a;\n}\n")
    expect("replace in a Strict file", "validator: PASSED" in out, out)
    out = run("replace", "larger", code=1, text="auto larger(int a, int b) -> int\n{\n  const int *p = &a;\n  return p[b];\n}\n")
    expect("replace with a mistake", "it compiles" in out and "validator: FAILED" in out, out)

    run(code=2)
    run("rename", "larger", code=2)
    run("show", "larger", "--what", code=2)

for f in failures:
    print("FAILED:", f)
print(f"edit: {len(failures)} problems")
sys.exit(bool(failures))
