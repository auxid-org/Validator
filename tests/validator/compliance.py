#!/usr/bin/env python3
"""Checks that code which is not compliant, or was not borrow checked, never looks as if it had passed.

Every line marked `// not-compliant` or `// not-checked` has to be listed, and no other.
"""
import json
import pathlib
import re
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
from common import CHECKED, HARDENED, INCLUDE, ROOT

TOOL = pathlib.Path(sys.argv[1])
HERE = ROOT / "tests/validator/compliance"
FLAGS = ["-std=c++20", INCLUDE, *HARDENED, *CHECKED]
OFF = ["-fno-exceptions", "-fno-rtti"]
bad = []


def check(name, file, options=(), flags=OFF, json_out=True):
    args = [TOOL, "check", *options, *(["--json"] if json_out else []), HERE / file, "--", *FLAGS, *flags]
    done = subprocess.run(args, capture_output=True, text=True)
    if done.returncode not in (0, 1):
        bad.append(f"{name}: the validator failed:\n{done.stderr}")
        return 2, []
    return done.returncode, json.loads(done.stdout)["diagnostics"] if json_out else done.stdout


def expect(name, ok, detail=""):
    print(f"{'ok  ' if ok else 'FAIL'} {name}")
    if not ok:
        bad.append(f"{name}: {detail}")


def lines(diagnostics, rule):
    return {n["line"] for d in diagnostics if d["rule"] == rule for n in d["notes"]}


def marked(file, rule):
    return {n for n, line in enumerate((HERE / file).read_text().splitlines(), 1) if re.search(rf"// {rule}\b", line)}


for file, flags in (("no_profile.cpp", OFF), ("rules.cpp", ["-fno-exceptions"]), ("clean.cpp", OFF)):
    code, found = check(file, file, flags=flags)
    for rule in ("not-compliant", "not-checked"):
        got = lines(found, rule) - ({1} if file == "rules.cpp" else set())  # Line 1: RTTI is on, which it needs.
        want = marked(file, rule)
        expect(f"{file}: {rule}", got == want, f"missed {sorted(want - got)}, unexpected {sorted(got - want)}")
    expect(f"{file}: only warns", code == 0 or any(d["severity"] == "error" for d in found), found)

_, found = check("flags", "clean.cpp", flags=[])
text = " ".join(n["text"] for d in found for n in d["notes"])
expect("RTTI is noticed, and exceptions are allowed", "RTTI on" in text and "exceptions" not in text, found)

code, found = check("no profile", "no_profile.cpp")
expect("a file without a profile says so", any("no AU_PROFILE" in d["text"] for d in found) and code == 0, found)
code, _ = check("no profile", "no_profile.cpp", ["--compliance=error"])
expect("--compliance=error fails for it", code == 1, code)
code, found = check("no profile", "no_profile.cpp", ["--compliance=off"])
expect("--compliance=off still says that it was not checked", [d["rule"] for d in found] == ["not-checked"], found)
_, out = check("no profile", "no_profile.cpp", json_out=False)
expect("the last line says so too", "1 file was not borrow checked" in out, out)

code, found = check("strict", "no_profile.cpp", ["--profile=strict"])
missing = {d["line"] for d in found if d["rule"] == "missing-lifetime" and d["severity"] == "error"}
expect("Strict fails without lifetimes", code == 1 and missing == marked("no_profile.cpp", "not-checked"), found)
expect("Strict was checked", not any(d["rule"] == "not-checked" for d in found), found)

code, found = check("conditions", "conditions.cpp", ["--profile=strict", "--compliance=off"])
expect("a condition in trusted code is trusted too", code == 0, found)

code, _ = check("clean", "clean.cpp", ["--compliance=error"])
expect("clean code passes --compliance=error", code == 0, code)

print("\n".join(bad))
sys.exit(bool(bad))
