#!/usr/bin/env python3
"""Checks the auxid command: new projects that build and pass, the project file, and what it passes on.

usage: cli.py <auxid-validator>
"""
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
import tomllib
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
from common import ROOT

VALIDATOR = pathlib.Path(sys.argv[1]).resolve()
TOOL = VALIDATOR.with_name("auxid" + VALIDATOR.suffix)
failures = []


def expect(name, ok, detail=""):
    if not ok:
        failures.append(f"{name}\n{detail[-3000:]}")


def run(cwd, *args, program=TOOL):
    done = subprocess.run([program, *args], capture_output=True, text=True, cwd=cwd)
    return done.returncode, done.stdout + done.stderr


def git(cwd, *args):
    done = subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@example.com", "-c", "commit.gpgsign=false", *args],
                          cwd=cwd, check=True, capture_output=True, text=True)
    return done.stdout.strip()


TYPES = ["executable", "static_lib", "shared_lib", "wasm_lib",
         "legacy_executable", "legacy_static_lib", "legacy_shared_lib", "legacy_wasm_lib"]


def new_projects(d):
    for bad in ([], ["executable"], ["nothing", "Name"], ["executable", "Name", "--what"]):
        expect(f"new {bad}", run(d, "new", *bad)[0] == 2)
    for name in ("9lives", "with-dash", "a b", "namespace", "std", "../up", "x__y"):
        expect(f"the name {name}", run(d, "new", "executable", name)[0] == 2 and not list(d.iterdir()))
    for t in TYPES:
        code, out = run(d, "new", t, f"New_{t}", "--no-git")
        files = [f for f in (d / f"New_{t}").rglob("*") if f.is_file()]
        text = {f: f.read_text() for f in files}
        left = [str(f) for f in files if re.search(r"@[A-Z]+@", str(f) + text[f]) or "/dot." in f.as_posix()]
        expect(f"new {t}", code == 0 and not left and (d / f"New_{t}/.gitignore").exists()
               and tomllib.loads((d / f"New_{t}/auxid.toml").read_text())["validate"]["profile"] == "strict", out + str(left))
        expect(f"{t}: for agents", "auxid validate --agent" in (d / f"New_{t}/AGENTS.md").read_text()
               and f"module New_{t};" in (d / f"New_{t}/AGENTS.md").read_text()
               and (d / f"New_{t}/CLAUDE.md").read_text() == "@AGENTS.md\n")
        expect(f"{t}: no iostream", not any("<iostream>" in x for f, x in text.items() if f.suffix != ".md"))
        expect(f"{t}: tests", (d / f"New_{t}/tests").exists() == ("executable" not in t))
        expect(f"{t}: wasm", (d / f"New_{t}/wasm").exists() == ("wasm" in t))
    code, out = run(d, "new", "executable", "New_executable", "--no-git")
    expect("an existing folder", code == 2 and "not empty" in out, out)

    # Auxid as a submodule, here only a stand-in for it.
    fake = d / "fake"
    fake.mkdir()
    (fake / "CMakeLists.txt").write_text("\n")
    git(fake, "init", "-q")
    git(fake, "add", ".")
    git(fake, "commit", "-qm", "x")
    code, out = run(d, "new", "executable", "Own", f"--auxid={fake}")
    expect("with git", code == 0 and (d / "Own/libauxid/CMakeLists.txt").exists() and (d / "Own/.gitmodules").exists(), out)
    first = git(fake, "rev-parse", "HEAD")
    (fake / "CMakeLists.txt").write_text("# newer\n")
    git(fake, "commit", "-qam", "y")
    code, out = run(d, "new", "executable", "Pinned", f"--auxid={fake}#{first}")
    expect("an older version", code == 0 and git(d / "Pinned/libauxid", "rev-parse", "HEAD") == first
           and git(d / "Pinned", "ls-files", "-s", "libauxid").split()[1] == first, out)
    code, out = run(d, "new", "executable", "Unknown", f"--auxid={fake}#v9.9.9")
    expect("no such version", code == 2 and "has no v9.9.9" in out, out)
    # By default, it is the version that these tools were built with.
    code, out = run(d, "version")
    built = re.search(r"libauxid [0-9.]+ \((\w[\w.]+)\)", out)
    wanted = git(ROOT / "libauxid", "rev-parse", "HEAD")
    expect("the version of the library", code == 0 and built and built[1] == wanted, out)
    code, out = run(d, "new", "executable", "Plain", "--no-git")
    expect("says which version", code == 0 and f"libauxid at {wanted}" in out, out)
    code, out = run(d, "new", "executable", "Lost", f"--auxid={d}/nowhere")
    expect("no Auxid there", code == 2 and "git submodule add" in out, out)


