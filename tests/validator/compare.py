#!/usr/bin/env python3
"""Runs C++ functions and their Lean translations on the same inputs, and compares the results.

The C++ is built to trap on undefined behavior, so that can be compared too: Lean must panic exactly when the
C++ traps. (The sanitizer's printed reports would not do, because it reports each source line only once.)
"""
import os
import pathlib
import random
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
from common import CHECKED, CLANG, EXE, HARDENED, INCLUDE, ROOT, SDK

TOOL = pathlib.Path(sys.argv[1])
SOURCES = [ROOT / "tests/validator/lean/arith.cpp", ROOT / "tests/validator/lean/loops.cpp", ROOT / "examples/arena/arena.cpp",
           ROOT / "examples/isqrt/isqrt.cpp"]
CASES = 2000
random.seed(20261223)

TYPES = {"int8_t": 8, "uint8_t": 8, "int32_t": 32, "uint32_t": 32, "int64_t": 64, "uint64_t": 64, "bool": 1, "Op": 8}


def value(cpp):
    """An input, as the unsigned number with the same bits. Edge cases are common."""
    w = TYPES[cpp]
    if cpp == "Op":
        return random.randrange(5)
    edges = [0, 1, 2, 3, 7, 8, 31, 32, (1 << w) - 1, (1 << w) - 2, 1 << (w - 1), (1 << (w - 1)) - 1]
    pick = random.random()
    v = random.choice(edges) if pick < 0.5 else random.randrange(100) if pick < 0.75 else random.getrandbits(w)
    return v % (1 << w)


def functions(source):
    text = source.read_text()
    space = re.search(r"namespace (\w+)", text)[1]
    for m in re.finditer(r"^  auto (\w+)\((.*?)\) -> (.+?)\n  \{\n(.*?)^  \}", text, re.M | re.S):
        if "AU_PROVEN" in m[4]:
            yield space, m[1], [p.split()[0] for p in m[2].split(",")], m[3]


def inputs(name, params):
    for _ in range(CASES):
        if name == "place":  # Random numbers rarely satisfy an allocator's requirements.
            length = random.choice([0, 1, 64, 4096, 1 << 32, (1 << 64) - 1])
            base = random.choice([0, 1, 4096, 4099, random.getrandbits(40)])
            yield [base, length, random.randint(0, length), random.choice([0, 1, 7, 64, length, value("uint64_t")]),
                   1 << random.choice([0, 1, 3, 6, 12, 63])]
        else:
            yield [value(p) for p in params]


def check(cmd, **kw):
    done = subprocess.run(cmd, capture_output=True, text=True, **kw)
    if done.returncode != 0:
        sys.exit(f"{' '.join(map(str, cmd))}\nexit {done.returncode}\n{(done.stdout + done.stderr)[-3000:]}")
    return done.stdout


