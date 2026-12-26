#!/usr/bin/env python3
"""Checks `auxid help`: that it finds what there is, and reads declarations as they are.

usage: help.py <auxid-validator>
"""
import pathlib
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
from common import ROOT

VALIDATOR = pathlib.Path(sys.argv[1]).resolve()
TOOL = VALIDATOR.with_name("auxid" + VALIDATOR.suffix)
failures = []


def expect(name, ok, detail=""):
    if not ok:
        failures.append(f"{name}\n{detail[-3000:]}")


def ask(*words, cwd=ROOT, code=0):
    done = subprocess.run([TOOL, "help", *words], capture_output=True, text=True, cwd=cwd)
    out = done.stdout + done.stderr
    expect(f"exit code of help {words}", done.returncode == code, out)
    return out


# It explains a command, and does not start it.
for command in ("validate", "prove", "report", "explain", "debug", "doctor", "build", "edit"):
    done = subprocess.run([TOOL, command, "--help"], capture_output=True, text=True, cwd=ROOT, timeout=20)
    expect(f"{command} --help", done.returncode == 0 and (f"`{command}" in done.stdout or f"auxid {command}" in done.stdout),
           done.stdout + done.stderr)

# The real library.
for words, wanted in {
    ("String::try_push_back",): ["BasicString::try_push_back", "auto try_push_back(char c) -> ResultT<void, Error>"],
    ("HashMap",): ["class", "Members.", "auto get(const K &key) const -> Option<Ref<V>>"],
    ("HashMap::get",): ["// Like find(), for Strict code", "In the tests of Auxid:\n  "],
    ("Vec",): ["std::vector"],
    ("au::time::sleep_ms",): ["auto sleep_ms(u32 milliseconds) -> void"],
    ("AU_TRY",): ["AU_TRY"], ("AU_IN",): ["borrows with lifetime a"],
    ("bounds",): ["a rule of the validator", "Fix:"],
    ("lambdas",): ["From the guide 'rules'", "R26"], ("Rules",): [], ("trusted", "code"): ["## Trusted code"],
    ("os-contract",): [], ("topics",): ["validator: ", "library: ", "auxid: "],
    ("try_",): ["In the library:", "auxid help BasicString::try_reserve"],
    ("rpmalloc",): ["In the docs:"],
}.items():
    out = ask(*words)
    expect(f"help {words}", len(out) > 40 and all(w in out for w in wanted) and "\x1b" not in out, out)
expect("nothing", "there is nothing about 'zzzz'" in ask("zzzz", code=2))
out = ask("Vec")
expect("not the one for kernels", "CompactVecBase" not in out, out)

# Every title can be asked for as it is listed.
titles = [l.strip() for l in ask("topics").splitlines() if l.startswith("  ")]
expect("titles", len(titles) > 40 and all(len(ask(t)) > 40 for t in titles))

# A library that is written to be hard to read. It is the one of the project, and not the one that comes with the tools.
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as tmp:
    d = pathlib.Path(tmp).resolve()
    (d / "libauxid/src/ixx").mkdir(parents=True)
    (d / "auxid.toml").write_text("")
    (d / "libauxid/README.md").write_text("<div>\n# no\n</div>\n\n## Odd\n\nSomething odd.\n")
    (d / "libauxid/src/ixx/odd.ixx").write_text("""\
export module odd;
import <vector>;
#define NOT_THIS(x) \\
  class Wrong { x };
namespace au { class Hidden { public: auto secret() -> int; }; }
export namespace au::odd
{
  using std::vector;
  class Later;
  enum class Kind : u8 { One = 1, Two };

  // Left out, because of the empty line.

  // What it is.
  // SAFETY: not for callers.
  template<typename T, typename U = std::pair<int, std::vector<T>>>
    requires(sizeof(T) > 1) && Good<T>
  class AU_SEND("a { b; (") Box final : public Base<T>, private Other
  {
    int m_hidden = f(1, {2, 3});
    auto also_hidden() -> void {}
public:
    explicit(sizeof(T) > 1) Box(int a) : Base<T>{a}, m_hidden{g({1, 2})}, m_b(a) { if (a) { h(); } }
    ~Box() { release(); }
    // Adds one.
    [[nodiscard]] AU_UNSAFE constexpr auto add(T value, std::function<void(int)> f = [](int) { return; }) const noexcept(false) -> int requires Good<U>
    {
      return "}" == nullptr ? 1 : '{';
    }
    auto operator()(int x) -> int { return x; }
    auto operator==(const Box &) const -> bool = default;
    operator bool() const { return true; }
    static constexpr int LIMIT = 3 * (4 + 1);
    struct Inner { int left{1}; auto deep() -> void; };
#if AUXID_FREESTANDING
    auto kernel_only() -> void;
#else
    auto hosted_only() -> void;
#endif
private:
    auto hidden_too() -> void;
public:
    int last;
  };
  template<typename T, typename U> auto Box<T, U>::late() -> void { x; }
  using Short = Box<int>;
  template<typename T> concept Good = requires(T t) { t.f(); { t.g() } -> Same<int>; };
  namespace detail { auto inside() -> void; }
  auto after_all(int a, int b = 2) -> void;
}
""")
    out = ask("Short", cwd=d)
    members = [l.strip() for l in out.split("Members.")[-1].splitlines()[1:]]
    expect("members", members == [
        "explicit(sizeof(T) > 1) Box(int a)",
        "constexpr auto add(T value, std::function<void(int)> f = [](int) { return; }) const noexcept(false) -> int requires Good<U>",
        "auto operator()(int x) -> int", "auto operator==(const Box &) const -> bool = default", "operator bool() const",
        "static constexpr int LIMIT = 3 * (4 + 1)", "auto hosted_only() -> void", "int last"], "\n".join(members))
    out = ask("Box", cwd=d)
    expect("a class", "  // What it is.\n  template<" in out and "SAFETY" not in out and "Left out" not in out and "odd.ixx:16" in out
           and "class AU_SEND(\"a { b; (\") Box final : public Base<T>, private Other\n" in out, out)
    expect("a function", "// Adds one." in ask("Box::add", cwd=d))
    expect("in a class in a class", "auto deep() -> void" in ask("Box::Inner", cwd=d))
    expect("an enum", "enum class Kind : u8 { One = 1, Two }" in ask("Kind", cwd=d))
    expect("a concept", "concept Good" in ask("Good", cwd=d))
    expect("after everything", "auto after_all(int a, int b = 2) -> void" in ask("after_all", cwd=d))
    for hidden in ("secret", "also_hidden", "hidden_too", "inside", "late", "Wrong", "kernel_only", "Later"):
        out = subprocess.run([TOOL, "help", hidden], capture_output=True, text=True, cwd=d).stdout
        expect(f"{hidden} is not shown", "odd.ixx" not in out and "In the library" not in out, out)
    expect("a title of its README", "Something odd." in ask("odd", cwd=d))

    # Whatever stands there, it ends and does not crash.
    whole = (d / "libauxid/src/ixx/odd.ixx").read_text()
    for cut in range(20, len(whole), 97):
        (d / "libauxid/src/ixx/odd.ixx").write_text(whole[:cut] + "\nexport namespace x { auto f() -> int; }")
        done = subprocess.run([TOOL, "help", "Box"], capture_output=True, text=True, cwd=d, timeout=20)
        expect(f"cut at {cut}", done.returncode in (0, 2), f"{done.returncode} {done.stderr}")

print(f"{len(failures)} problems")
print("\n".join(failures))
sys.exit(bool(failures))
