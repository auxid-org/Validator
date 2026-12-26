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

    run(d, "new", "legacy_static_lib", "Old", "--yes", f"--auxid={ROOT / 'libauxid'}#{commit}")
    expect("no modules", "does not use modules" in run(d / "Old", "add", "package", "tiny", code=2))

print(f"{len(failures)} problems")
print("\n".join(failures))
sys.exit(bool(failures))
