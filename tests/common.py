"""What the suites share: which compiler and standard library this system has, and the flags that Strict needs."""
import os
import pathlib
import shutil
import signal
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
MAC, WINDOWS = sys.platform == "darwin", sys.platform == "win32"
EXE = ".exe" if WINDOWS else ""
CLANG = os.environ.get("AUXID_CLANG") or \
    ("/opt/homebrew/opt/llvm/bin/clang++" if MAC else shutil.which("clang++") or "clang++")
SDK = ["-isysroot", subprocess.check_output(["xcrun", "--show-sdk-path"], text=True).strip()] if MAC else []

# The library that Clang uses here, with its own checks turned on.
HARDENED = ["-D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_FAST"] if MAC else \
    ["-D_MSVC_STL_HARDENING=1"] if WINDOWS else ["-D_GLIBCXX_ASSERTIONS"]
ARITHMETIC = "signed-integer-overflow,integer-divide-by-zero,shift-exponent,float-cast-overflow,array-bounds"
PROBES = ["-fstack-clash-protection"] if sys.platform == "linux" else \
    ["-Wframe-larger-than=16384", "-Werror=frame-larger-than"] if MAC else []  # Clang ignores the first one there.
CHECKED = [f"-fsanitize={ARITHMETIC}", f"-fsanitize-trap={ARITHMETIC}", "-fno-finite-loops", *PROBES]
INCLUDE = f"-I{ROOT}/include"


def stopped(code):
    """Whether a program was stopped on purpose, by a trap or by a check, and not by touching memory it may not use."""
    if WINDOWS:  # Illegal instruction, breakpoint, and __fastfail.
        return code & 0xFFFFFFFF in (0xC000001D, 0x80000003, 0xC0000409)
    return -code in (signal.SIGILL, signal.SIGTRAP, signal.SIGABRT)


def remove_tree(path):
    """Removes a directory. Git makes its files read-only, and Windows removes none of those."""
    for file in path.rglob("*"):
        if file.is_file():
            file.chmod(0o666)
    shutil.rmtree(path)


def exceptions(path):
    """The flag for exceptions. They are off, unless the first line of the file says `Built with exceptions`."""
    return "-fexceptions" if "Built with exceptions" in path.read_text().split("\n", 1)[0] else "-fno-exceptions"
