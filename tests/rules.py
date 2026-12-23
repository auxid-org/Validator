#!/usr/bin/env python3
"""Runs the validator on tests/strict/*.cpp and tests/emit/*.cpp and compares every report with the
`expect:` comments.

A report on a line that expects none is a failure, and so is an expected report that does not come.
"""
import json
import pathlib
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

ROOT = pathlib.Path(__file__).resolve().parent.parent
TOOL = pathlib.Path(sys.argv[1])
FLAGS = ["--", "-std=c++20", "-fno-exceptions", "-D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_FAST", "-fsanitize=signed-integer-overflow,integer-divide-by-zero,shift-exponent,float-cast-overflow", "-fsanitize-trap=signed-integer-overflow,integer-divide-by-zero,shift-exponent,float-cast-overflow", f"-I{ROOT}/include"]


def run(path):
    expected = set()
    for number, line in enumerate(path.read_text().splitlines(), 1):
        for rule in re.findall(r"expect: ([\w-]+)", line):
            expected.add((number, rule))
    done = subprocess.run([TOOL, "emit-lean" if path.parent.name == "emit" else "check", "--compliance=off", "--json", path, *FLAGS], capture_output=True, text=True)
    if done.returncode not in (0, 1):
        return path, len(expected), [f"the validator failed:\n{done.stderr}"]
    reported = json.loads(done.stdout)["diagnostics"]
    reported = [d for d in reported if d["rule"] not in ("not-checked", "not-linked")]  # tests/compliance.py and link.py have these.
    # `reason: text` on the marked line says which reason the tool must have read there.
    reasons = {(n, m[1].strip()) for n, line in enumerate(path.read_text().splitlines(), 1) if (m := re.search(r"// reason: (.*)", line))}
    found = {(d["line"], d["rule"]) for d in reported if pathlib.Path(d["file"]).name == path.name}
    problems = [f"{path.name}:{n}: missed [{r}]" for n, r in sorted(expected - found)]
    problems += [
        f"{path.name}:{d['line']}: unexpected: {d['text']} [{d['rule']}]"
        for d in reported
        if (d["line"], d["rule"]) not in expected or pathlib.Path(d["file"]).name != path.name
    ]
    read = {(int(t["where"].rsplit(":", 1)[1]), t["reason"]) for t in json.loads(done.stdout)["trusted"]}
    problems += [f"{path.name}:{n}: the reason was not read as: {text}" for n, text in sorted(reasons - read)]
    return path, len(expected), problems


with ThreadPoolExecutor() as pool:
    results = list(pool.map(run, sorted(ROOT.glob("tests/strict/*.cpp")) + sorted(ROOT.glob("tests/emit/*.cpp"))))
for path, count, problems in results:
    print(f"{path.name}: {count} expected reports, {len(problems)} problems")
    for p in problems:
        print("  " + p)
sys.exit(any(p for _, _, p in results))
