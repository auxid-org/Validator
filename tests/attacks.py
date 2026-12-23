#!/usr/bin/env python3
"""Checks that every attack in tests/attacks is still refused, on the same line and by the same rule.

usage: attacks.py [--update] <auvld>     --update writes expected.txt again. Read the difference before keeping it.
"""
import pathlib
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

ROOT = pathlib.Path(__file__).resolve().parent.parent
HERE = ROOT / "tests/attacks"
EXPECTED = HERE / "expected.txt"
TOOL = next((a for a in sys.argv[1:] if not a.startswith("--")))


def check(path):
    done = subprocess.run([TOOL, "check", path, "--", "-std=c++20", "-fno-exceptions",
                           "-D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_FAST", "-fsanitize=signed-integer-overflow,integer-divide-by-zero,shift-exponent,float-cast-overflow", "-fsanitize-trap=signed-integer-overflow,integer-divide-by-zero,shift-exponent,float-cast-overflow",
                           f"-I{ROOT}/include"], capture_output=True, text=True, timeout=60)
    name = str(path.relative_to(HERE))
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
    problems += [f"no longer reported: {x}" for x in sorted(expected - found)]
    problems += [f"new report: {x}" for x in sorted(found - expected)]
print(f"{len(results)} files, {len(found)} reports, {len(problems)} problems")
print("\n".join(problems))
sys.exit(bool(problems))