def real_project(d, kind):
    """One that is built with the real Auxid. It has to pass without a change."""
    run(d, "new", kind, "Real", "--no-git")
    p = d / "Real"
    shutil.copytree(ROOT / "libauxid", p / "libauxid", ignore=shutil.ignore_patterns(".git", "out", "build"))
    code, out = run(p, "validate")
    expect(f"{kind} passes", code == 0 and " 0 errors" in out and "warning:" not in out and "believed" in out, out)
    code, out = run(p, "--list-presets", program="cmake")
    expect(f"{kind} has presets", code == 0 and "Real-x64-linux" in out and "Real-arm64-darwin" in out, out)
    if "lib" in kind:
        code, out = run(p, "--test-dir", "out/auxid", program="ctest")
        expect(f"{kind}: its tests pass", code == 0 and "100% tests passed" in out, out)
        source = p / "src/cpp/Real.cpp"
        source.write_text(source.read_text().replace("return static_cast<i64>(value) * 2;",
                                                     "const i32 *p = nullptr;\n    return *p + value;"))
        code, out = run(p / "src", "validate", "--agent", "cpp/Real.cpp")
        expect(f"{kind}: a mistake", code == 1 and "validator: FAILED" in out and "src/cpp/Real.cpp:" in out
               and "raw-pointer" in out, out)


