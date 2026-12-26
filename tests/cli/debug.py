#!/usr/bin/env python3
"""Checks 'auxid debug' on programs whose mistakes are known: every value it prints has to be the real one.

usage: debug.py <auxid-validator>
"""
import os
import pathlib
import subprocess
import sys
import tempfile
import time

VALIDATOR = pathlib.Path(sys.argv[1]).resolve()
TOOL = VALIDATOR.with_name("auxid" + VALIDATOR.suffix)
SKIPPED = 77
if sys.platform == "win32":
    print("skipped: 'auxid debug' does not work on Windows yet")
    sys.exit(SKIPPED)
failures = []

PROGRAMS = {
    "crash": r"""
#include <cstdio>
#include <map>
#include <optional>
#include <string>
#include <vector>
struct User { std::string name; int age; };
struct Point { int x; double y; };
enum class Color { red, green };
static auto find(std::map<int, User> &users, int id) -> User *
{
  auto it = users.find(id);
  return it == users.end() ? nullptr : &it->second;
}
static auto age_of(std::map<int, User> &users, const std::vector<int> &ids, const std::string &title, const Point &p,
                   std::optional<int> limit, Color color, const User &first, unsigned id) -> int
{
  User *u = find(users, ids[id]);
  return u->age; // here
  int later = 5;
  return later;
}
auto main(int argc, char **argv) -> int
{
  std::map<int, User> users{{1, {"Ann", 30}}, {2, {"Bo", 40}}};
  std::vector<int> ids{1, 2, 77};
  std::printf("argument %s\n", argc > 1 ? argv[1] : "none");
  std::fflush(stdout);
  int sum = 0;
  for (unsigned i = 0; i < 3; ++i)
    sum += age_of(users, ids, "a title", {7, 2.5}, 12, Color::green, users[1], i);
  return sum;
}
""",
    "abort": r"""
#include <cstdlib>
static auto stop() -> void { std::abort(); } // here
auto main() -> int { stop(); }
""",
    "fine": r"""
#include <csignal>
#include <cstdio>
#include <cstdlib>
static volatile std::sig_atomic_t g_seen = 0;
auto main(int argc, char **argv) -> int
{
  std::signal(SIGUSR1, [](int) { g_seen = 1; }); // It handles this one itself.
  std::raise(SIGUSR1);
  std::printf("seen %d, %s\n", static_cast<int>(g_seen), std::getenv("AUXID_TEST"));
  return argc > 1 ? std::atoi(argv[1]) : 0;
}
""",
    "value": r"""
#include <vector>
struct Account { long balance; };
struct Bank { std::vector<Account> accounts; char tag[8]; long total = 0; float rate = 1.5f; };
static auto deposit(Bank &b, int i, long v) -> void
{
  b.accounts[i].balance += v;
  b.total += v; // usual
}
static auto rename_bank(Bank &b, const char *s) -> void
{
  int i = 0;
  for (; s[i]; ++i)
    b.tag[i] = s[i];
  b.tag[i] = 0; // culprit
}
static auto count() -> int
{
  int n = -3;
  n += 1; // start
  n = -1; // next
  return n;
}
static auto other(int v) -> int
{
  volatile int a[16];
  for (int i = 0; i < 16; ++i)
    a[i] = v + i;
  return a[3];
}
auto main() -> int
{
  Bank b;
  for (int i = 0; i < 5; ++i)
    b.accounts.push_back({0});
  b.rate = 2.5f; // begin
  for (int k = 0; k < 200; ++k)
  {
    deposit(b, k % 5, k);
    if (k == 137)
      rename_bank(b, "northern");
  }
  int sum = count();
  for (int i = 0; i < 50; ++i)
    sum += other(i);
  return sum == 0;
}
""",
    "alike": r"""
static long g_value = 0;
static auto one(long v, int k) -> void
{
  g_value = v + k; // one
}
static auto two(long v, int k) -> void
{
  g_value = v + k; // two
}
static auto three(long v, int k) -> void
{
  g_value = v + k; // three
}
static auto four(long v, int k) -> void
{
  g_value = v + k; // four
}
auto main() -> int
{
  unsigned x = 1;
  one(0, 0); // begin
  for (int i = 0; i < 1000; ++i)
  {
    x = x * 1103515245u + 12345u;
    void (*f)(long, int) = nullptr;
    switch ((x >> 16) % 8)
    {
    case 0: f = one; break;
    case 1: case 2: f = two; break;
    case 3: case 4: case 5: f = three; break;
    default: f = four;
    }
    f(g_value, 1);
  }
}
""",
    "deadlock": r"""
#include <chrono>
#include <mutex>
#include <thread>
struct Store { std::mutex m; int n = 0; };
static Store orders, stock;
static auto move_items(Store &from, Store &to) -> void
{
  for (int i = 0; i < 100000; ++i)
  {
    std::lock_guard a(from.m);
    std::this_thread::sleep_for(std::chrono::microseconds(200));
    std::lock_guard b(to.m); // here
    --from.n;
    ++to.n;
  }
}
auto main() -> int
{
  std::thread a([] { move_items(orders, stock); });
  std::thread b([] { move_items(stock, orders); });
  a.join(); // joins
  b.join();
}
""",
    "itself": r"""
#include <mutex>
static std::mutex only;
static auto inner() -> void { std::lock_guard a(only); } // here
auto main() -> int { std::lock_guard a(only); inner(); }
""",
    "slow": r"""
static volatile bool g_go = true;
static auto spin() -> void { while (g_go) { } } // here
auto main() -> int { spin(); }
""",
}


