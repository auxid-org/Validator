#!/usr/bin/env python3
"""Shows how much of an existing project Strict would accept today, and what stands in the way of the rest.

usage: survey.py <auvld> <build directory with compile_commands.json> <source root> [path filter] [extra validator args]
"""
import collections
import json
import os
import pathlib
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

tool, build, source = (pathlib.Path(a).resolve() for a in sys.argv[1:4])
only = re.compile(sys.argv[4] if len(sys.argv) > 4 else "")
files = sorted({c["file"] for c in json.loads((build / "compile_commands.json").read_text())
                if c["file"].startswith(str(source)) and not c["file"].endswith(".c")})


def run(path):
    done = subprocess.run([tool, "check", "--profile=strict", "--json", "-p", build,
                           *sys.argv[5:], path], capture_output=True, text=True)
    return path, json.loads(done.stdout) if done.returncode in (0, 1) else None, done.stderr


def kind(reason):
    """Groups reasons that differ only in a name."""
    return re.sub(r"^'[^']*'", "'…'", re.sub(r": '[^']*'", ": '…'", reason)) if "unknown-library" not in reason else reason


checked, refused, lost = set(), collections.defaultdict(set), []
with ThreadPoolExecutor(os.cpu_count()) as pool:
    for path, result, err in pool.map(run, files):
        if result is None:
            lost.append((path, err.strip()[-300:]))
            continue
        here = lambda name: name.startswith(str(source)) and only.search(name[len(str(source)):])
        checked |= {n for n in result["strict_functions"] if here(n)}
        for name, reasons in result["strict_functions_refused"].items():
            if here(name):
                refused[name] |= {kind(r) for r in reasons}

print(f"{len(files)} files, {len(lost)} could not be read")
for path, err in lost:
    print(f"  {path}: {err}")
print(f"{len(checked)} functions checked, {len(checked) - len(refused)} accepted "
      f"({100 * (len(checked) - len(refused)) // max(1, len(checked))}%)\n")
seen, alone = collections.Counter(), collections.Counter()
for reasons in refused.values():
    seen.update(reasons)
    if len(reasons) == 1:
        alone.update(reasons)
print("blocks  alone  reason")
for reason, n in seen.most_common(60):
    print(f"{n:6} {alone[reason]:6}  {reason[:170]}")

# What to build first: the reasons whose removal, one after another, frees the most functions.
print("\nin order of functions freed")
left, freed = {n: set(r) for n, r in refused.items()}, 0
for _ in range(20):
    score = collections.Counter()
    for r in left.values():
        for x in r:
            score[x] += 1 / len(r) ** 2
    if not score:
        break
    best = score.most_common(1)[0][0]
    for n in list(left):
        left[n].discard(best)
        if not left[n]:
            del left[n]
            freed += 1
    print(f"{freed:6}  {best[:170]}")
