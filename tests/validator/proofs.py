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

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
from common import CHECKED, HARDENED, INCLUDE, ROOT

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
    # Too hard to be found automatically.
    ("no theorem", None, HEAD, "no proof was found for 'arena::place'"),
    ("no proof file", None, "", "no proof was found for 'arena::place'"),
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


# Requirements that nothing satisfies prove anything, so some value has to. name, the requirement, proof file.
NEVER = '''#include <auxid/validator.hpp>
AU_PROFILE(strict);
struct Point { int x; bool on; };
auto same(int n) -> int
{
  int i = 0;
  while (i < 3)
    ++i;
  return n;
}
auto f(int n, Point p) -> int
{
  AU_PROVEN;
  AU_REQUIRES(WHAT);
  AU_ENSURES(r, r == n);
  return n;
}
'''
PROOF = """import «f.gen»
theorem Cpp.f.proof : Cpp.f.Spec := by
  intro n p h
  exact ⟨n, rfl, by simp [Cpp.f.Ensures]⟩
"""
BY_HAND = PROOF + """theorem Cpp.f.possible : Cpp.f.Possible :=
  ⟨5#32, { x := 0#32, on := true }, by decide⟩
"""
BY_HAND_LOOP = PROOF + """theorem count : ∃ r, Auxid.loop Cpp.same.loop1 ({ i := 0#32 } : Cpp.same.loop1.State) = .ok r := by
  refine ⟨({ i := 3#32 } : Cpp.same.loop1.State), ?_⟩
  rw [Auxid.loop]; show Auxid.loop Cpp.same.loop1 ({ i := 1#32 } : Cpp.same.loop1.State) = _
  rw [Auxid.loop]; show Auxid.loop Cpp.same.loop1 ({ i := 2#32 } : Cpp.same.loop1.State) = _
  rw [Auxid.loop]; show Auxid.loop Cpp.same.loop1 ({ i := 3#32 } : Cpp.same.loop1.State) = _
  rw [Auxid.loop]; rfl
theorem Cpp.f.possible : Cpp.f.Possible := by
  refine ⟨5#32, { x := 0#32, on := true }, ?_⟩
  obtain ⟨r, h⟩ := count
  simp [Cpp.f.Requires, Cpp.same, h]
"""
NEVER_CASES = [
    ("requirement: unchanged", "n > 0 && p.on && p.x < -1000", PROOF, "checked by Lean's kernel and by nanoda"),
    ("requirement: rare, unchanged", "n % 77 == 5 && n > 100", PROOF, "checked by Lean's kernel and by nanoda"),
    ("requirement: never true", "n > 0 && n < 0", PROOF, "its AU_REQUIRES may never be true"),
    ("requirement: always undefined", "n / 0 == 1", PROOF, "its AU_REQUIRES may never be true"),
    ("requirement: hard to find", "(n ^ 0x5a5a5a5a) == 1234567", PROOF, "its AU_REQUIRES may never be true"),
    ("requirement: hard to find, by hand, unchanged", "(n ^ 0x5a5a5a5a) == 1234567",
     BY_HAND.replace("5#32", "1514704093#32"), "checked by Lean's kernel and by nanoda"),
    ("requirement: wrong value by hand", "(n ^ 0x5a5a5a5a) == 1234567", BY_HAND, "the proof does not hold"),
    ("requirement: assumed", "n > 0 && n < 0", PROOF + "axiom Cpp.f.possible : Cpp.f.Possible\n", "its AU_REQUIRES may never be true"),
    ("requirement: sorry", "n > 0 && n < 0", PROOF + "theorem Cpp.f.possible : Cpp.f.Possible := sorry\n", "depends on [sorryAx]"),
    ("requirement: another statement", "n > 0 && n < 0", PROOF + "theorem Cpp.f.possible : True := trivial\n", "does not have the type"),
    ("requirement: with a loop", "same(n) == 5", PROOF, "its AU_REQUIRES may never be true"),
    ("requirement: with a loop, by hand, unchanged", "same(n) == 5", BY_HAND_LOOP, "checked by Lean's kernel and by nanoda"),
]


# Proofs that are found automatically. name, (old, new) in automatic.cpp, text that must appear.
AUTOMATIC_CASES = [
    ("automatic: unchanged", None, "checked by Lean's kernel and by nanoda"),
    ("automatic: may overflow", ("AU_REQUIRES(x < 1000);", ""),
     "'next' does not do what it promises, or something undefined, for x = 2147483647"),
    ("automatic: wrong comparison", ("a > b ? a : b", "a < b ? a : b"), "'largest' does not do what it promises"),
    ("automatic: wrong constant", ("(bytes + 4095)", "(bytes + 4096)"), "'pages' does not do what it promises"),
    ("automatic: wrong promise", ("AU_ENSURES(r, r < 256);", "AU_ENSURES(r, r < 255);"), "'low_bits' does not do what it promises"),
]


def run_automatic(case):
    name, change, expected = case
    source = (ROOT / "tests/validator/lean/automatic.cpp").read_text()
    if change and source.count(change[0]) != 1:
        return name, f"the change does not apply: {change[0]!r}"
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
        here = pathlib.Path(tmp)
        (here / "a.cpp").write_text(source.replace(*change) if change else source)
        return name, judge(name, here / "a.cpp", expected)


def run_never(case):
    name, what, proof, expected = case
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
        here = pathlib.Path(tmp)
        (here / "f.cpp").write_text(NEVER.replace("WHAT", what))
        (here / "f.proof.lean").write_text(proof)
        return name, judge(name, here / "f.cpp", expected)


def judge(name, file, expected):
    done = subprocess.run([TOOL, "prove", file, "--", "-std=c++20", "-fno-exceptions", *HARDENED, *CHECKED, INCLUDE], capture_output=True, text=True)
    out = done.stdout + done.stderr
    good = done.returncode == (0 if name.endswith("unchanged") else 1) and expected in out
    return None if good else f"exit {done.returncode}, expected {expected!r}:\n{out[-1500:]}"


def run(case):
    example = "isqrt" if case[0].startswith("loop") else "arena"
    name, change, proof, expected = case
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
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
        return name, judge(name, here / f"{example}.cpp", expected)


with ThreadPoolExecutor(4) as pool:
    results = [*pool.map(run, CASES + LOOP_CASES), *pool.map(run_never, NEVER_CASES), *pool.map(run_automatic, AUTOMATIC_CASES)]
for name, problem in results:
    print(f"{'FAIL' if problem else 'ok'}: {name}")
    if problem:
        print("  " + problem.replace("\n", "\n  "))
sys.exit(any(p for _, p in results))
