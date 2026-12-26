#!/usr/bin/env python3
"""Checks that every attack in tests/validator/attacks is still refused, on the same line and by the same rule.

usage: attacks.py [--update] <auxid-validator>     --update writes expected.txt again. Read the difference before keeping it.
"""
import pathlib
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
from common import CHECKED, HARDENED, INCLUDE, ROOT, WINDOWS, exceptions

HERE = ROOT / "tests/validator/attacks"
EXPECTED = HERE / "expected.txt"
# On Windows, long is as small as int, Microsoft's iterators have no base(), and those of string_view are no pointers.
NOT_ON_WINDOWS = {"opus/caught_temps.cpp:111 narrowing", "opus/caught_temps.cpp:117 narrowing",
                  "own/caught_iterators.cpp:409 raw-pointer", "own/caught_iterators.cpp:473 unknown-library"}
ON_WINDOWS = {"own/caught_iterators.cpp:408 unknown-library", "own/caught_iterators.cpp:409 unknown-library"}
TOOL = next((a for a in sys.argv[1:] if not a.startswith("--")))


def check(path):
    done = subprocess.run([TOOL, "check", path, "--", "-std=c++20", exceptions(path),
                           *HARDENED, *CHECKED,
                           INCLUDE], capture_output=True, text=True, timeout=60)
    name = path.relative_to(HERE).as_posix()
    found = {f"{name}:{m[1]} {m[2]}"
             for m in re.finditer(re.escape(str(path)) + r":(\d+):\d+: error: .*\[([\w-]+)\]", done.stdout)}
    problems = []
    if done.returncode not in (0, 1) or " Strict functions checked" not in done.stdout:
        problems.append(f"{name}: the validator crashed or could not read it (exit {done.returncode})")
    if path.name.startswith("hole_") and not found:
        problems.append(f"{name}: accepted")
    return found, problems


with ThreadPoolExecutor(8) as pool:
    results = list(pool.map(check, sorted(HERE.glob("*/*.cpp"))))
found = set().union(*(f for f, _ in results))
problems = [p for _, ps in results for p in ps]
if "--update" in sys.argv:
    EXPECTED.write_text("".join(sorted(f"{x}\n" for x in found)))
else:
    expected = set(EXPECTED.read_text().split("\n")) - {""}
    if WINDOWS:
        expected = expected - NOT_ON_WINDOWS | ON_WINDOWS
    problems += [f"no longer reported: {x}" for x in sorted(expected - found)]
    problems += [f"new report: {x}" for x in sorted(found - expected)]
print(f"{len(results)} files, {len(found)} reports, {len(problems)} problems")
print("\n".join(problems))
sys.exit(bool(problems))
