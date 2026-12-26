#!/usr/bin/env python3
"""Checks Auxid itself as Strict. Projects believe what it says about its borrows, so this has to hold.

usage: library.py <auxid-validator>
"""
import json
import pathlib
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
from common import CLANG, HARDENED, ROOT

TOOL = sys.argv[1]
AUXID = ROOT / "libauxid"
INSTANCES = pathlib.Path(__file__).resolve().parent / "library/instances.cpp"


def run(*command):
    done = subprocess.run([str(c) for c in command], capture_output=True, text=True, cwd=AUXID)
    return done.returncode, done.stdout + done.stderr


with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as made:
    build = pathlib.Path(made).resolve()
    c_compiler = re.sub(r"clang\+\+(?=[^/]*$)", "clang", CLANG)
    # libauxid-core leaves the checks of libstdc++ off, because a kernel has nothing that they could call.
    for step in (["cmake", "-S", AUXID, "-B", build, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Debug", "-DAuxid_BUILD_TESTS=ON",
                  "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON", "-DCMAKE_CXX_FLAGS=" + " ".join(["-D__auxid_validator__", *HARDENED]),
                  f"-DCMAKE_CXX_COMPILER={CLANG}", f"-DCMAKE_C_COMPILER={c_compiler}"],
                 ["cmake", "--build", build]):
        code, out = run(*step)
        if code != 0:
            sys.exit(f"Auxid does not build:\n{out[-3000:]}")

    # The instances are compiled like one of the tests.
    commands = json.loads((build / "compile_commands.json").read_text())
    like = next(c for c in commands if c["file"].endswith("memory/arena.cpp"))
    commands.append({**like, "file": str(INSTANCES), "command": re.sub(r"(?<=-c )\S+", lambda _: str(INSTANCES), like["command"])})
    (build / "compile_commands.json").write_text(json.dumps(commands))

    # format.hpp only stands in for the parts of std that fmt names.
    code, out = run(TOOL, "check", "--profile=strict", "--compliance=off", "--exclude=include/auxid/vendor/",
                    "--exclude=src/h/vendor/", "--exclude=include/auxid/format.hpp", "-p", build, *sorted(AUXID.glob("src/ixx/*.ixx")),
                    *sorted(AUXID.glob("src/cpp/*.cpp")), *sorted(AUXID.glob("tests/cpp/**/*.cpp")), INSTANCES)

# Every error counts, except those in Auxid's tests. They are only there for the templates that they use.
errors = [line for line in out.split("\n") if ": error: " in line]
problems = sorted({line for line in errors if not re.match(r"\S*\btests[/\\]cpp[/\\]", line)})
if len(problems) == len(errors):
    problems.append("no error in Auxid's tests, which are not Strict. Does this still find what the validator says?")
checked = re.search(r"(\d+) Strict functions checked", out)
if not checked or int(checked[1]) < 2500:
    problems.append(f"too little was checked:\n{out[-2000:]}")
print(f"{checked[1] if checked else 0} functions checked, {len(problems)} problems")
print("\n".join(problems))
sys.exit(bool(problems))