def settings(d):
    """A project that has nothing to do with Auxid."""
    p = d / "Plain"
    for name, text in {
        "CMakeLists.txt": "cmake_minimum_required(VERSION 3.28)\nproject(Plain CXX)\nset(CMAKE_CXX_STANDARD 20)\n"
                          "file(WRITE ${CMAKE_BINARY_DIR}/validating.txt \"${AUXID_VALIDATING}\")\n"
                          "add_compile_options(-fno-exceptions -fno-rtti -fsanitize=undefined -fsanitize-trap=undefined -fno-finite-loops)\noption(EXTRA \"\" OFF)\nif(EXTRA)\n"
                          "add_compile_definitions(EXTRA)\nendif()\n"
                          "add_executable(Plain src/main.cpp src/one.cpp other/old.cpp)\ntarget_include_directories(Plain PRIVATE .)\n"
                          "enable_testing()\nadd_test(NAME fails COMMAND Plain)\nadd_test(NAME works COMMAND ${CMAKE_COMMAND} -E true)\n"
                          "if(MORE)\nadd_test(NAME more COMMAND ${CMAKE_COMMAND} -E true)\nendif()\n",
        "src/main.cpp": '#include "lib/lib.hpp"\n#include "src/one.hpp"\nauto main() -> int { return one() + lib(); }\n',
        "src/one.hpp": "auto one() -> int;\n",
        "src/one.cpp": '#include "src/one.hpp"\nauto one() -> int\n{\n#ifdef EXTRA\n  const int *p = nullptr;\n  return *p;\n#endif\n  return 1;\n}\n',
        "other/old.cpp": "int old(int *p) { return *p; }\n",
        "lib/lib.hpp": "#pragma once\ninline int lib() { const int x = 0; const int *p = &x; return *p; }\n",
    }.items():
        (p / name).parent.mkdir(parents=True, exist_ok=True)
        (p / name).write_text(text)

    def file(**tables):
        """A list and a text are written the same way in TOML and in Python."""
        (p / "auxid.toml").write_text("".join(
            f"[{t}]\n" + "".join(f"{k} = {v!r}\n" for k, v in keys.items()) for t, keys in tables.items()))

    strict = dict(profile="strict")
    libraries = dict(exclude=["other/"], believe=["lib/"])

    code, out = run(p, "validate")
    expect("no project file", code == 0 and "3 files were not borrow checked" in out.replace("4 files", "3 files"), out)
    file(validate=strict)
    code, out = run(p, "validate")
    expect("the profile", code == 1 and "other/old.cpp" in out and "lib/lib.hpp" in out, out)
    file(validate=dict(profile="strict", paths=["src"]))
    code, out = run(p, "validate")
    expect("paths", code == 1 and "old.cpp:1" not in out and "lib/lib.hpp" in out, out)
    file(validate=strict, libraries=dict(exclude=["other", "lib/"]))
    code, out = run(p, "validate")
    expect("another library", code == 1 and "lib.hpp" not in out and "'lib' is a system function" in out, out)
    file(validate=strict, libraries=libraries)
    code, out = run(p, "validate")
    expect("a library that is checked elsewhere", code == 0 and "1 file of other projects believed, not checked" in out, out)
    code, out = run(p / "src", "validate", "one.cpp")
    expect("one file, from a folder", code == 0 and "1 Strict functions checked" in out, out)
    code, out = run(p, "validate", "src")
    expect("a folder", code == 0 and "2 Strict functions checked" in out, out)
    code, out = run(p, "validate", "--profile=legacy", "src/one.cpp")
    expect("an option beats the file", "not borrow checked" in out, out)
    expect("a header by itself", run(p, "validate", "src/one.hpp")[0] == 2)
    expect("a file that is not there", run(p, "validate", "src/none.cpp")[0] == 2)
    code, out = run(p, "migrate", "report")
    expect("migrate", code == 0 and "3 files" in out and "old.cpp" not in out and "lib.hpp" not in out, out)
    expect("migrate without a command", run(p, "migrate")[0] == 2)
    expect("baseline", run(p, "migrate", "baseline")[0] == 0 and run(p / "src", "migrate", "check")[0] == 0)
    file(validate=strict, libraries=libraries, build=dict(cmake=["-DEXTRA=ON"]))
    code, out = run(p, "validate")
    expect("settings for CMake", code == 1 and "raw-pointer" in out, out)
    validating = p / "out/auxid/validating.txt"
    expect("CMake knows who builds", validating.exists() and validating.read_text() == "ON", out)
    code, out = run(p, "migrate", "check")
    expect("a new problem", code == 1 and "FAILED: 1 new problem" in out, out)
    file(validate=strict, libraries=libraries, build=dict(directory="out/auxid"))
    code, out = run(p, "validate")
    expect("a build directory that is there", code == 1 and "configuring" not in out and "building" not in out, out)

    file(validate=strict, libraries=libraries,
         sanitize=dict(cmake=["-DMORE=ON"], ctest=["--exclude-regex=fails"]))
    code, out = run(p, "validate", "--sanitize")
    expect("settings for the sanitizers", code == 0 and "2 tests ran, 0 problems" in out, out)

    # Where TOML and this reader disagree, it has to be because this one refuses more.
    for text, why in (('[validate]\nprofil = "strict"', ":2: there is no setting 'validate.profil'"),
                      ('profile = "strict"', ":1: there is no setting 'profile'"),
                      ('[validate]\n\npaths = "src"', ":3: 'paths' has to be a list"),
                      ('[build]\ndirectory = ["b"]', ":2: 'directory' has to be one text"),
                      ('[build]\ndirectory = 1', ":2: 'directory' has to be a text in quotes"),
                      ('[build]\ndirectory = "b"\ncmake = ["x"]', "names another one"),
                      ('[build]\n[build]', ":2: [build] is here for the second time"),
                      ('[build]\ncmake = []\ncmake = []', ":3: 'cmake' is set for the second time"),
                      ('[build', "a ']' is missing"), ('[a.b]', "not supported"), ('[[a]]', "not supported"),
                      ('build.cmake = []', "not supported"), ('[build]\ncmake = ["a" "b"]', "a ',' or a ']'"),
                      ('[build]\ncmake = ["a", 1]', "can only hold texts"), ('[build]\ncmake = ["a",\n\n', ":4: a ']'"),
                      ('[build]\ncmake = [,]', "can only hold texts"), ('[build]\ncmake', "a '=' is missing"),
                      ('[build]\ncmake = [] []', "something after the end"), ('[build] cmake = []', "something after"),
                      ('[build]\ndirectory = "a\nb"', ':2: a " is missing'), ('[build]\ndirectory = "\\d"', "a \\"),
                      ('[build]\ndirectory = "\\ud800"', "a \\"), ('[build]\ndirectory = """x"""', "not supported"),
                      ('= 1', "a name is missing"), ('{"profile": "strict"}', "a name is missing")):
        (p / "auxid.toml").write_text(text)
        code, out = run(p, "validate")
        expect(f"project file {text!r}", code == 2 and why in out and "building" not in out, out)
        expect("doctor says so too", run(p, "doctor")[0] == 1)
    for text in ("", "# Nothing\n", "\ufeff[validate]\r\nprofile = 'strict' # why\r\n",
                 '  [ validate ]\n"profile"="strict"\n[libraries]\nbelieve = [ # why\n  "a\\u00e9\\t", # "x"\n\n  \'\\d\', ]',
                 "[build]\ncmake=[]"):
        (p / "auxid.toml").write_text(text, newline="")
        tomllib.loads(text.removeprefix("\ufeff"))
        code, out = run(p, "doctor")
        expect(f"project file {text!r}", code == 0, out)
    # Text that is read has to come out as it was meant.
    (p / "li\u00e9").mkdir()
    (p / "src/main.cpp").write_text((p / "src/main.cpp").read_text().replace("lib/lib.hpp", "li\u00e9/lib.hpp"))
    shutil.move(p / "lib/lib.hpp", p / "li\u00e9/lib.hpp")
    (p / "auxid.toml").write_text('[validate]\nprofile = "strict"\n[libraries]\nexclude = [\'other\']\nbelieve = ["li\\u00E9/"]\n')
    code, out = run(p, "validate")
    expect("an escape", code == 0 and "1 file of other projects believed" in out, out)
    file()
    one = (p / "src/one.cpp").read_text()
    (p / "src/one.cpp").write_text("broken\n")
    code, out = run(p, "validate", "--agent")
    expect("does not build", code == 2 and "validator: INCOMPLETE" in out and "one.cpp:1:1: error" in out, out)
    log = next(p.rglob("auxid.log"))
    log.write_text(log.read_text() + "stale\n" * 5000)
    out = run(p, "validate", "--agent")[1]
    expect("nothing of an older log", "stale" not in log.read_text() and "one.cpp:1:1: error" in out, out)
    (p / "src/one.cpp").write_text(one)
    code, out = run(p, "validate", "--agent")
    expect("short paths and no progress", code == 0 and "\nsrc/one.cpp:1:1 warning not-checked" in out
           and "Processing file" not in out, out)


with tempfile.TemporaryDirectory() as tmp:
    top = pathlib.Path(tmp).resolve()
    jobs = [(new_projects, "new"), (settings, "settings"),
            (lambda d: [real_project(d / k, k) for k in ("static_lib", "legacy_executable") if not (d / k).mkdir()], "real")]
    with ThreadPoolExecutor(3) as pool:
        for done in [pool.submit(f, top / n) for f, n in jobs if not (top / n).mkdir()]:
            done.result()
    code, out = run(top, "doctor")
    expect("doctor", "auxid-validator" in out and "Clang" in out and code == 0, out)
expect("help", run(ROOT, "help")[0] == 0 and run(ROOT)[0] == 2 and run(ROOT, "nonsense")[0] == 2)
expect("explain", run(ROOT, "explain", "bounds")[1].startswith("bounds\n"))

print(f"{len(failures)} problems")
print("\n".join(failures))
sys.exit(bool(failures))