def expect(name, ok, detail=""):
    if not ok:
        failures.append(f"{name}\n{detail[-3000:]}")


def line(program, mark):
    return 1 + next(i for i, text in enumerate(PROGRAMS[program].splitlines()) if f"// {mark}" in text)


def at(program, mark):
    return f"{program}.cpp:{line(program, mark)}"


with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    d = pathlib.Path(tmp).resolve()

    def ask(*args):
        start = time.time()
        done = subprocess.run([TOOL, "debug", *args], capture_output=True, text=True, cwd=d,
                              env=os.environ | {"AUXID_TEST": "from outside"})
        return done.returncode, done.stdout + done.stderr, time.time() - start

    for bad in ([], ["what"], ["why"], ["why", "--seconds=x", "p"], ["who", "v", "main.cpp", "p"], ["who", "v", "m.cpp:1"]):
        expect(f"debug {bad}", ask(*bad)[0] == 2)
    expect("no such program", ask("why", "./none")[0] == 2)

    compiler = os.environ.get("AUXID_CLANG", "clang++")
    jobs = [(name, subprocess.Popen([compiler, "-std=c++20", "-g", "-O0", "-pthread", f"{name}.cpp", "-o", name], cwd=d))
            for name in PROGRAMS if (d / f"{name}.cpp").write_text(PROGRAMS[name])]
    for name, job in jobs:
        expect(f"{name} compiles", job.wait() == 0)
    code, out, _ = ask("why", "./fine")
    if code == 2 and ("developer mode" in out or "LLDB was not found" in out) and not failures:
        print("skipped: " + out)
        sys.exit(SKIPPED)

    expect("no crash", code == 0 and "did not crash" in out and "seen 1, from outside" in out, out)
    code, out, _ = ask("why", "./fine", "3")
    expect("a status", code == 1 and "exited with status 3" in out, out)
    code, out, _ = ask("why", "./crash", "x y")
    expect("a crash", code == 1 and f"{at('crash', 'here')} age_of" in out and "] " not in out.split("argument")[0]
           and "argument x y" in out and "crash.cpp" in out and " main" in out, out)
    frame = next((x for x in out.splitlines() if "age_of" in x), "")
    for value in ("users=size=2", "ids=size=3", 'title="a title"', "p={x=7, y=2.5}", "limit=Has Value=true", "color=green", "id=2",
                  'first={name="Ann", age=30}', "u=0x0000000000000000"):
        # Xcode's LLDB can be too old for the vector of a newer library.
        expect(f"the value {value}", value in frame or (sys.platform == "darwin" and value == "ids=size=3"
                                                        and "ids=(cannot be read)" in frame), out)
    expect("a value that is not there yet", "later" not in frame, out)
    code, out, _ = ask("why", "./abort")
    expect("abort", code == 1 and "SIGABRT" in out and "in abort, called from" in out and at("abort", "here") in out, out)
    code, out, _ = ask("why", "--seconds=1", "./slow")
    expect("why, but it runs on", code == 2 and "still running after 1 s" in out, out)

    if sys.platform == "darwin":
        code, out, _ = ask("who", "b.total", at("value", "begin"), "./value")
        expect("who, on macOS", code == 2 and "does not work on macOS yet" in out, out)
    else:
        code, out, _ = ask("who", "b.total", at("value", "begin"), "./value")
        lines = out.splitlines()
        expect("who", code == 0 and "'b.total' was 0 " in lines[0] and "It changed 200 times, in 2 places" in lines[0], out)
        expect("who, the rarest first", len(lines) == 5 and lines[1].startswith(f"  1x {at('value', 'culprit')} rename_bank <- ")
               and "9453 -> 9216" in lines[2] and lines[3].startswith(f"  199x {at('value', 'usual')} deposit <- ")
               and "first 0 -> 1, last 19464 -> 19663" in lines[4], out)
        code, out, _ = ask("who", "n", at("value", "start"), "./value")
        expect("who, a local variable", code == 0 and "'n' was -3 " in out and "changed 2 times" in out
               and "until its function returned" in out and "-3 -> -2" in out and "-2 -> -1" in out
               and at("value", "start") + " count <- " in out and at("value", "next") + " count <- " in out, out)
        code, out, _ = ask("who", "b.rate", at("value", "begin"), "./value")
        expect("who, a fraction", code == 0 and "'b.rate' was 1.5 " in out and "1.5 -> 2.5" in out, out)
        code, out, _ = ask("who", "b.accounts", at("value", "begin"), "./value")
        expect("who, too large", code == 2 and "Name a part of it" in out, out)
        code, out, _ = ask("who", "nothing", at("value", "begin"), "./value")
        expect("who, no such value", code == 2 and "there is no 'nothing'" in out, out)
        code, out, _ = ask("who", "b", "other.cpp:3", "./value")
        expect("who, no such line", code == 2 and "there is no code at other.cpp:3" in out, out)

        # Functions that LLDB could take for each other.
        x, counts = 1, dict(one=0, two=0, three=0, four=0)
        for _ in range(1000):
            x = (x * 1103515245 + 12345) & 0xFFFFFFFF
            counts[["one", "two", "two", "three", "three", "three", "four", "four"][(x >> 16) % 8]] += 1
        code, out, _ = ask("who", "--seconds=60", "g_value", at("alike", "begin"), "./alike")
        expect("who, functions that are alike", code == 0 and "It changed 1000 times, in 4 places" in out
               and all(f"  {n}x {at('alike', name)} {name} <- " in out for name, n in counts.items()), f"{counts}\n{out}")

    code, out, took = ask("hang", "--seconds=2", "./deadlock")
    expect("a deadlock", code == 1 and at("deadlock", "here") in out and at("deadlock", "joins") in out and took < 30, out)
    if sys.platform == "linux":  # Who holds a lock can only be known there.
        expect("who waits for whom", "deadlock: threads 2, 3 wait for each other" in out
               and "waits for the lock 'orders', which thread" in out and "waits for the lock 'stock', which thread" in out, out)
        code, out, _ = ask("hang", "--seconds=3", "./itself")
        expect("waits for itself", code == 1 and "deadlock: thread 1 waits for itself" in out
               and "the lock 'only', which it holds itself" in out, out)
    code, out, _ = ask("hang", "--seconds=3", "./slow")
    expect("slow", code == 1 and "deadlock" not in out and "may only be slow" in out and at("slow", "here") in out, out)
    code, out, _ = ask("hang", "./fine")
    expect("no hang", code == 0 and "did not hang" in out, out)
    code, out, _ = ask("hang", "./abort")
    expect("a crash is no hang", code == 2 and "auxid debug why" in out, out)
    if sys.platform == "linux":
        left = subprocess.run(["ps", "-eo", "args"], capture_output=True, text=True).stdout
        expect("nothing stays behind", str(d) not in left and "./deadlock" not in left, left)

print(f"{len(failures)} problems")
print("\n".join(failures))
sys.exit(bool(failures))
