#!/usr/bin/env python3
"""Checks `auxid packages` and `auxid add package`, with a small package and the real Auxid.

usage: packages.py <auxid-validator>
"""
import os
import pathlib
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent.parent
VALIDATOR = pathlib.Path(sys.argv[1]).resolve()
TOOL = VALIDATOR.with_name("auxid" + VALIDATOR.suffix)
failures = []


def expect(name, ok, detail=""):
    if not ok:
        failures.append(f"{name}\n{detail[-3000:]}")


def git(d, *args):
    return subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@t", "-c", "protocol.file.allow=always", "-C", d, *args],
                          check=True, capture_output=True, text=True).stdout.strip()


CMAKE = """cmake_minimum_required(VERSION 3.28)
project(Tiny)
auxid_setup_project()
add_library(TINY STATIC tiny.cpp vendor/other.cpp)
target_sources(TINY PUBLIC FILE_SET m TYPE CXX_MODULES BASE_DIRS src/modules FILES src/modules/tiny.cppm)
target_link_libraries(TINY PUBLIC libauxid)
set_target_properties(TINY PROPERTIES CXX_SCAN_FOR_MODULES ON)
"""
MODULE = """module;
#include <auxid/macros.hpp>
export module tiny;
import auxid;
export namespace tiny
{
  // Three times as much.
  auto thrice(au::i32 x) -> au::i64;

  class Counter
  {
  public:
    auto next() -> au::i32;

  private:
    au::i32 m_last{0};
  };
} // namespace tiny
"""
CODE = """module;
#include <auxid/macros.hpp>
module tiny;
namespace tiny
{
  auto thrice(au::i32 x) -> au::i64 { return static_cast<au::i64>(x) * 3; }
  auto Counter::next() -> au::i32 { return ++m_last; }
}
"""

