#!/usr/bin/env python3
"""Checks the model of the standard library in src/validator/rules: that library.txt is what Lean writes for it, and that its
rows are true for the library that is installed here.

usage: tables.py <auxid-validator> [--write]      --write: writes library.txt instead
"""
import os
import pathlib
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
from common import CHECKED, CLANG, EXE, HARDENED, ROOT, SDK, WINDOWS

RULES = ROOT / "src/validator/rules"
PIN = "+" + (ROOT / "lean-toolchain").read_text().strip()
bad = []
if WINDOWS:  # AddressSanitizer is a library next to Clang there, and programs only find it through PATH.
    os.environ["PATH"] = str(pathlib.Path(subprocess.check_output(
        [CLANG, "-print-file-name=clang_rt.asan_dynamic-x86_64.dll"], text=True).strip()).parent) + ";" + os.environ["PATH"]


def run(*command, **options):
    return subprocess.run([str(c) for c in command], capture_output=True, text=True, **options)


def export(tmp):
    env = os.environ | {"LEAN_PATH": str(tmp)}
    for name in ("Kinds", "Library"):
        done = run("lean", PIN, f"--root={RULES}", "-o", tmp / f"{name}.olean", RULES / f"{name}.lean", env=env)
        if done.returncode != 0:
            sys.exit(done.stdout + done.stderr)
    done = run("lean", PIN, f"--root={RULES}", "--run", RULES / "Export.lean", env=env)
    if done.returncode != 0:
        sys.exit("the rows contradict each other:\n" + done.stdout + done.stderr)
    return done.stdout


def expect(name, ok, detail=""):
    if not ok:
        bad.append(f"{name}: {detail[-1500:]}")


with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    tmp = pathlib.Path(tmp)
    if "--write" in sys.argv:
        (RULES / "library.txt").write_text(export(tmp))
        sys.exit()
    with ThreadPoolExecutor() as pool:
        exported = pool.submit(export, tmp)
        built = pool.submit(run, CLANG, "-std=c++23", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-Wno-unused-value",
                            *HARDENED, *CHECKED, *SDK, ROOT / "tests/validator/rows.cpp", "-o", tmp / f"rows{EXE}")
        text = (RULES / "library.txt").read_text()
        expect("library.txt", exported.result() == text, "it is not what Lean writes for Library.lean. Use --write")
        if built.result().returncode != 0:
            sys.exit(built.result().stderr)

        lines = [line.split("\t") for line in text.splitlines()[1:]]
        names = {line[1]: line[2:] for line in lines if line[0] == "names"}
        tables = names["table"]
        says = {f"{cls}::{name}": line[2] for line in lines if line[0] == "members"
                for cls in (tables if line[1] == "table" else [line[1]]) for name in line[3:]}
        done = run(tmp / f"rows{EXE}")
        expect("what holds for all", done.returncode == 0, done.stderr)
        here = set(done.stdout.splitlines())
        # A row of all maps and sets has members that some of them do not have.
        missing = {r for r in says if r not in here and r.split("::")[0] not in tables}
        missing |= {name for line in lines if line[:2] == ["members", "table"] for name in line[3:] if not any(f"{t}::{name}" in here for t in tables)}
        expect("every row is tried", not missing, f"rows.cpp does not have {sorted(missing)}")
        expect("no row too many", here <= says.keys() | {r for r in here if r.split("::")[0] in names["checksElements"]}, str(here - says.keys()))

        def true(row, words):
            return run(tmp / f"rows{EXE}", row, words)

        tried = sorted(here & says.keys())
        for row, done in zip(tried, pool.map(lambda r: true(r, says[r]), tried)):
            expect(row, done.returncode == 0, done.stderr)

        # Wrong rows, to see whether this would notice.
        planted = [("vector::push_back", "nothing looks stores"), ("vector::push_back", "nothing"), ("vector::reserve", "nothing looks"),
                   ("vector::at", "nothing looks"), ("vector::at", "contents looks"), ("basic_string::data", "contents looks"),
                   ("basic_string::append", "nothing looks"), ("basic_string::operator basic_string_view", "nothing looks"),
                   ("unique_ptr::reset", "nothing looks"), ("map::insert", "nothing"), ("map::erase", "nothing looks"),
                   ("unordered_map::operator[]", "self"), ("optional::operator->", "contents looks"), ("span::subspan", "self x")]
        for (row, words), done in zip(planted, pool.map(lambda p: true(*p), planted)):
            wrong = words != "self x"  # The last one is true, only less than it could say.
            expect(f"planted: {row} {words}", (done.returncode != 0) == wrong, done.stderr or "nobody noticed")

        # The library has to stop these, as the validator relies on it.
        stops = [r for r in tried if r.split("::")[0] not in tables + ["optional"] and r.split("::")[1] in names["needsElement"]] + \
            [f"optional::{n}" for n in names["needsValue"]] + sorted(r for r in here if r.split("::")[0] in names["checksElements"])
        for row, done in zip(stops, pool.map(lambda r: run(tmp / f"rows{EXE}", "--empty", r), stops)):
            expect(f"{row} on nothing", done.returncode != 0 and "ERROR: AddressSanitizer: heap" not in done.stderr
                   and "stack-buffer" not in done.stderr and "SEGV" not in done.stderr, f"exit {done.returncode}\n{done.stderr}")

print("\n".join(bad))
print(f"{len(tried)} rows tried, {len(stops)} on nothing, {len(planted)} planted, {len(bad)} problems")
sys.exit(bool(bad))
