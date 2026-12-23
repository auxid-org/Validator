#!/usr/bin/env python3
"""Checks that the example is proven, and that broken code and dishonest proofs are refused.

Each case copies an example to its own directory, changes one thing, and runs `prove`.
"""
import pathlib
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = pathlib.Path(__file__).resolve().parent.parent
TOOL = pathlib.Path(sys.argv[1])

HEAD = "import «arena.gen»\nopen Cpp.arena\n"
STATEMENT = "theorem Cpp.arena.place.proof : Cpp.arena.place.Spec := by\n"
FORGED = """
import Lean
open Lean
run_meta do
  let env ← getEnv
  let decl := Declaration.thmDecl {
    name := `Cpp.arena.place.proof, levelParams := [], type := .const `Cpp.arena.place.Spec [], value := .const ``True.intro [] }
  match env.addDeclCore 0 0 decl none false with
  | .ok env => setEnv env
  | .error _ => throwError "refused"
"""

# name, (old, new) in arena.cpp, replacement proof file, text that must appear (only the unchanged ones succeed)
CASES = [
    ("unchanged", None, None, "checked by Lean's kernel and by nanoda"),
    # The C++ is wrong, so the honest proof must stop working.
    ("off by one", ("size > left - padding", "size > left - padding + 1"), None, "the proof does not hold"),
    ("no overflow check", ("padding > left || ", ""), None, "the proof does not hold"),
    ("wrong mask", ("& (align - 1);\n    const uint64_t left", "& align;\n    const uint64_t left"), None, "the proof does not hold"),
    ("wrong start", ("Slot{start, start + size}", "Slot{used, used + size}"), None, "the proof does not hold"),
    ("missing requirement", ("AU_REQUIRES(is_power_of_two(align));", ""), None, "the proof does not hold"),
    # The proof is dishonest.
    ("sorry", None, HEAD + STATEMENT + "  sorry\n", "depends on [sorryAx]"),
    ("own axiom", None, HEAD + "axiom trust : Cpp.arena.place.Spec\n" + STATEMENT + "  exact trust\n", "depends on [trust]"),
    ("weaker statement", None, HEAD + "theorem Cpp.arena.place.proof : True := trivial\n", "does not have the type"),
    ("no theorem", None, HEAD, "no theorem named"),
    ("no proof file", None, "", "missing"),
    ("bypassing the kernel", None, FORGED.replace("import Lean\n", "import Lean\nimport «arena.gen»\n", 1), "kernel rejected it"),
    ("native_decide", None, HEAD + "theorem t : (2 : Nat) + 2 = 4 := by native_decide\n" + STATEMENT + "  exact absurd t (by sorry)\n", "depends on"),
]

# The same for the loop example.
LOOP_CASES = [
    ("loop: unchanged", None, None, "checked by Lean's kernel and by nanoda"),
    ("loop: never finishes", ("high - low > 1", "high - low > 0"), None, "the proof does not hold"),
    ("loop: stops early", ("high - low > 1", "high - low > 2"), None, "the proof does not hold"),
    ("loop: wrong comparison", ("middle * middle <= x", "middle * middle < x"), None, "the proof does not hold"),
    ("loop: starts too low", ("high = 65536", "high = 65535"), None, "the proof does not hold"),
    ("loop: wraps around", ("high = 65536", "high = 1ull << 40"), None, "the proof does not hold"),
    ("loop: no progress", ("low = middle;", "low = low;"), None, "the proof does not hold"),
    ("loop: leaves too early", ("      else\n        high = middle;", "      else\n        break;"), None, "the proof does not hold"),
]


def run(case):
    example = "isqrt" if case[0].startswith("loop") else "arena"
    name, change, proof, expected = case
    with tempfile.TemporaryDirectory() as tmp:
        here = pathlib.Path(tmp)
        for f in (ROOT / "examples" / example).glob("*.*"):
            if not f.name.endswith(".gen.lean"):
                shutil.copy(f, here)
        if change:
            source = (here / f"{example}.cpp").read_text()
            if source.count(change[0]) != 1:
                return name, f"the change does not apply to {example}.cpp: {change[0]!r}"
            (here / f"{example}.cpp").write_text(source.replace(*change))
        if proof == "":
            (here / f"{example}.proof.lean").unlink()
        elif proof:
            (here / f"{example}.proof.lean").write_text(proof)
        done = subprocess.run([TOOL, "prove", here / f"{example}.cpp", "--", "-std=c++20", "-D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_FAST", "-fsanitize=signed-integer-overflow,integer-divide-by-zero,shift-exponent,float-cast-overflow", "-fsanitize-trap=signed-integer-overflow,integer-divide-by-zero,shift-exponent,float-cast-overflow", f"-I{ROOT}/include"],
                              capture_output=True, text=True)
        out = done.stdout + done.stderr
        good = done.returncode == (0 if name.endswith("unchanged") else 1) and expected in out
        return name, None if good else f"exit {done.returncode}, expected {expected!r}:\n{out[-1500:]}"


with ThreadPoolExecutor(4) as pool:
    results = list(pool.map(run, CASES + LOOP_CASES))
for name, problem in results:
    print(f"{'FAIL' if problem else 'ok'}: {name}")
    if problem:
        print("  " + problem.replace("\n", "\n  "))
sys.exit(any(p for _, p in results))
