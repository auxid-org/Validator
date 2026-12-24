#!/usr/bin/env python3
"""Checks every example in docs/rules.md: each line with `// refused: rule` is reported by that rule, and no other line is.
Every report that the validator knows has to belong to a rule.

usage: rulebook.py <auxid-validator>
"""
import json
import pathlib
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
from common import CHECKED, HARDENED, INCLUDE, ROOT

TOOL = sys.argv[1]
FLAGS = ["-std=c++20", "-fno-exceptions", *HARDENED, *CHECKED, INCLUDE]
START = "".join(f"#include <{h}>\n" for h in ("auxid/validator.hpp", "algorithm", "cstddef", "memory", "string", "string_view", "utility", "vector")) + \
    "AU_PROFILE(strict);\n"
TEXT = (ROOT / "docs/rules.md").read_text()


def check(example):
    line, code = example
    offset = line - START.count("\n")  # From a line of the program to one of the document.
    wanted = {(line + i, rule) for i, text in enumerate(code.split("\n"), 1) for rule in re.findall(r"// refused: ([a-z-]+)", text)}
    with tempfile.TemporaryDirectory() as tmp:
        path = pathlib.Path(tmp) / "a.cpp"
        path.write_text(START + code)
        done = subprocess.run([TOOL, "check", "--compliance=off", "--json", path, "--", *FLAGS], capture_output=True, text=True)
    if done.returncode not in (0, 1):
        return [f"rules.md:{line}: cannot be read: {done.stderr}"]
    all_found = [d for d in json.loads(done.stdout)["diagnostics"] if d["rule"] not in ("not-linked", "not-checked")]
    found = {(d["line"] + offset, d["rule"]) for d in all_found}
    return [f"rules.md:{n}: not refused by {r}" for n, r in sorted(wanted - found)] + \
        [f"rules.md:{d['line'] + offset}: refused: {d['text']} [{d['rule']}]" for d in all_found if (d["line"] + offset, d["rule"]) not in wanted]


examples = [(TEXT[:m.start(1)].count("\n"), m[1]) for m in re.finditer(r"^```cpp\n(.*?)^```$", TEXT, re.S | re.M)]
with ThreadPoolExecutor() as pool:
    problems = [p for found in pool.map(check, examples) for p in found]
numbers = [int(n) for n in re.findall(r"^\*\*R(\d+)\. ", TEXT, re.M)]
if numbers != list(range(1, len(numbers) + 1)):
    problems.append(f"the rules are not numbered in order: {numbers}")
# Every report has a place in section 10.
explained = {line for line in subprocess.run([TOOL, "explain"], capture_output=True, text=True).stdout.splitlines() if line and line[0] != " "}
listed = set(re.findall(r"`([a-z]+(?:-[a-z]+)*)`", TEXT[TEXT.index("\n## 10."):]))
problems += [f"no rule for the report {r}" for r in sorted(explained - listed)]
problems += [f"rules.md names R{n}, which does not exist" for n in sorted({int(n) for n in re.findall(r"\bR(\d+)\b", TEXT)} - set(numbers))]
for p in problems:
    print(p)
print(f"{len(numbers)} rules, {len(examples)} examples, {len(problems)} problems")
sys.exit(bool(problems) or not examples)
