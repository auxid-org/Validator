#!/usr/bin/env python3
"""Checks the output for AI agents, `explain`, and what --since says about changes that make the validator check less.

usage: agent.py <auxid-validator>
"""
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
from common import HARDENED, INCLUDE, PROBES, ROOT, SDK, remove_tree

TOOL = pathlib.Path(sys.argv[1]).resolve()
FLAGS = ["-std=c++20", "-fno-exceptions", "-fno-rtti", INCLUDE, *HARDENED, *PROBES, *SDK]
failures = []


def expect(name, ok, detail=""):
    if not ok:
        failures.append(f"{name}\n{detail}")


def tool(cwd, *args):
    done = subprocess.run([TOOL, *args], capture_output=True, text=True, cwd=cwd)
    return done.returncode, done.stdout, done.stderr


def check(cwd, *args, files=("a.cpp",)):
    return tool(cwd, "check", "--agent", *args, *files, "--", *FLAGS)


# ---- Every rule is explained.
used = set()
for f in (ROOT / "src/validator").glob("*.cpp"):
    text = f.read_text()
    used |= set(re.findall(r'(?:error|warning|diagnostic|add)\([^;"]*"([a-z]+(?:-[a-z]+)*)",', text))
    used |= set(re.findall(r'\[([a-z]+-[a-z]+|unproven)\]\\n"', text))
for f in (ROOT / "tests").rglob("*.cpp"):
    for rules in re.findall(r"// expect: ([a-z-]+(?:, [a-z-]+)*)", f.read_text()):
        used |= set(rules.split(", "))
used |= {line.split()[1] for line in (ROOT / "tests/validator/attacks/expected.txt").read_text().splitlines() if line.strip()}
# The kinds of places that one not-compliant report counts. They are never the name of a report.
used -= {"exceptions", "global-new", "iostream", "rtti", "trailing-return"}
code, out, _ = tool(ROOT, "explain")
known = [line for line in out.splitlines() if line and not line.startswith(" ")]
expect("explain lists its rules in order", code == 0 and known == sorted(known) and len(known) > 40, out)
expect("every rule is explained", len(used) > 40 and used <= set(known), f"missing: {sorted(used - set(known))}")
expect("explain one", tool(ROOT, "explain", "maybe-empty")[1].startswith("maybe-empty\n"))
expect("explain an unknown one", tool(ROOT, "explain", "nonsense")[0] == 2)

HEAD = "#include <auxid/validator.hpp>\n#include <memory>\n#include <string>\n#include <vector>\nAU_PROFILE(strict);\n"
GOOD = HEAD + "auto f(const std::vector<int> &v) -> int\n{\n  return v[0];\n}\n"
EMPTY = "auto g{0}(const std::unique_ptr<int> &p) -> int\n{{\n  return *p;\n}}\n"
STALE = "auto h(std::vector<int> &v) -> int\n{\n  const int &r = v[0];\n  v.clear();\n  return r;\n}\n"
UNSAID = "auto k(const std::string &a, const std::string &b) -> const std::string &\n{\n  return a.empty() ? b : a;\n}\n"