with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    d = pathlib.Path(tmp).resolve()
    source = d / "tiny.git"
    (source / "src/modules").mkdir(parents=True)
    (source / "vendor").mkdir()
    (source / "CMakeLists.txt").write_text(CMAKE)
    (source / "src/modules/tiny.cppm").write_text(MODULE)
    (source / "tiny.cpp").write_text(CODE)
    (source / "vendor/other.cpp").write_text("int *other() { return new int; }\n")
    git(d, "init", "-q", source)
    commits = []
    for i in range(3):
        (source / "README.md").write_text(f"{i}\n")
        git(source, "add", "-A")
        git(source, "commit", "-qm", str(i))
        commits.append(git(source, "rev-parse", "HEAD"))
    offered = d / "offered"
    offered.mkdir()

    def offer(*versions, extra=""):
        lines = "".join(f'"{name}" = "{commit}"\n' for name, commit in versions)
        (offered / "tiny.toml").write_text(
            f'[package]\nname = "tiny"\nabout = "Small numbers"\nurl = "{source.as_posix()}"\nlicense = "MIT"\n'
            f'target = "TINY"\nmodules = ["tiny"]\nexclude = ["vendor/"]\n{extra}\n[versions]\n{lines}')

    offer(("0.2.0", commits[1]), ("0.1.0", commits[0]))

    def run(cwd, *args, code=0, packages=offered):
        done = subprocess.run([TOOL, *args], capture_output=True, text=True, cwd=cwd, env=os.environ | {"AUXID_PACKAGES": str(packages)})
        out = done.stdout + done.stderr
        expect(f"exit code of {args}", done.returncode == code, f"{done.returncode}\n{out}")
        return out

    # What there is.
    out = run(d, "packages")
    expect("list", out == "tiny 0.2.0  Small numbers. MIT\n", out)
    expect("search", "tiny" in run(d, "packages", "NUMB", "tin") and "no package" in run(d, "packages", "large", code=1))
    expect("none yet", "no packages yet" in run(d, "packages", code=1, packages=d))
    out = run(d, "help", "tiny")
    expect("help before it is there", "auxid add package tiny" in out and "Small numbers" in out, out)
    expect("no project", "needs a project" in run(d, "add", "package", "tiny", code=2))
    offer(("0.1.0", commits[0]), extra='nonsense = "x"\n')
    expect("a broken list", "tiny.toml:9: 'nonsense' is unknown" in run(d, "packages", code=2))
    offer(("0.2.0", commits[1]), ("0.1.0", commits[0]), )

    # A real project.
    commit = git(ROOT / "libauxid", "rev-parse", "HEAD")
    run(d, "new", "executable", "User", "--yes", f"--auxid={ROOT / 'libauxid'}#{commit}")
    p = d / "User"
    expect("no such package", "there is no package 'huge'" in run(p, "add", "package", "huge", code=2))
    expect("no such version", "There is 0.2.0, 0.1.0" in run(p, "add", "package", "tiny@9", code=2))
    run(p, "add", "package", code=2)

    def state():
        return {f: (p / f).read_text() for f in ("CMakeLists.txt", "src/CMakeLists.txt", "auxid.toml", ".gitmodules")}

    before = state()
    root = before["CMakeLists.txt"]
    (p / "CMakeLists.txt").write_text(root.replace("auxid_setup_project()", "# nothing"))
    out = run(p, "add", "package", "tiny", code=2)
    expect("nowhere to put it", "cannot see where to add it in CMakeLists.txt" in out and not (p / "packages").exists(), out)
    (p / "CMakeLists.txt").write_text(root)
    offer(("0.2.0", "0" * 40))
    out = run(p, "add", "package", "tiny", code=2)
    expect("a commit that is gone", "Nothing was changed" in out and state() == before and not (p / "packages/tiny").exists(), out)
    offer(("0.2.0", commits[1]), ("0.1.0", commits[0]))

    out = run(p / "src", "add", "package", "tiny@0.1.0", "--agent")
    expect("added", "made packages/tiny, version 0.1.0, MIT\n" in out and "changed auxid.toml\n" in out and "import tiny;" in out, out)
    toml = (p / "auxid.toml").read_text()
    expect("settings", 'believe = ["libauxid/", "packages/tiny/"]' in toml and '"packages/tiny/vendor/"]' in toml, toml)
    expect("the version is in git", commits[0] in git(p, "ls-files", "-s", "packages/tiny"))
    expect("there", "is there already" in run(p, "add", "package", "tiny@0.1.0") and "Here at 0.1.0" in run(p, "packages"))
    out = run(p, "help", "tiny")
    expect("help", "import tiny;" in out and "tiny: auto thrice(au::i32 x) -> au::i64\n" in out and "class Counter" in out
           and "next" not in out, out)
    out = run(p, "help", "tiny::thrice")
    expect("help about one", "Three times as much." in out and "packages/tiny/src/modules/tiny.cppm:8" in out, out)

    # It is used in Strict code.
    code = p / "src/cpp/User.cpp"
    text = code.read_text()
    code.write_text(text.replace("module User;\n", "module User;\n\nimport tiny;\n").replace("static_cast<i64>(value) * 2", "tiny::thrice(value) - value"))
    expect("the template is as expected", code.read_text().count("tiny") == 2, text)
    out = run(p, "test", "--agent")
    expect("tests", "tests: PASSED" in out, out)
    out = run(p, "validate")
    expect("validate", "0 errors" in out and "vendor" not in out, out)

    # Only what was validated is believed.
    tiny = p / "packages/tiny/tiny.cpp"
    tiny.write_text(CODE + "\n")
    expect("changed", "was changed after it was validated" in run(p, "validate", code=2))
    expect("changes are kept", "has changes of yours" in run(p, "add", "package", "tiny", code=2))
    tiny.write_text(CODE)
    out = run(p, "add", "package", "tiny")
    expect("a newer one", "packages/tiny to 0.2.0" in out and commits[1] in git(p, "ls-files", "-s", "packages/tiny"), out)
    git(p / "packages/tiny", "checkout", "-q", commits[2])
    expect("not validated", "do not know as validated" in run(p, "validate", code=2) and "not validated" in run(p, "packages"))
    run(p, "add", "package", "tiny")
    git(p, "submodule", "deinit", "-f", "packages/tiny")
    expect("not fetched", "git submodule update --init packages/tiny" in run(p, "validate", code=2)
           and "git submodule update --init packages/tiny" in run(p, "add", "package", "tiny", code=2))

    # Two packages from one repository, which replace an older one.
    pair = d / "pair.git"
    git(d, "init", "-q", pair)
    (pair / "CMakeLists.txt").write_text("add_library(pair INTERFACE)\n")
    git(pair, "add", "-A")
    git(pair, "commit", "-qm", "old")
    old_pair = git(pair, "rev-parse", "HEAD")
    (pair / "CMakeLists.txt").write_text(
        "foreach(part one two)\n    if(part IN_LIST PAIR_PARTS)\n        add_subdirectory(${part})\n    endif()\nendforeach()\n")
    for part in ("one", "two"):
        (pair / part / "src").mkdir(parents=True)
        (pair / part / "CMakeLists.txt").write_text(
            f"add_library(pair-{part} STATIC)\ntarget_sources(pair-{part} PUBLIC FILE_SET CXX_MODULES FILES src/{part}.cppm)\n"
            f"target_link_libraries(pair-{part} PUBLIC libauxid)\n")
        (pair / part / "src" / f"{part}.cppm").write_text(
            f"export module pair.{part};\n\nimport auxid;\n\nexport namespace pair\n{{\n"
            f"  // It is {part}.\n  auto get_{part}() -> au::i32 {{ return {len(part)}; }}\n}}\n")
    git(pair, "add", "-A")
    git(pair, "commit", "-qm", "parts")
    new_pair = git(pair, "rev-parse", "HEAD")
    head = f'url = "{pair.as_posix()}"\nlicense = "MIT"\nexclude = []\n'
    for part, parts in (("one", '"one"'), ("two", '"one", "two"')):
        (offered / f"pair-{part}.toml").write_text(
            f'[package]\nname = "pair-{part}"\nabout = "Part {part}"\n{head}target = "pair-{part}"\nfolder = "pair"\ncode = "{part}/"\n'
            f'parts_variable = "PAIR_PARTS"\nparts = [{parts}]\nmodules = ["pair.{part}"]\n\n[versions]\n"2.0.0" = "{new_pair}"\n')
    (offered / "pair.toml").write_text(
        f'[package]\nname = "pair"\nabout = "Both"\n{head}target = "pair"\nmodules = ["pair"]\n'
        f'replaced_by = ["pair-one", "pair-two"]\n\n[versions]\n"1.0.0" = "{old_pair}"\n')
    run(d, "new", "executable", "Both", "--yes", f"--auxid={ROOT / 'libauxid'}#{commit}")
    q = d / "Both"
    out = run(q, "packages", "part")
    expect("the parts are listed", out == "pair-one 2.0.0  Part one. MIT\npair-two 2.0.0  Part two. MIT\n", out)
    expect("the old one is not", "pair 1.0.0" not in run(q, "packages"))
    out = run(q, "add", "package", "pair", code=2)
    expect("replaced", "was replaced by pair-one, pair-two" in out and "pair@1.0.0" in out, out)
    fresh = {f: (q / f).read_text() for f in ("CMakeLists.txt", "src/CMakeLists.txt", "auxid.toml")}
    run(q, "add", "package", "pair@1.0.0")
    expect("the old one is here", "Here at 1.0.0. Replaced by pair-one, pair-two" in run(q, "packages"))
    out = run(q, "add", "package", "pair-one", code=2)
    expect("the old one is in the way", "git rm -f packages/pair" in out, out)
    git(q, "rm", "-qf", "packages/pair")
    for f, text in fresh.items():
        (q / f).write_text(text)
    out = run(q, "add", "package", "pair-one")
    expect("a part", "made packages/pair, version 2.0.0" in out and "import pair.one;" in out, out)
    cmake = (q / "CMakeLists.txt").read_text()
    expect("only one part", "set(PAIR_PARTS\n    one\n)\n" in cmake, cmake)
    out = run(q, "add", "package", "pair-two", "--agent")
    expect("another part", "made" not in out and "changed CMakeLists.txt\n" in out and "auxid.toml" not in out, out)
    cmake = (q / "CMakeLists.txt").read_text()
    expect("both parts", "set(PAIR_PARTS\n    one\n    two\n)\n" in cmake and cmake.count("add_subdirectory(packages/pair)") == 1, cmake)
    expect("both are there", "is there already" in run(q, "add", "package", "pair-one") and run(q, "packages").count("Here at 2.0.0") == 2)
    out = run(q, "help", "pair-two")
    expect("help about a part", "get_two" in out and "get_one" not in out, out)
    code = q / "src/cpp/Both.cpp"
    text = code.read_text()
    code.write_text(text.replace("module Both;\n", "module Both;\n\nimport pair.one;\nimport pair.two;\n").replace(
        "static_cast<i64>(value) * 2", "static_cast<i64>(value) * 2 + pair::get_one() - pair::get_two()"))
    out = run(q, "test", "--agent")
    expect("parts work", "tests: PASSED" in out, out)
    out = run(q, "validate")
    expect("parts are believed", "0 errors" in out, out)

    run(d, "new", "legacy_static_lib", "Old", "--yes", f"--auxid={ROOT / 'libauxid'}#{commit}")
    expect("no modules", "does not use modules" in run(d / "Old", "add", "package", "tiny", code=2))

print(f"{len(failures)} problems")
print("\n".join(failures))
sys.exit(bool(failures))
