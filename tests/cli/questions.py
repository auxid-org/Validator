#!/usr/bin/env python3
"""Answers the questions of `auxid new` in a terminal, as a person would.

usage: questions.py <auxid-validator>
"""
import os
import pathlib
import re
import select
import subprocess
import sys
import tempfile
import time
import tomllib

if os.name == "nt":
    print("there are no questions on Windows yet")
    sys.exit(0)
import fcntl
import pty
import signal
import struct
import termios

VALIDATOR = pathlib.Path(sys.argv[1]).resolve()
TOOL = VALIDATOR.with_name("auxid")
UP, DOWN, ENTER, ESCAPE, CTRL_C, BACK = "\x1b[A", "\x1b[B", "\r", "\x1b", "\x03", "\x7f"
failures = []


def expect(name, ok, detail=""):
    if not ok:
        failures.append(f"{name}\n{detail[-3000:]}")


class Terminal:
    def __init__(self, cwd, *args, width=100, **variables):
        env = {k: v for k, v in os.environ.items() if k not in ("CI", "NO_COLOR", "LC_ALL", "LC_CTYPE")}
        env.update(TERM="xterm-256color", LANG="en_US.UTF-8", GIT_CONFIG_GLOBAL=str(cwd / "gitconfig"), GIT_CONFIG_NOSYSTEM="1")
        env.update(variables)
        self.mine, self.its = pty.openpty()
        fcntl.ioctl(self.its, termios.TIOCSWINSZ, struct.pack("HHHH", 40, width, 0, 0))
        self.before = termios.tcgetattr(self.its)
        self.program = subprocess.Popen([TOOL, *args], stdin=self.its, stdout=self.its, stderr=self.its, cwd=cwd, env=env,
                                        start_new_session=True)
        self.out = ""

    def read(self, wait):
        """What is there now. Waits at most this long for the first of it."""
        if not select.select([self.mine], [], [], wait)[0]:
            return False
        self.out += os.read(self.mine, 65536).decode(errors="replace")
        return True

    def answer(self, question, *keys):
        """Waits for the question, and then types."""
        end = time.time() + 20
        while question not in self.out and time.time() < end:
            self.read(0.2)
        expect(f"asked: {question}", question in self.out, self.out)
        self.out = self.out[self.out.rfind(question) + len(question):] if question in self.out else ""
        for key in keys:
            while self.read(0.05):
                pass
            os.write(self.mine, key.encode())

    def end(self):
        end = time.time() + 60
        while self.program.poll() is None and time.time() < end:
            self.read(0.1)
        while self.read(0.1):
            pass
        if self.program.poll() is None:
            self.program.kill()
        after = termios.tcgetattr(self.its)
        after[3] &= ~termios.PENDIN  # macOS sets it by itself.
        expect("the terminal is as before", after == self.before, f"{self.before}\n{after}")
        os.close(self.mine)
        os.close(self.its)
        return self.program.wait(), self.out


with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    top = pathlib.Path(tmp).resolve()
    (top / "gitconfig").write_text("[user]\n\tname = Ada L\n\temail = a@example.com\n")

    # Everything is asked, and every kind of key is used.
    t = Terminal(top, "new", "--auxid=bundled", "--no-git")
    t.answer("Name of the project", "9", ENTER)
    t.answer("cannot be a name", BACK, "Helloé", BACK, "x", BACK, ENTER)
    t.answer("Type", DOWN, DOWN, UP, ENTER)
    t.answer("Description", 'A "small" test', ENTER)
    t.answer("Author", BACK, "Lovelace", ENTER)
    t.answer("License", DOWN, DOWN, ENTER)
    t.answer("Add tests?", ENTER)
    code, out = t.end()
    toml = top / "Hello/auxid.toml"
    project = tomllib.loads(toml.read_text()).get("project") if toml.exists() else None
    expect("the answers", code == 0 and project == {"name": "Hello", "type": "static_lib", "description": 'A "small" test',
                                                   "author": "Ada Lovelace", "license": "Apache-2.0 OR MIT"}, f"{project}\n{out}")
    expect("both licenses", {p.name for p in (top / "Hello").glob("LICENSE*")} == {"LICENSE-APACHE", "LICENSE-MIT"}
           and (top / "Hello/tests").is_dir())
    expect("the cursor is back", out.rfind("\x1b[?25h") > out.rfind("\x1b[?25l"), repr(out))

    # Only what is missing. The list goes around, and No is an answer.
    t = Terminal(top, "new", "executable", "Small", "--description=", "--author=Me", "--auxid=bundled", "--no-git")
    t.answer("License", UP, ENTER)
    t.answer("Add tests?", "\x1bOB", ENTER)
    code, out = t.end()
    expect("only what is missing", code == 0 and "Type" not in out and not (top / "Small/tests").exists()
           and "license" not in (top / "Small/auxid.toml").read_text(), out)

    # Giving up leaves nothing behind.
    for key in (CTRL_C, ESCAPE):
        t = Terminal(top, "new", "executable")
        t.answer("Name of the project", "Gone", key)
        code, out = t.end()
        expect(f"gave up with {key!r}", code == 130 and "nothing was made" in out and not (top / "Gone").exists(), out)
    t = Terminal(top, "new", "executable", "Gone")
    t.answer("Description")
    t.read(1)
    t.program.send_signal(signal.SIGTERM)
    expect("stopped", t.end()[0] == -signal.SIGTERM and not (top / "Gone").exists())

    # A long text in a small terminal is drawn over itself, and not again and again below.
    t = Terminal(top, "new", "executable", "Long", "--license=none", "--author=", "--no-git", "--auxid=bundled", "--no-tests", width=20)
    t.answer("Description", "x" * 45, "y", BACK, ENTER)
    code, out = t.end()
    expect("a long text", code == 0 and "\x1b[4A" in out and f'"{"x" * 45}"' in (top / "Long/auxid.toml").read_text(), repr(out))

    # Nothing is asked if nobody wants to be, and colors are only for those who want them.
    t = Terminal(top, "new", "Quiet", "--yes", "--no-git", NO_COLOR="1")
    code, out = t.end()
    expect("--yes", code == 0 and "\x1b" not in out and (top / "Quiet/src/cpp/main.cpp").exists(), repr(out))
    t = Terminal(top, "new", "executable", CI="true")
    code, out = t.end()
    expect("CI", code == 2 and "the name of the project is missing" in re.sub(r"\x1b\[\d*m", "", out), out)
    t = Terminal(top, "new", "executable", LANG="C")
    t.answer("Name of the project", CTRL_C)
    code, out = t.end()
    expect("plain letters", out.isascii(), out)

print(f"{len(failures)} problems")
print("\n".join(failures))
sys.exit(bool(failures))