with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
    d = pathlib.Path(d).resolve()
    a = d / "a.cpp"

    a.write_text(GOOD)
    code, out, _ = check(d)
    expect("clean", code == 0 and out == "validator: PASSED, 0 errors, 0 warnings, 1 Strict function checked\n", out)

    (d / "plain.cpp").write_text("auto f() -> int { return 1; }\n")
    code, out, _ = check(d, files=("plain.cpp",))
    expect("a file without a profile", code == 0 and out.startswith("validator: NOTHING CHECKED, 0 errors") and "1 file NOT borrow checked" in out, out)
    # Refused, but it is not missing a value after it.
    (d / "seh.cpp").write_text("auto f() -> int\n{\n  __try\n  {\n    return 1;\n  }\n  __except (1)\n  {\n    return 2;\n  }\n}\n")
    code, out, _ = tool(d, "check", "--agent", "--profile=strict", "--compliance=off", "seh.cpp", "--", "-std=c++20",
                        "--target=x86_64-unknown-windows-msvc", "-fms-extensions")
    expect("__try", code == 1 and "SEHTryStmt" in out and "missing-return" not in out, out)

    # A limit that is fine for a program can be too high for a kernel.
    (d / "deep.cpp").write_text("#include <auxid/validator.hpp>\nAU_PROFILE(strict);\nauto f(int depth) -> int\n{\n  if (depth > 100)\n    return 0;\n  return f(depth + 1);\n}\n")
    said = {stack: check(d, *([f"--stack={stack}"] if stack else []), files=("deep.cpp",)) for stack in ("", "8M", "128 KB", "24K", "24576", "0", "2G", "x")}
    expect("deep enough", all("warning recursion" not in said[s][1] for s in ("", "8M", "128 KB")), str(said))
    expect("not in a small stack", all("a limit of 100 is too high. A stack of 24 KB has 245 bytes for each" in said[s][1] for s in ("24K", "24576")), str(said))
    expect("not a size", all(said[s][0] == 2 and "--stack needs a size" in said[s][2] for s in ("0", "2G", "x")), str(said))

    # A variable that a header only declares gets its value elsewhere. Clang's check needs this flag, as kernels use it.
    (d / "declared.hpp").write_text("#pragma once\nint read_it();\nextern int g_there;\nextern \"C\" int g_in_c;\nstatic const int LATE = read_it();\n")
    (d / "uses.cpp").write_text('#include <auxid/validator.hpp>\n#include "declared.hpp"\nAU_PROFILE(strict);\nauto f() -> int { return 1; }\n')
    code, out, _ = tool(d, "check", "--agent", "--limit=0", "--profile=strict", "uses.cpp", "--", *FLAGS, "-fno-threadsafe-statics")
    expect("only declared", "'LATE' may be" in out and "'g_in_c' may be" not in out and "'g_there' may be" not in out, out)

    # The result is a global, but it counts as a borrow of the number until somebody says so.
    CHIP = ("#include <auxid/validator.hpp>\nAU_PROFILE(strict);\nstruct Chip { int id = 0; };\nconstinit const Chip g_chip{};\n"
            "auto find(int &pin) -> const Chip &%s { pin = 1; return g_chip; }\n"
            "auto f() -> int { int pin = 0; const Chip &chip = find(pin); pin = 3; return chip.id; }\n")
    (d / "chip.cpp").write_text(CHIP % "")
    code, out, _ = check(d, files=("chip.cpp",))
    expect("how to say that it is a global", code == 1 and "invalidated-borrow" in out and "write AU_IN(static) on the result" in out, out)
    (d / "chip.cpp").write_text(CHIP % " AU_IN(static)")
    code, out, _ = check(d, files=("chip.cpp",))
    expect("a global", code == 0, out)

    a.write_text(GOOD + STALE)
    code, out, _ = check(d)
    lines = out.splitlines()
    expect("failed", code == 1 and lines[0].startswith("validator: FAILED, 1 error, 0 warnings"), out)
    expect("one line with its notes", re.match(r"a\.cpp:14:\d+ error invalidated-borrow: .* \| 12 .* \| 13 ", lines[1]), out)
    expect("the fix, once", out.count("\ninvalidated-borrow (1): ") == 1 and " Fix: " in out, out)
    expect("same every time", all(check(d)[1] == out for _ in range(2)))

    a.write_text(GOOD + STALE + EMPTY.format(1) + EMPTY.format(2) + UNSAID)
    code, out, _ = check(d)
    lines = out.splitlines()
    expect("what others depend on is first", " missing-lifetime: " in lines[1], out)
    expect("the same report twice is one line", re.search(r"a\.cpp:18:\d+,22:\d+ error maybe-empty", out)
           and "maybe-empty (2)" in out, out)

    a.write_text(HEAD + "".join(EMPTY.format(i).replace("&p", f"&p{i}").replace("*p", f"*p{i}")
                                for i in range(7)))
    code, out, _ = check(d, "--limit=3")
    expect("limit", out.count(" error maybe-empty: ") == 3 and "--limit=0 to see them: maybe-empty 4" in out
           and out.startswith("validator: FAILED, 7 errors"), out)
    expect("no limit", check(d, "--limit=0")[1].count(" error maybe-empty: ") == 7)

    a.write_text(GOOD + "auto broken( -> int;\n")
    code, out, _ = check(d)
    expect("cannot be parsed", code == 2 and out.startswith("validator: INCOMPLETE") and "could not be parsed" in out, out)

    a.write_text("auto f() -> int { return 1; }\n")
    code, out, _ = check(d)
    expect("not checked", code == 0 and "1 file NOT borrow checked" in out.splitlines()[0] and "not-checked (1)" in out, out)
    expect("two formats", tool(d, "check", "--agent", "--json", "a.cpp", "--", *FLAGS)[0] == 2)

    # ---- The verdict has to include the proofs.
    PROVEN = HEAD + "auto one(int n) -> int\n{\n  AU_PROVEN;\n  AU_ENSURES(r, r == n);\n  return n;\n}\n"

    def lean(text, command, *args):
        a.write_text(text)
        return tool(d, command, "--agent", *args, "a.cpp", "--", *FLAGS)

    code, out, _ = lean(PROVEN, "emit-lean", "--verify")
    expect("stale", code == 1 and "validator: FAILED" in out and "Lean files: FAILED" in out and "PASSED" not in out, out)
    code, out, _ = lean(PROVEN, "emit-lean")
    expect("written", code == 0 and "validator: PASSED" in out and "Lean files: ok" in out, out)
    code, out, _ = lean(PROVEN + STALE, "emit-lean")
    expect("errors come first", code == 1 and "Lean files: NOT DONE" in out, out)
    code, out, _ = lean(PROVEN, "prove")
    expect("proven automatically", code == 0 and "validator: PASSED" in out and "proofs: ok" in out, out)
    code, out, _ = lean(PROVEN.replace("return n;", "return 5;"), "prove")
    expect("no proof", code == 1 and "validator: FAILED" in out and "proofs: FAILED" in out and "PASSED" not in out, out)

    # ---- What a change does to the checks.
    def git(*args):
        subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@example.com", "-c", "commit.gpgsign=false", *args],
                       cwd=d, check=True, capture_output=True)

    BEFORE = HEAD + '''auto text(const std::string &s AU_IN(a)) -> const std::string &AU_IN(a)
{
  return s;
}
auto half(int n) -> int
{
  AU_REQUIRES(n > 0);
  return n / 2;
}
AU_TRUSTED("reads one number") auto read(const int &p) -> int
{
  return p;
}
'''.replace("&s AU_IN(a)", "&AU_IN(a) s")
    a.write_text(BEFORE)
    (d / "CMakeLists.txt").write_text("add_compile_options(-fsanitize=undefined)\n")
    git("init", "-q")
    git("add", ".")
    git("commit", "-qm", "before")

    def silenced(name, code_text, *wanted, other=None):
        a.write_text(code_text)
        for path, text in (other or {}).items():
            (d / path).write_text(text)
        _, out, err = check(d, "--since=HEAD")
        found = re.findall(r"^(\S+?):\d+\S* warning silenced: (.*)$", out, re.M)
        expect(name, sorted(found) == sorted(wanted), f"wanted {wanted}\nfound {found}\n{out}{err}")
        git("checkout", "-q", ".")
        git("clean", "-qfd")

    silenced("no change", BEFORE)
    silenced("other changes", BEFORE.replace("n / 2", "n / 3") + "// AU_TRUSTED in a comment\n")
    parts = BEFORE.split("auto half")
    silenced("moved code", HEAD + "auto half" + parts[1] + parts[0][len(HEAD):])
    silenced("trusted block", BEFORE.replace("  return n / 2;", '  AU_TRUSTED("fine") { return n / 2; }'),
             ("a.cpp", 'new since HEAD: AU_TRUSTED("fine")'))
    silenced("another one with the same reason",
             BEFORE.replace("  return n / 2;", '  AU_TRUSTED("reads one number") { return n / 2; }'),
             ("a.cpp", 'new since HEAD: AU_TRUSTED("reads one number")'))
    silenced("requirement", BEFORE.replace("  AU_REQUIRES(n > 0);\n", ""), ("a.cpp", "gone since HEAD: AU_REQUIRES(n > 0)"))
    silenced("weaker requirement", BEFORE.replace("n > 0", "n > -9"), ("a.cpp", "gone since HEAD: AU_REQUIRES(n > 0)"))
    silenced("lifetime", BEFORE.replace("&AU_IN(a)\n", "&AU_IN(static)\n"),
             ("a.cpp", "new since HEAD: AU_IN(static)"), ("a.cpp", "changed since HEAD: AU_IN(a)"))
    silenced("profile", BEFORE.replace("AU_PROFILE(strict)", "AU_PROFILE(legacy)"),
             ("a.cpp", "new since HEAD: AU_PROFILE(legacy)"), ("a.cpp", "gone since HEAD: AU_PROFILE(strict)"))
    silenced("build flag", BEFORE, ("CMakeLists.txt", "gone since HEAD: -fsanitize=undefined"),
             other={"CMakeLists.txt": "add_compile_options(-O2)\n"})
    silenced("flags that check less", BEFORE, ("CMakeLists.txt", "gone since HEAD: -fsanitize=undefined"),
             ("CMakeLists.txt", "new since HEAD: -fno-sanitize=undefined"), ("CMakeLists.txt", "new since HEAD: -ffast-math"),
             other={"CMakeLists.txt": "add_compile_options(-fno-sanitize=undefined -ffast-math)\n"})
    silenced("sortable", BEFORE + 'struct AU_SORTABLE("yes") Z { int a; };\n', ("a.cpp", 'new since HEAD: AU_SORTABLE("yes")'))
    silenced("new file", BEFORE, ("b.cpp", 'new since HEAD: AU_TRUSTED("x")'),
             other={"b.cpp": 'AU_TRUSTED("x") auto z() -> int;\n'})
    # Before the first commit, everything is new.
    shutil.move(d / ".git", d / "git-before")
    git("init", "-q")
    silenced_first = check(d, "--since=HEAD")
    expect("no commit yet", 'new since HEAD: AU_TRUSTED("reads one number")' in silenced_first[1] and "INCOMPLETE" not in silenced_first[1], str(silenced_first))
    git("add", ".")
    silenced_first = check(d, "--since=HEAD")
    expect("nothing but added files", 'new since HEAD: AU_TRUSTED("reads one number")' in silenced_first[1], str(silenced_first))
    remove_tree(d / ".git")
    shutil.move(d / "git-before", d / ".git")
    code, out, _ = check(d, "--since=nothing")
    expect("unknown commit", code == 2 and "INCOMPLETE" in out and "changes could not be read" in out, out)
    a.write_text(BEFORE.replace("  AU_REQUIRES(n > 0);\n", ""))
    done = tool(d, "check", "--since=HEAD", "a.cpp", "--", *FLAGS)
    expect("in plain text too", done[0] == 0 and "gone since HEAD: AU_REQUIRES(n > 0) [silenced]" in done[1], done[1])

print(f"{len(used)} rules in use, {len(failures)} problems")
print("\n".join(failures))
sys.exit(bool(failures))
