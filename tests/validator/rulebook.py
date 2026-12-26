#!/usr/bin/env python3
"""Checks every example in docs/rules.md and docs/checks.md: each line with `// refused: rule` is an error of that rule, each
with `// warned: rule` a warning, and no other line is reported. Every report has to be in both.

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
START = "".join(f"#include <{h}>\n" for h in ("auxid/validator.hpp", "algorithm", "array", "bit", "cstddef", "memory", "optional", "span", "string", "string_view", "utility", "vector")) + \
    "AU_PROFILE(strict);\n"
TEXT = (ROOT / "docs/rules.md").read_text()
CHECKS = (ROOT / "docs/checks.md").read_text()
# Those that need other flags, libraries or several files, or that are reported for the first line of a file.
OTHER = {"exception", "finite-loops", "not-checked", "not-compliant", "not-linked", "not-translatable", "signed-digits", "stack-probes",
         "unchecked-arithmetic", "unhardened"}
MARK = r"// (?:refused|warned): ([a-z-]+)"


def check(example):
    doc, line, code = example
    offset = line - START.count("\n")  # From a line of the program to one of the document.
    wanted = {(line + i, rule) for i, text in enumerate(code.split("\n"), 1) for rule in re.findall(MARK, text)}
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
        path = pathlib.Path(tmp) / "a.cpp"
        path.write_text(START + code)
        done = subprocess.run([TOOL, "check", "--compliance=off", "--json", *(["--inputs=200"] if doc == "checks.md" else []), path, "--", *FLAGS, *(["-fexceptions"] if "refused: exception-border" in code else [])], capture_output=True, text=True)
    if done.returncode not in (0, 1):
        return [f"{doc}:{line}: cannot be read: {done.stderr}"]
    all_found = [d for d in json.loads(done.stdout)["diagnostics"] if d["rule"] not in ("not-linked", "not-checked") and (doc == "rules.md" or d["severity"] == "error" or f"// warned: {d['rule']}" in code)]
    found = {(d["line"] + offset, d["rule"]) for d in all_found}
    return [f"{doc}:{n}: not refused by {r}" for n, r in sorted(wanted - found)] + \
        [f"{doc}:{d['line'] + offset}: refused: {d['text']} [{d['rule']}]" for d in all_found if (d["line"] + offset, d["rule"]) not in wanted]


def examples_in(doc, text):
    return [(doc, text[:m.start(1)].count("\n"), m[1]) for m in re.finditer(r"^```cpp\n(.*?)^```$", text, re.S | re.M)]


examples = examples_in("rules.md", TEXT)
examples += [(doc, line, code) for doc, line, code in examples_in("checks.md", CHECKS)
             if not OTHER & set(re.findall(MARK, code)) and not re.search(r"^// [a-z_]+\.[a-z]+|found with|AU_PROFILE|#include", code, re.M)]
with ThreadPoolExecutor() as pool:
    problems = [p for found in pool.map(check, examples) for p in found]
numbers = [int(n) for n in re.findall(r"^\*\*R(\d+)\. ", TEXT, re.M)]
if numbers != list(range(1, len(numbers) + 1)):
    problems.append(f"the rules are not numbered in order: {numbers}")
# Every report has a place in section 10.
explained = {line for line in subprocess.run([TOOL, "explain"], capture_output=True, text=True).stdout.splitlines() if line and line[0] != " "}
listed = set(re.findall(r"`([a-z]+(?:-[a-z]+)*)`", TEXT[TEXT.index("\n## 10."):]))
problems += [f"no rule for the report {r}" for r in sorted(explained - listed)]
headings = {m for m in re.findall(r"^### ([a-z]+(?:-[a-z]+)*)$", CHECKS, re.M)}
problems += [f"checks.md does not explain {r}" for r in sorted(explained - headings)]
problems += [f"checks.md explains {r}, which does not exist" for r in sorted(headings - explained)]
problems += [f"checks.md does not list {r}" for r in sorted(explained) if f"| [`{r}`](#{r}) |" not in CHECKS]
problems += [f"rules.md names R{n}, which does not exist" for n in sorted({int(n) for n in re.findall(r"\bR(\d+)\b", TEXT)} - set(numbers))]
for p in problems:
    print(p)
print(f"{len(numbers)} rules, {len(examples)} examples, {len(problems)} problems")
sys.exit(bool(problems) or not examples)