with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    tmp = pathlib.Path(tmp).resolve()
    cpp = ["#include <csetjmp>", "#include <csignal>", "#include <cstdio>", "#include <optional>",
           "#include <type_traits>", "#include <cstdint>"]
    lean = ["import Auxid"]
    cpp_calls, lean_calls, labels, data = [], [], [], []
    for source in SOURCES:
        # A copy, so the checked-in .gen.lean files are not touched.
        for f in source.parent.glob("*.[ch]pp"):
            (tmp / f.name).write_text(f.read_text())
        check([TOOL, "emit-lean", tmp / source.name, "--", "-std=c++20", "-fno-exceptions", *HARDENED, *CHECKED, INCLUDE])
        cpp.append(f'#include "{source.name}"')
        lean.append(f"import «{source.stem}.gen»")
        for space, name, params, result in functions(source):
            index = len(cpp_calls)
            cast = lambda p: f"{space}::Op" if p == "Op" else p
            cpp_calls.append(f"  case {index}: show({space}::{name}("
                             + ", ".join(f"static_cast<{cast(p)}>(x[{i}])" for i, p in enumerate(params)) + ")); break;")
            terms = " ".join(f"(x[{i}]! != 0)" if p == "bool" else f"(BitVec.ofNat {TYPES[p]} x[{i}]!)"
                             for i, p in enumerate(params))
            shown = {"bool": "b", "std::optional<Slot>": "slot", "std::optional<int32_t>": "opt"}.get(result, "bv")
            lean_calls.append(f"  | {index} => say {shown} (Cpp.{space}.{name} {terms})")
            for args in inputs(name, params):
                labels.append((f"{space}::{name}", args))
                data.append(" ".join(map(str, [index, *args, *[0] * (5 - len(args))])))
    cpp.append(r"""
template<typename T> static void show(T v) { std::printf("%llu\n", (unsigned long long)std::make_unsigned_t<T>(v)); }
static void show(bool v) { std::puts(v ? "1" : "0"); }
static void show(std::optional<int32_t> v) { if (v) show(*v); else std::puts("none"); }
static void show(std::optional<arena::Slot> v)
{
  if (v) std::printf("%llu %llu\n", (unsigned long long)v->start, (unsigned long long)v->end); else std::puts("none");
}

static void one(int f, const unsigned long long *x)
{
  switch (f)
  {""" + "\n" + "\n".join(cpp_calls) + r"""
  }
}

#if defined(_WIN32) // A trap is an exception of the system there, and a signal elsewhere.
static void call(int f, const unsigned long long *x)
{
  __try { one(f, x); }
  __except (1) { std::puts("panic"); }
}
#else
static sigjmp_buf g_back;
static void trapped(int) { siglongjmp(g_back, 1); }
static void call(int f, const unsigned long long *x)
{
  std::signal(SIGTRAP, trapped);
  std::signal(SIGILL, trapped);
  if (sigsetjmp(g_back, 1))
    std::puts("panic");
  else
    one(f, x);
}
#endif

int main()
{
  int f;
  unsigned long long x[5];
  while (std::scanf("%d %llu %llu %llu %llu %llu", &f, x, x + 1, x + 2, x + 3, x + 4) == 6)
    call(f, x);
}
""")
    lean.append(r"""
def bv {w : Nat} (v : BitVec w) : String := toString v.toNat
def b (v : Bool) : String := if v then "1" else "0"
def opt (v : Option (BitVec 32)) : String := (v.map bv).getD "none"
def slot (v : Option Cpp.arena.Slot) : String := (v.map fun s => bv s.start ++ " " ++ bv s.«end»).getD "none"
def say {α : Type} (f : α → String) : Auxid.Exec α → String
  | .ok v => f v
  | .panic => "panic"
def run (f : Nat) (x : Array Nat) : String :=
  match f with
""" + "\n".join(lean_calls) + """
  | _ => "?"
def main : IO Unit := do
  for line in (← (← IO.getStdin).readToEnd).splitOn "\\n" do
    if line != "" then
      let n := ((line.replace "\\r" "").splitOn " ").map String.toNat! |>.toArray
      IO.println (run n[0]! (n.extract 1 n.size))
""")
    (tmp / "run.cpp").write_text("\n".join(cpp))
    (tmp / "run.lean").write_text("\n".join(lean))
    stdin = "\n".join(data) + "\n"

    check([CLANG, *SDK, "-std=c++20", "-O0", "-w", "-fsanitize=undefined", "-fsanitize-trap=undefined",
           INCLUDE, "-o", tmp / f"run{EXE}", tmp / "run.cpp"])
    ours = check([tmp / f"run{EXE}"], input=stdin).splitlines()
    pin = "+" + (ROOT / "lean-toolchain").read_text().strip()
    env = {**os.environ, "LEAN_PATH": str(tmp)}
    check(["lean", pin, f"--root={ROOT}/src/validator/lean", "-o", tmp / "Auxid.olean", ROOT / "src/validator/lean/Auxid.lean"], env=env)
    for source in SOURCES:
        gen = f"{source.stem}.gen"
        check(["lean", pin, f"--root={tmp}", "-o", tmp / f"{gen}.olean", tmp / f"{gen}.lean"], env=env)
    theirs = check(["lean", pin, "--run", tmp / "run.lean"], env=env, input=stdin).splitlines()

if not (len(ours) == len(theirs) == len(labels)):
    sys.exit(f"{len(labels)} cases, but {len(ours)} C++ results and {len(theirs)} Lean results")
wrong = [(l, a, b) for l, a, b in zip(labels, ours, theirs) if a != b]
panics = {n for (n, _), a in zip(labels, ours) if a == "panic"}
for (name, args), a, b in wrong[:20]:
    print(f"{name}{tuple(args)}: C++ gives {a}, Lean gives {b}")
print(f"{len(labels)} inputs over {len({n for n, _ in labels})} functions, {len(wrong)} differences. "
      f"{ours.count('panic')} are undefined, in {len(panics)} functions")
sys.exit(bool(wrong))
