# auvld

Checks C++20 against the [Rigid C++](https://github.com/I-A-S/Rigid-Cpp) contract, and translates selected functions to Lean 4 so that they can be proven. It does not compile anything: your own compiler still builds the program, and the macros mean nothing to it.

**Status: first slice, version 0.1.** It works end to end on small code. It is not ready for real projects, and its borrow checking **must not be described as sound yet**. [What is missing](#what-is-missing) says why.

## Try it

You need CMake 3.28 or newer, Ninja, Python 3, and the compiler that [Auxid](https://github.com/auxid-org/libauxid) needs for your platform. On macOS that is `brew install llvm`. Proofs also need [Lean](https://lean-lang.org), through `elan`.

```bash
git submodule update --init
cmake --preset auvld-arm64-darwin
cmake --build --preset auvld-arm64-darwin --config Release
ctest --preset auvld-arm64-darwin -j4
```

`cmake --list-presets` shows the presets for other platforms. macOS on ARM64 and Linux on x64 are tested on every push. Windows on x64 builds and passed every test by hand on 2026-12-23, but is not tested regularly. CMake downloads the source of Clang 23.1.8 (180 MB, 2.5 GB unpacked) and builds the parts that auvld uses, so the first build takes a while. To reuse source that you already have, add `-DFETCHCONTENT_SOURCE_DIR_LLVM=<path of llvm-project>`.

```bash
alias auvld=$PWD/out/build/auvld-arm64-darwin/bin/Release/auvld
auvld prove examples/arena/arena.cpp -- -std=c++20 -Iinclude -D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_FAST \
  -fsanitize=undefined -fsanitize-trap=undefined
```

auvld uses files from this source tree and from its build directory when it runs, so keep both.

The programs also work [through one command, `auxid`](#one-command-auxid), which finds the flags by itself.

| Command | Does |
|---------|------|
| `check` | Checks every file against its profile |
| `emit-lean` | Also writes `name.gen.lean` next to `name.cpp`. With `--verify`, fails if it is out of date instead |
| `prove` | Also runs Lean on `name.proof.lean` and checks the proofs |
| `report` | Also lists trusted code with its reasons, the library functions trusted by their type alone, and what needs a proof |
| `explain` | Says what each rule wants, and how such code is usually fixed: `auvld explain maybe-empty` |

`--agent` is for [AI agents](#output-for-ai-agents), and `--json` prints the results for tools. `--profile=strict` sets the profile of files that do not state one. `--compliance` is explained [below](#code-that-is-not-ready-yet). Without `--`, the compiler flags come from `compile_commands.json` (`-p build`).

## One command: auxid

`auxid` is a front end for every tool. It makes the build directory that auvld needs, with the right compiler, flags and modules, and keeps it up to date.

```bash
auxid new executable Hello
```

```bash
cd Hello && auxid validate
```

| Command | Does |
|---------|------|
| `new <type> <name>` | Makes a project with Auxid that builds, and passes as Strict. `auxid new` lists the types. Its `AGENTS.md` tells AI agents how to work in it |
| `validate [files]` | Runs `auvld check` on the project, or on some files or folders of it |
| `prove`, `report`, `explain` | The same commands of auvld |
| `migrate report`, `baseline`, `check`, `fix`, `remove` | Runs [auxid-migrate](#moving-an-existing-project-to-strict) |
| `debug why`, `who`, `hang` | [Asks one question about one run](#asking-about-a-run) of a program |
| `doctor` | Says what is missing on this computer |

Options such as `--agent` and `--sanitize` work here too, and beat the settings of the project. Those are in `auxid.toml` at its top, and all of them can be left out:

```toml
[validate]
profile = "strict"
compliance = "error"

[libraries]
believe = ["libauxid/"]     # Checked in its own project.
exclude = ["third_party/"]

[build]
cmake = ["-DMY_OPTION=ON"]
```

| Setting | Means |
|---------|-------|
| `validate.profile`, `validate.compliance` | As the options of auvld |
| `validate.paths` | Only check these files and folders |
| `libraries.exclude` | Other people's libraries. They are treated like system headers: not checked, and Strict code needs a wrapper with trusted code to call them |
| `libraries.believe` | Libraries that are checked in a project of their own, such as Auxid. Strict code may call them, and their lifetimes are taken as they are written |
| `build.cmake` | Arguments for configuring `out/auxid`, the build directory that it makes |
| `build.directory` | Another build directory to use instead. `auxid` does not configure or build that one |
| `sanitize.cmake`, `sanitize.ctest` | Arguments for `--sanitize`, as `--sanitize-cmake` and `--sanitize-ctest` of auvld |

Only `auxid` reads this file. It passes the settings to the other programs as options, so those work without it. A setting that does not exist is an error. The file is [TOML](https://toml.io), of which `auxid` reads what is needed here: tables, texts, lists of texts and comments.

**Only believe what really is checked.** A mistake in a library that is believed is not found here, also not when one of its templates is used with a type of yours. The output says how many files were believed. auvld has the same two settings as `--exclude=PATH` and `--believe=PATH`.

It needs CMake, or a `build.directory` with a `compile_commands.json`.

### Asking about a run

`auxid debug` runs a program once in LLDB, answers one question in a few lines, and ends by itself. It is made for scripts and AI agents, which lose a lot of time in a debugger that waits for the next command.

| Question | Answer |
|----------|--------|
| `auxid debug why <program>` | Where it crashes, with the variables of each function, and the end of its output |
| `auxid debug who <value> <file>:<line> <program>` | Which code changes a value, from the first time that the program gets to that line |
| `auxid debug hang <program>` | Where every thread is, if it is still running after 10 seconds |

```
$ auxid debug who b.total value.cpp:36 ./value
'b.total' was 0 at value.cpp:36. It changed 200 times, in 2 places, until its function returned. The rarest first:
  1x value.cpp:15 rename_bank <- value.cpp:41 main
      9453 -> 9216
  199x value.cpp:8 deposit <- value.cpp:39 main
      first 0 -> 1, last 19464 -> 19663
```

`--seconds=N` before the program changes the time limit. It exits with 1 if the program crashes, fails or hangs, and with 2 if there is no answer. The program has to be built with `-g`, and best without optimization. On Linux with glibc, `hang` also says who holds the lock that a thread waits for, and names a deadlock. macOS needs developer mode, and `auxid doctor` says if it is off. `who` does not work on macOS yet, because LLDB misses changes there. Nothing of this is tested on Windows.

## What it looks like

```cpp
#include <auxid/validator.hpp>

AU_PROFILE(strict);

class AU_LIFETIME(text) Parser
{
  std::string_view AU_IN(text) m_src;

public:
  explicit Parser(std::string_view AU_IN(text) src) : m_src(src) {}
  auto word() const -> std::string_view AU_IN(text) { return m_src; } // May outlive the parser, but not the text.
};
```

[include/auxid/validator.hpp](include/auxid/validator.hpp) lists the macros. There are two proven examples, each with its generated definitions, its statement and its proof:

- [examples/arena](examples/arena): a block from an arena fits in the buffer, is aligned, and has the size that was asked for.
- [examples/isqrt](examples/isqrt): a binary search finds the right integer square root of every 32-bit number, and always finishes.

## How proofs are checked

`prove` accepts a proof only if all of these hold:

1. The theorem's type is exactly the statement generated from the C++.
2. It depends on no axiom beyond Lean's standard three. `sorry`, new axioms and `native_decide` are refused. `bv_decide` is refused unless you pass `--allow-bv-decide`.
3. Lean's kernel accepts it when run again from outside the proof file.
4. `nanoda`, a separate kernel written by other people, accepts it too. This step is skipped with `--allow-bv-decide`.
5. If the function has an `AU_REQUIRES`, there is also a proof that some values satisfy it. Under `n > 0 && n < 0`, anything could be proven. auvld looks for such values and writes this proof itself. If it finds none, or needs a loop to check them, the generated file says so, and the theorem `NAME.possible` goes in the proof file.

A proof file can run code while Lean compiles it, so treat one from someone you do not trust like any other program.

## Loops

**Borrow checking.** Loops need no annotations. A loop body is checked against everything any earlier round could have left behind, so a borrow that only goes wrong in the second or third round is found. In a range-based `for`, the container stays borrowed until the loop ends: `v.push_back(x)` inside `for (int x : v)` is an error, unless the loop always leaves before its next round.

**Proofs.** One round of a loop becomes a Lean function, and `Auxid.loop` repeats it. A loop that never finishes counts as a panic, so there is no proof without termination. `Auxid.loop_spec` is the usual way in. It needs a property that holds before every round, and a number that gets smaller with every round. Both go in the proof file, not in the C++, because nobody has to trust them: a wrong one just fails to prove the statement.

## Lambdas, classes and pointers

- **Lambdas** need no annotations. The body decides how each capture is borrowed. One that changes what it captured can be moved or passed by reference, but not copied, because two copies would be two ways to change the same thing.
- **Initial values.** Every member needs a value before the body of a constructor starts, and may only use members that already have one.
- **A member that is a mutable reference**, such as `std::string &AU_IN(a) out`, makes what it refers to a part of the object. It can be changed through the object, but not through a const one, and nobody else can use it until the object is done. Such an object can be moved, but not copied. What `out` refers to must not hold borrows itself.
- **Without `AU_IN`**, a function of a class returns a borrow of the object. Any other function returns one of its only parameter that can be borrowed from. If there are several, but only one is a reference to something that can be changed, then a result that can be changed refers to that one, as in `Out &operator<<(Out &out, const T &value)`. That needs parameters that hold no borrows themselves. In all other cases, auvld asks for `AU_IN`. The body is checked against these rules like against an annotation, but in trusted code that is up to you.
- **A base class that holds borrows** keeps its lifetimes under their names: a class with a base that has `AU_LIFETIME(a)` needs `AU_LIFETIME(a)` too, and both are the same. For a template, write it at the argument, as in `struct Name : Holder<std::string_view AU_IN(a)>`.
- **Virtual functions.** An override must have the same lifetimes as the function it replaces, and must be Strict or Trusted if that one is. A class cannot be used through a base class with virtual functions if it has a lifetime that the base does not have, because that one would be forgotten.
- **Raw pointers** can be held, compared and passed on, and are tracked like references. Following one is an error, and so is giving a non-const one to Trusted code outside a trusted block.
- **Your own ranges** work in a range-based `for`. If `begin()` returns a pointer or a library iterator, `end()` must be a single trusted statement, because nothing else says that both belong together.
- **Arrays** need a constant index or a range-based `for`, because nothing checks an index when the program runs.

## Empty values and bounds

**A `unique_ptr` must be checked before it is followed.** libc++ does not notice when an empty one is followed, in any mode, so `*p` and `p->x` are errors (`maybe-empty`) unless the checker can see that `p` owns something:

```cpp
auto f(const std::unique_ptr<int> &p) -> int
{
  if (!p)
    return 0;
  return *p; // Fine: p is known to own something here.
}
```

It understands `if (p)`, `!p`, comparisons with `nullptr`, `&&`, `||`, `?:`, loops and early returns, and knows that `std::make_unique` never returns an empty one. Moving from `p`, or anything that could change it, means it has to be checked again. A result stored in a `bool` first is not understood. For an element of a container, name it first: `const auto &p = v[i];`.

**A class can promise that a member is never empty.** Then its functions need no check:

```cpp
class Text
{
  std::unique_ptr<Impl> m_impl = std::make_unique<Impl>();
  AU_INVARIANT(m_impl != nullptr);

public:
  auto size() const -> std::size_t
  {
    return m_impl->size; // Fine.
  }
};
```

auvld proves this kind of `AU_INVARIANT` itself: every constructor has to give the member a value before its body, and nothing may empty it later. Two functions cannot rely on it, because they also run on an object that was moved from: a destructor, and an `operator=` that is not `= default`. Several can be joined with `&&`. Any other `AU_INVARIANT` is only checked [while running](#runtime-checks).

**A `shared_ptr` is checked in the same way, and what it leads to can only be read.** Another owner may be using the object at that moment, so changing it is an error (`mutable-from-shared`), even if the type is not `const`. To change it, let one owner keep it in a `unique_ptr`, or put a lock or an atomic inside. A `shared_ptr` with its own deleter, or made from a raw pointer, is not accepted.

**The standard library must be built with its own checks.** An index out of range, or `*` on an empty `optional`, stops the program only then. Strict code that relies on this is an error (`unhardened`, once per file) without one of these flags:

| Library | Flag |
|---------|------|
| libc++ | `-D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_FAST`, or a stricter mode |
| libstdc++ | `-D_GLIBCXX_ASSERTIONS` |
| Microsoft's | `-D_MSVC_STL_HARDENING=1`. Older versions do not have it, and are reported as built without checks |

The validator only sees the flags that it is given. **Build the program itself with the same flag**, or the check means nothing. The tests also run every such call on an empty object with each library, to be sure that it stops there.

## The standard library

The library's own code is trusted and never checked. What a call does to your borrows still matters: `v.push_back(x)` can leave a reference to `v[0]` dangling, however correct `push_back` is. So there are three groups:

| Group | Examples | Rule |
|-------|----------|------|
| Has an exact rule | `string`, `string_view`, `span`, `vector`, `optional`, `unique_ptr`, `shared_ptr`, `pair`, `map`, `set` and their `multi` and `unordered` kinds | Checked by that rule |
| Its type says enough | `popcount`, `numeric_limits`, `atomic`, `array`, `tuple`, `chrono`, `filesystem::path`, `swap`, `exchange` | Used by assuming the worst: the result borrows from every argument, and whatever is not `const` may have changed. A function that only takes and returns plain values cannot affect a borrow at all |
| Has rules that its type does not show | iterators, except [these](#iterators), `mutex`, `thread`, `weak_ptr`, `function`, raw pointers, `clamp`, wrong memory orders | An error (`unknown-library`). Call it from trusted code |

A class is only in the second group if nothing inside it is a pointer or a reference that its template arguments do not show, or if it is one of a few that are known to own what they point to. `report` lists every function that was used this way.

### Maps and sets

- **Anything that may add or remove an element ends every borrow and iterator**, also `m[key]`, which adds the key if it is not there. `m.at(key)` and `find` do not.
- **Keys** can be numbers, enums, strings, smart pointers and pairs of them. A `std::map` or `std::set` also takes a class whose `operator<` or `<=>` is Strict or Trusted. That it is a sensible order is up to you: a wrong one can lose elements, but breaks nothing else. A comparison or hash given as a template argument is refused.
- **`insert`, `emplace`, `try_emplace` and `insert_or_assign`** take exactly what the container holds, as in `m.insert({key, value})`. The iterator that they return cannot be used, but `.second` can.
- **Refused:** `extract`, ranges of iterators, and hints.

### Streams

String streams, file streams, `std::ostream &` and `std::istream &` can be used with `<<`, `>>`, `std::getline` and the functions that open, close and read them one character at a time.

- **`std::cout`, `std::cerr` and `std::clog`** can be written to from anywhere, also by several threads. The library only makes that safe for the output itself. So `good()`, `fail()` or `if (out)` on a plain `std::ostream` are refused, because it may be `std::cout`. On a `std::ofstream`, a `std::ostringstream` or a `std::istream` they are fine. `std::cin` has to come in as a `std::istream &`, from trusted code.
- **Formatting** such as `std::hex`, `std::setw` and `width()` is refused for the same reason. Use `std::format`.
- **A result such as `out << 1`** borrows the stream, so give a stream a name before you use `<<` on it.
- **Refused:** `rdbuf`, `tie`, `exceptions`, `read` and `write` with a pointer, `view`, `tellg`, and `sync_with_stdio`.

### Iterators

A range-based for needs none, so prefer it. Where you do need one, Strict accepts iterators of a `std::vector`, a `std::string`, a map or a set:

```cpp
for (auto it = items.begin(); it != items.end();)
  if (*it == 0)
    it = items.erase(it);
  else
    ++it;
```

- **An iterator ends when its container may have changed.** Changing an element, as in `*it = 3`, does not end it.
- **`*it`, `it->`, `++it` and `erase(it)` need a comparison with `end()` first**, since the library does not check for the end. It has to be `end()` of the same container, by the same name.
- **Algorithms** take a first iterator and `end()`: `find`, `count`, `lower_bound`, `upper_bound`, `binary_search`, `min_element`, `max_element`, `adjacent_find`, `sort`, `stable_sort`, `reverse`, `unique`, `fill` and `remove` for numbers and strings, and `find_if`, `find_if_not`, `count_if`, `all_of`, `any_of`, `none_of` and `remove_if` with a lambda for elements of any type. `sort` takes no floating-point numbers, because a NaN could make it leave the container.
- **An iterator is a local variable.** It cannot be a parameter, a result, a member, or captured by a lambda. `++it` and `it = ...` are statements of their own.
- **Refused:** `--it`, `it + n`, `it[n]`, `insert`, `sort` with a comparison of your own, `copy`, and iterators of other containers.

## Function pointers, spans and moves

- **A function pointer** may be null, so check it before calling it, as with a `unique_ptr`. Only Strict and Trusted functions can be pointed to, and only if their lifetimes are those that the type alone would give.
- **A `std::span<T>` that can change its elements** is a mutable borrow. It can be a variable, a parameter, a result, a member, or something a lambda captures. Copying it borrows the original until the copy is no longer used. As a member it follows the object: a const object cannot change the elements, although C++ allows that.
- **Moving out of something borrowed**, such as a member of `*this`, is allowed if it gets a new value before the function returns. A function marked `&&` can keep what it takes.
- **Moving an element out of a container**, as in `std::move(items.back())`, leaves a hole in it. The container may not be used until the hole is gone, and that has to happen before the function returns, unless the container is a local variable. `pop_back()` removes the hole of `back()`. `clear()`, `reset()` and a new value for the container remove every hole. `std::exchange(items[0], {})` leaves none.
- **A `unique_ptr` with its own deleter** works if the deleter's `operator()` is Trusted, or says in a trusted block why it is right.
- **A function that returns a raw pointer** and gets nothing to borrow from is held to `AU_IN(static)`. A trusted function has to write that itself.

- **`x->m` on a class with its own `operator->`** works if the pointer cannot be null: every `return` in the operator gives the address of something (`return &m_value;`), or is trusted. It then counts as a reference.

## Threads

The rule is Rust's `Send` and `Sync`. A type may go to another thread (send), or be read by several at once (sync), if all of its parts may. Strict code needs nothing written for that, because it cannot change anything through a `const` reference. Trusted code can, so a class with trusted code in it has neither until it says so, with a reason:

```cpp
template <typename T>
class AU_SEND("the count is atomic") AU_SYNC("the count is atomic") Arc { ... };           // T must be both
template <typename T>
class AU_SEND("owns its value", send) AU_SYNC("one thread at a time", send) Mutex { ... }; // T must only be send
```

Strict code cannot start a thread itself. The trusted function that does says what goes there, and every call is checked:

```cpp
template <typename F> AU_TRUSTED("the thread owns f") auto start(AU_NEEDS_SEND F AU_IN(static) f) -> void;
template <typename T> AU_TRUSTED("joins its threads") auto on_all(auto (*f)(const T &)->void, AU_NEEDS_SYNC const T &x) -> void;
```

`AU_IN(static)` says that `f` may not borrow anything that ends before the thread does. A function that waits for its threads can leave it out.

- **Neither send nor sync:** pointers that allow writing, `shared_ptr<T>` of non-const `T`, `std::function`, unions, and a reference to a class that others can derive from, unless that class has the marks. They then hold for every derived class, which is checked.
- **A lambda** that captures by reference something that is not `const` cannot be shared, even if it only reads it.
- **A trusted function that starts a thread without saying what it needs** is treated as if all its arguments went there. This sees `std::thread`, `std::async` and the usual C functions, but only in the function itself, not in what it calls.
- **Functions of a class in another file** are looked at when the files are [compared](#several-files).
- **Not covered:** deadlocks, and trusted functions that use something shared behind the scenes, such as `setenv`. A trusted function has to be right on every thread.

## Trusted code

`AU_TRUSTED("reason")` marks a function, a block or a variable that is not checked. Auxid's `AU_UNSAFE` means the same, and its reason is the `// SAFETY:` comment right above it. A mark without a reason is an error. `report` lists every mark with its reason.

A trusted function vouches for itself, so Strict code may call it with anything. A function that is only right if its caller keeps a promise has to say so:

```cpp
AU_NEEDS_TRUSTED("i is below size()") auto get_unchecked(std::size_t i) const -> char;
auto open(AU_NULL_TERMINATED const char *path) -> File;
```

- **`AU_NEEDS_TRUSTED("the promise")`**: only trusted code may call the function, or take its address. It can also stand at the parameter that it is about. This is Rust's `unsafe fn`. A constructor with this mark is also found when a template calls it, as in `optional<View>().emplace(p, 100)`.
- **`AU_NULL_TERMINATED`** on a `const char *` parameter: the argument has to be a string literal, `c_str()`, or something else with this mark. On a function, it says this about its result. In a template it only counts for types that are char pointers. Text inside another object, such as a `pair`, is not followed.
- **A forgotten mark is a warning (`missing-mark`)** if a trusted function takes a raw pointer, and Strict code could call it with a wrong one: it reads the pointer without comparing it with null, uses it as an array, or passes it to a library. What happens to a pointer that is stored is not followed.
- **Nothing finds other forgotten marks**, such as for an index. If a `SAFETY` reason says "the caller", the function probably needs one.

## Projects with modules

Only the Clang that compiled a module can read it, and the module only keeps its annotations if `__auxid_validator__` was defined. auvld uses the modules of your build if both are right and none of their source files has changed since. Otherwise it compiles them itself, to a temporary directory, and says so:

```
modules: auvld compiled 14, because those of the build were compiled without __auxid_validator__
```

So any build directory will do, even one that was only configured. It needs `compile_commands.json`, and the flags that Strict asks of the program itself:

```bash
cmake -B build -G Ninja "-DCMAKE_CXX_FLAGS=-D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_FAST -fsanitize=undefined -fsanitize-trap=undefined" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
auvld check -p build src/*.cpp
```

- **The files that define the modules must be in `compile_commands.json`**, because that is where auvld finds them. A module of an installed library is not, so it still has to fit.
- **To save those seconds**, give auvld a build directory of its own that defines `__auxid_validator__`, and build auvld with the Clang that builds your modules. It takes over the revision of that compiler.
- **Without a build directory**, as in `auvld check a.cpp -- -fmodule-file=text=text.pcm`, a module that does not fit is an error.
- **If two targets have a module of the same name**, auvld takes the one that the build says, or else the one in the same target, or else the one with the most similar flags.

## Running it with sanitizers

The checks above read the code. `--sanitize` also builds it again with sanitizers in a temporary directory and runs it. That covers trusted code too, but only finds mistakes that happen during that run. It is off unless you ask for it, because it runs your program and takes as long as a full build.

```bash
auvld check --sanitize -p build src/main.cpp
```

- **A CMake project** (`-p`) is configured with the same settings, built, and its tests are run with `ctest`. Your build directory is not changed.
- **Single files** (flags after `--`) are built into one program, which is run. They need a `main`.

| Option | Does |
|--------|------|
| `--sanitize` | Finds wrong memory use, undefined behavior (`address,undefined`) and false `AU_REQUIRES`, `AU_ENSURES`, `AU_INVARIANT` and `AU_ASSERT` |
| `--sanitize=address,undefined,thread` | Also finds data races, in a second build |
| `--sanitize=off` | Turns it off |
| `--sanitize-cmake=-DNAME=VALUE` | Adds a CMake setting, for example to turn off a custom allocator |
| `--sanitize-ctest=--exclude-regex=NAME` | Skips tests that cannot work with sanitizers |
| `--sanitize-dir=DIR` | Builds in `DIR` and keeps it, so that the next run is faster |
| `--sanitize-timeout=SECONDS` | Stops a test that takes longer. The default is 300 |

Reports are errors with the rule `sanitizer`, or `runtime` for the [runtime checks](#runtime-checks). A test that fails for another reason is an error too, and so is a project without tests. It needs Clang or GCC. Data races cannot be found on Windows, because Clang has no ThreadSanitizer there. `--sanitize-dir` also has to be a path in plain ASCII there. The project itself can be anywhere.

## Runtime checks

`AU_REQUIRES` says what has to be true when a function starts, `AU_ENSURES` what is true of its result, `AU_ASSERT` what is true at some point in it, and `AU_INVARIANT` what is true of every object of a class. They do nothing in a normal build. If `RIGID_RUNTIME_VALIDATION` is defined, a false one stops the program, and `--sanitize` always builds that way:

```
src/text.cpp:11:1: error: while running: AU_REQUIRES failed: i < size() [runtime]
src/main.cpp:22: note: called from here
```

This is for what auvld cannot see, which is mostly trusted code. `AU_NEEDS_TRUSTED` only makes the caller promise something, so write the promise as an `AU_REQUIRES` as well:

```cpp
AU_NEEDS_TRUSTED("i is below size()") AU_TRUSTED("the caller promises it") auto get_unchecked(std::size_t i) const -> char
{
  AU_REQUIRES(i < size());
  return m_data[i];
}
```

`AU_INVARIANT` stands in the class, and can use its private fields:

```cpp
class Stack
{
  std::vector<int> m_items;
  std::size_t m_count = 0;
  AU_INVARIANT(m_count == m_items.size());
```

It is checked when a public function that can change the object returns, and after each public constructor. The report names the condition and the function that broke it.

`--sanitize` warns about an `AU_NEEDS_TRUSTED` without an `AU_REQUIRES`, unless the function takes a pointer: the sanitizers themselves watch the memory behind it.

### Inputs that auvld makes up

A test only checks the calls that it makes. `--inputs=200` makes up to 200 calls for each function that has an `AU_REQUIRES` or `AU_ENSURES`, or that has to keep an `AU_INVARIANT`, with values that its `AU_REQUIRES` accepts. `--sanitize` does this too, unless you pass `--inputs=0`:

```
src/math.cpp:12:3: error: AU_ENSURES failed: r > x, because f(7) returns 7 [runtime]
src/math.cpp:30:10: error: value 2147483648 is outside the range of representable values of type 'int', in distance(-2147483648, 0) [runtime]
```

- **Nothing really runs.** Clang evaluates the functions as it does `constexpr` ones, although they need not be `constexpr`. So a function that deletes files is safe to have here, and no build is needed.
- **It notices** false conditions, also in the functions that are called, undefined behavior, and checks of the standard library that stop the program.
- **It takes** functions whose parameters are numbers, `bool`, enums, simple structs of those, or `AU_NULL_TERMINATED` text. What Clang cannot evaluate is left out, such as C functions, `reinterpret_cast` and global variables. The summary names what was not tried, and why.
- **For a member function, it makes objects as your users would**: with a public constructor, and then up to four public calls. After each of them, the `AU_INVARIANT` of the class has to hold. The report shows the shortest way it found: `AU_INVARIANT failed: m_count == m_items.size(), in Stack x; x.push(0); x.clear()`.
- **Functions with an `AU_NEEDS_TRUSTED` are only called** if an `AU_REQUIRES` says the same in code.
- **The values are the same every time**, and start with the simplest. They include the numbers in the function and those next to them.

### Calls that fail

Memory runs out and files cannot be opened, but hardly ever while tests run. `--failures=100` runs the tests as `--sanitize` does, and then up to 100 times more. Each time, one call that the tests reach fails:

```
src/list.cpp:24:3: error: while running: store to null pointer of type 'int' [sanitizer]
src/list.cpp:23: note: when this malloc fails, call 1 of it
```

- **Every call fails once at first**, and then also the second, third, fifth, ninth time that it is reached, and so on. The summary says how many such runs there are, and how many were done.
- **It knows** `malloc` and its relatives, `new (std::nothrow)`, functions with `__attribute__((malloc))`, and system calls such as `open`, `read`, `write`, `mmap`, `socket` and `pthread_create`. Only the calls in the files given to auvld fail, not those inside libraries. A plain `new` is left out, because it throws.
- **A test may fail or panic then.** Only what the sanitizers find is an error, and an `AU_REQUIRES`, `AU_ENSURES`, `AU_INVARIANT` or `AU_ASSERT` that fails.
- **Tests that never end are a warning**, because a test may wait for a thread that has given up. A lower `--sanitize-timeout` helps here.
- **The tests run many times**, so leave out those that must not, with `--sanitize-ctest=--exclude-regex=NAME`.

### Threads in unusual orders

Threads nearly always meet in the same order, so a mistake can stay hidden for years. `--orders=50` runs the tests as `--sanitize=thread` does, and then 50 times more. Each time, threads pause at a few other places in your code:

```
the program:0:0: error: while running: these tests fail when threads run in another order, such as AUVLD_ORDER=8: cache [sanitizer]
```

- **It finds** data races that ThreadSanitizer does not see in the usual order, tests that fail in another order, and an `AU_REQUIRES`, `AU_ENSURES`, `AU_INVARIANT` or `AU_ASSERT` that does. So assert what has to be true once all threads are done.
- **To see it again**, keep the build with `--sanitize-dir=DIR`, and run the test in `DIR/thread` with that `AUVLD_ORDER` set. The same number pauses at the same places. That mostly gives the same result, but the system still decides when a thread runs.
- **Keep the machine idle meanwhile**, and use a lower `ctest -j` if the tests are many. If all processors are busy, threads hardly ever run at the same time, and it finds much less: one planted mistake showed in 28 of 60 orders on an idle Mac, and in 1 on a busy one.
- **Each thread pauses for up to 0.2 seconds in all**, so a test that measures time may fail. Leave it out with `--sanitize-ctest=--exclude-regex=NAME`.
- **It does not try every order.** More runs find more. This needs Clang.

### What to know about these checks

- **They find mistakes, but prove nothing.** Only calls that a test makes are checked. auvld also learns nothing from an `AU_ASSERT`, because the program you ship does not check it.
- **A condition must not change anything**, or the two builds would behave differently. This is checked in Strict code, but not in trusted code.
- **A test may want a check to fail.** So one that fails in a test that passes is not an error, but is counted in the summary.
- **Your own panic** can replace the message: define `AU_VALIDATOR_PANIC(message)` before the header is included. `--sanitize` reads `file:line: panic: message`.
- **`AU_ENSURES` and `AU_INVARIANT` are only checked by `--sanitize`**, because a macro cannot see what a function returns, or change the functions of a class. auvld builds changed copies of the files that were given to it, in the temporary directory. Your files stay as they are, and reports name their lines. This needs Clang.
- **In an `AU_ENSURES`, a parameter is what it was at the start**, even if the function changed it. What a reference leads to is what it is at the end.
- **A function may break an `AU_INVARIANT` for a moment**, also while it calls other functions of the same object. Only the first one that was called checks it.
- **An `AU_INVARIANT` is not checked** after `const`, `static` and `&&` functions, after friends and functions of derived classes, or when somebody changes a public field.
- **A class that locks a mutex in its functions** needs the `AU_INVARIANT` in the class that the mutex protects. The check runs when the function has already unlocked it, so it would be a data race.
- **Some functions are left out, with a warning:** those that delete their object, whose `AU_INVARIANT` cannot be checked any more, those without a trailing return type, and those whose `AU_ENSURES` uses a parameter that cannot be copied, such as a `unique_ptr`. If the program cannot be built with these checks, it is built without them, and the summary says so.

## Arithmetic

C++ leaves it undefined when a signed number overflows, when something is divided by zero, when a shift is too far, and when a floating-point number does not fit the integer it is converted to. Strict code may only do these if the program stops when they go wrong (`unchecked-arithmetic`):

```sh
-fsanitize=signed-integer-overflow,integer-divide-by-zero,shift-exponent,float-cast-overflow
-fsanitize-trap=signed-integer-overflow,integer-divide-by-zero,shift-exponent,float-cast-overflow
```

The second flag turns a failed check into one instruction that stops the program, so no sanitizer library is needed and the flags are meant for the program you ship. The program must be built with the same flags that the validator sees.

- **Not reported:** arithmetic on unsigned numbers, which wraps, and an operation whose constants show that it is fine, such as `n / 7`.
- **The library:** a call to a function outside the model is followed into its body, so `std::byte` shifts and `std::chrono` arithmetic need the flags too.
- **Not enough:** `-fwrapv` defines overflow, but not `INT_MIN / -1`. A list of exceptions, or `-fsanitize-skip-hot-cutoff`, leaves places without a check.
- **Refused:** `-ffast-math` and `-ffinite-math-only`, and a value that an enum without a fixed type may not hold (`enum-range`).
- **Cost:** in a small test on Auxid, containers and text took about as long as before, except that filling a vector took a third longer. Tight loops that sum or convert integers took 2.4 to 3.4 times as long, because the compiler no longer runs them on several numbers at once.
- **On Windows**, Clang lets signed numbers wrap around unless `-fno-wrapv` is given. That is defined, so overflow is not reported there, but the program gives other results than one that stops. Division, shifts and conversions still need the flags.
- **MSVC** has no such flags, so Strict code with this kind of arithmetic needs Clang or GCC. It has only been tried with Clang.

## Attributes, pragmas and `__auxid_validator__`

- Strict code may only use attributes and pragmas from a [list](src/cpp/written.cpp) of harmless ones, such as `[[nodiscard]]` and `#pragma GCC diagnostic`. Any other is an error, also one that Clang does not know. Trusted functions and blocks may use any attribute.
- Code that depends on `__auxid_validator__` is an error (`hidden-code`), except the definitions of macros that start with `AU_`. Otherwise a file could show the validator other code than the compiler.

## Statement expressions

`({ ... })`, the GNU extension behind Auxid's `AU_TRY`, can be used in Strict code. It is checked like any block, and its value may not borrow from what it declares. It can hold declarations, `if`, `return` and expressions, but no loops, `switch`, `break` or `continue`.

One that returns in the middle of a larger expression leaves the rest unfinished, and which parts have run by then is not defined. So nothing else in that expression may need to be destroyed:

```cpp
const int n = AU_TRY(count(path));            // fine
return add(AU_TRY(first()), AU_TRY(second())); // fine if both are numbers
return AU_TRY(name(1)) + AU_TRY(name(2));      // an error if they are strings: give one a variable first
```

## Several files

A file is checked on its own, and believes what a declaration says about code in another file. So all files given to one run are compared with each other afterwards, by the names that the linker uses:

| Rule | Reported when |
|------|---------------|
| `link-mismatch` | Two files disagree about the type, lifetimes or thread marks of a function or class, or about the members or code of something in a header |
| `not-send` | A class went to another thread, and one of its functions, defined in another file, has trusted code |
| `profile` | Strict code declares something that a Standard or Legacy file defines |
| `unchecked-global` | Strict code reads a global that a Standard or Legacy file declares |
| `init-order` | Strict code reads a global that only gets its value when the program starts |
| `destroyed-global` | A global is destroyed at the end of the program, and its destructor may read another one that is already gone. It may read those that are defined earlier in the same file, because they are destroyed later. Calls are followed through all files, but not into trusted code |
| `build-mismatch` | A file is built without the arithmetic checks that Strict files of the same program have. The linker keeps one copy of an inline function, and may keep the one without checks |
| `not-linked` | Strict code uses something that no given file defines, such as a C library. This is a warning, or an error with `--compliance=error` |

If the project is built with Ninja, the validator asks it which files belong to which program or library, and only compares those. This builds nothing. Otherwise all files are treated as one program. Give it every C++ file of the project:

```sh
auvld check -p build $(git ls-files '*.cpp' '*.ixx')
```

C files and libraries without source are not read, so what is declared about them is only believed. The hash that Clang uses to compare code can be equal for different code, though that is unlikely.

## Code that is not ready yet

A file that was not checked must never look as if it had passed. Two warnings make sure of that, for every file of the project and every header it uses:

- `not-checked`: the file was not borrow checked, because it has no `AU_PROFILE` or because its profile is not checked yet. It also counts the borrows that still need a lifetime, and lists them. In a Strict file, a missing lifetime is an error (`missing-lifetime`), because the function or class cannot be checked without it.
- `not-compliant`: the file does not follow the rules of the Rigid C++ contract that are not about borrows, so some checks may be skipped. It lists every place.

| Compliance rule | Not reported |
|-----------------|--------------|
| Functions use a trailing return type: `auto f() -> int` | Constructors, destructors, conversions, lambdas, defaulted functions, and `extern "C"`, which a C header may share |
| No global `new` or `delete` | Placement new, and a class's own operators |
| Exceptions are off, and there is no `throw` or `try` | |
| RTTI is off, and there is no `dynamic_cast` or `typeid` | |
| `<iostream>` is not included | |
| In Strict, no `default` in a `switch` over the project's own enum | |

`--compliance=error` turns both into errors, for CI. `--compliance=off` leaves out `not-compliant`, but still says what was not checked.

### Likely bugs

Most mistakes in such code can be found without lifetimes, only not all of them. `--hints` also lets Clang look, with its static analyzer and its lifetime warnings:

```
cache.cpp:12:52: warning: local variable 'v' is later invalidated (Clang: -Wlifetime-safety-invalidation) [likely-bug]
```

- **It finds** uses of a moved or freed value, of a variable without a value, of a null pointer, and of a reference into a container that has changed since, and more.
- **It looks at every file you give to auvld**, whatever its profile. Trusted code is where this helps most, because nothing else checks it.
- **They are warnings, because Clang can be wrong.** auvld's own code, about 16,000 lines, gets three, and Auxid gets one. All four are false alarms. auvld leaves out leaks, and the kinds of report that were nearly always wrong. `[[clang::suppress]]` on a statement silences what the analyzer says there.
- **No hint does not mean that the code is right.** Only Strict can say more.
- **It takes several times longer** than the check alone, and needs Clang. It uses the one that built auvld, or `CXX` if that is set.

## Output for AI agents

`--agent` prints what an AI agent needs to fix the code, in as few words as possible:

```
auvld: FAILED, 2 errors, 0 warnings, 14 Strict functions checked
src/text.cpp:18:13,22:13 error maybe-empty: 'p' may be empty, and the library may not notice. Check it first, as in if (p)

rules:
maybe-empty (2): An empty unique_ptr, shared_ptr, optional or function pointer must not be used. Fix: Check it right before, as in if (p), and return or handle the other case. An AU_ASSERT is no such check.
```

- **The verdict** is the line that starts with `auvld:`. `INCOMPLETE` means that something could not be checked, so there may be more. It also counts the files that were not borrow checked. With `prove`, what Lean prints comes before it.
- **One line for each report**, with its notes after `|`. The same report in several places of a file is one line. What others depend on comes first. `--limit=N` prints N of them (50 if not given, 0 for all) and says what it left out.
- **Every rule once**, with what it wants and the usual fix.
- **Exit codes**, also without `--agent`: 0 passed, 1 found errors, 2 could not check.

An agent, like anyone in a hurry, may silence a report instead of fixing the code. `--since=COMMIT` compares with a git commit and warns (`silenced`) about new trusted code, `AU_SEND`, `AU_SYNC` and `AU_IN(static)`, about lifetimes, requirements and profiles that were removed or changed, and about sanitizer and hardening flags that are gone. Such a change can be right, so these are only warnings, for whoever reviews it. It reads the text of the change, so it does not see everything, such as trusted code inside a macro with a name of your own.

## Moving an existing project to Strict

`auxid-migrate` shows how far a project is from Strict, and helps to get there in small steps. It never changes your code unless you ask it to, and says nothing about style: names, layout and return types stay as you like them. Run it from the top of the project, with a build directory that has a `compile_commands.json`:

```bash
auxid-migrate report -p=build --exclude=third_party/
```

`auxid migrate report` does the same, and makes the build directory.

The report has:

- **How many functions would pass as Strict today**, without a change, and which files can get `AU_PROFILE(strict)` right now.
- **What stands in the way, by whose move it is:** your own code, calls to other libraries, library functions that auvld does not know, and C++ that auvld cannot check yet. Only the first is about your code. A call to another library needs a wrapper with trusted code, once for all callers.
- **The biggest gains**, one after another: what to do, how many functions it is in, and how many of all pass after it.
- **The files, in the order that pays off.** A Strict file can only rely on Strict and Trusted files, so what others use comes first, and a header stays together with its source file. After that, those with many users and few places to change come first. This is a rough guide: it counts places, not how hard they are.

`--json` prints the same for tools. Then keep it from getting worse:

```bash
auxid-migrate baseline -p=build src/core
```

```bash
auxid-migrate check -p=build
```

`baseline` writes the problems of today into `auxid-baseline.json`, for all files or only for some. Commit that file. `check` then fails only for new problems, so CI can use it from the first day. It exits with 0, 1 for new problems, or 2 if something could not be read.

- **Code can move**, within a file or to another name, because the baseline has no line numbers. If the same problem is in a file several times and one is added, `check` lists all of them and says how many are new.
- **What is fixed stays fixed** once you run `baseline` again. It refuses to add new problems, unless you pass `--accept-new`.
- **Writing a lifetime can show problems** that were there before, because the function can now be looked into. They do not count as new.
- **Use the same platform and the same auvld** for `baseline` and `check`. Another standard library or a newer auvld finds other things.
- **Every file is read by itself**, so files are not compared with each other. `auvld check` with all files does that.

On [Auxid](https://github.com/auxid-org/libauxid), all 1579 functions of the library pass, without the vendored code. That leaves out functions that are trusted as a whole, and 35 reports about classes and other declarations, such as unions and raw pointers in fields, which are not in that number. It also counts what `AU_UNSAFE` marks as trusted, so it shows how much of the language is covered, not how much of Auxid is proven safe. The number is for a build with the library's own checks turned on.

### What it can write for you

```bash
auxid-migrate fix -p=build
```

This writes only what follows from the code:

- **Lifetimes.** For a function that returns a borrow, it marks every parameter that could be the source, and takes away each one that the function also passes without. A class that keeps a borrow in one field gets `AU_LIFETIME`, with the marks on its constructors and on the functions that return it.
- **`AU_PROFILE(strict)`**, in files where everything passes and that only use Strict and Trusted files.

```
src/text.h:9
  - const std::string &pick(const std::string &a, const std::string &b);
  + const std::string &AU_IN(a) pick(const std::string &AU_IN(a) a, const std::string &b);
```

It first shows every line that it would change. Add `--write` to do it. Before that, auvld reads the whole project with the new text, and the machine code has to be the same as before, as for `remove` below.

- **Look at the lifetimes before you keep them.** They say what the code does today, and callers will rely on them. If a function may return something else later, write that instead.
- **It decides nothing where auvld finds another problem in the same function**, because then auvld may not have seen all of it. It says how many lifetimes are left for a person. The same goes for a class with several borrowed fields, for code in macros, and for a function whose code is not in the project.
- **It never writes `AU_TRUSTED`**, since nobody has checked a reason for it.
- **It can show real mistakes** that were hidden, because callers can now be looked into. It lists them.
- **The include path must have Auxid's `include` directory.** Module units need an `#include` of Auxid that is already there.

`auvld check --json` has the same places in `offer`, for editors and agents that want to choose themselves.

### And out again

You can leave at any time:

```bash
auxid-migrate remove -p=build
```

It takes every annotation and the `#include <auxid/validator.hpp>` out of the project, and leaves the rest of each line as it was. That is safe because the annotations are nothing to a compiler, and it does not take that on trust: every file that has some is compiled with and without them, and the machine code has to be the same, byte by byte. If it is not, or if a file does not compile, nothing is changed and it says where.

It first only says what it would do. Add `--write` to do it.

- **It only touches your project**, not build directories, `--exclude`, `--believe` or other repositories inside it.
- **`AU_REQUIRES`, `AU_ENSURES`, `AU_INVARIANT` and `AU_ASSERT` go too.** If a build has `RIGID_RUNTIME_VALIDATION` on, they are real checks, so `remove` refuses. Use the commands of a build without it.
- **The Auxid library is real code**, such as `Option` and `Vec`, and stays. `remove` says how many files use it.
- **It needs the project to be built with Clang**, because only that can compare without touching your files.

On Auxid itself, 738 annotations in 19 files go, and all 26 compiled files keep the same machine code.

## What is missing

**Strict, not supported yet, and reported as an error:** iterators other than [these](#iterators), virtual base classes, classes with a mutable reference to something that holds borrows itself, a `std::span<T>` of non-const `T` inside another library type or as the result of a lambda, structured bindings of anything but a `std::pair` or a class with public members of its own (so not of arrays and tuples), pointers to members, variadic functions, and the library functions in the third group [above](#the-standard-library).

**Not checked:** Standard and Legacy files. The tool says so for each one, and `--hints` finds [likely bugs](#likely-bugs) in them. Several contract rules are also not checked, such as layers, and `const` on variables that never change.

**Known holes:** clean Strict code can still have undefined behavior. No single program that shows it is known at the moment, but there have been many, and [tests/holes](tests/holes) is where the next one goes. Files are only compared if they are given to the same run. See [Several files](#several-files).

**Why not "sound":**

- The rules exist only as code. They have not been written down in full and reviewed.
- Attacks keep finding ways past it. While writing the first tests, its author found seven. Later attacks by the same author found none, but two other AI models then found 35 more in about 20 minutes each, and a third round found more again. Those that are fixed are kept in [tests/attacks](tests/attacks) and [tests/strict/attacks.cpp](tests/strict/attacks.cpp). There are probably more.
- The library model is written by hand and has not been checked against the library. Outside it, the validator goes by types and a list of functions known to have other rules. A function with a rule that is missing from that list is accepted.
- A template is only checked for the types it is used with. One that is never used gets a warning.

**Only checked when the program runs:** an index that is out of range, `front()` of an empty `vector`, or `*` on an empty `optional`. The library stops the program at these, but only when it is built with its own checks. See [Empty values and bounds](#empty-values-and-bounds).

**Lean, not translated yet:** range-based `for`, a `break` in the middle of a `switch` case, methods, templates, references that change something, floating point, and any class that is not a plain struct. All are errors. Nothing is dropped quietly.

## Tests

| Suite | Checks |
|-------|--------|
| `rules` | Every report on every line of the test programs, with none missing and none extra |
| `attacks` | Programs written to get past the checker are all still refused, for the same reasons |
| `hardening` | A standard library built without its own checks is an error, for every function that relies on them. With the checks, each such call on an empty object stops the program |
| `inputs` | Functions that are wrong for some input are found without running them, and right ones are not reported |
| `hints` | `--hints` finds likely bugs in code without lifetimes, and does not report code that is right |
| `compliance` | Code that is not compliant, or was not checked, is always reported |
| `arithmetic` | Undefined arithmetic is an error without the flags, and stops the program with them |
| `link` | Files of one program that disagree are refused, and files that agree are not |
| `sanitize` | `--sanitize` finds mistakes that only show when the code runs, including false `AU_REQUIRES`, `AU_ENSURES`, `AU_INVARIANT` and `AU_ASSERT`, in single files and in projects |
| `proofs` | The examples are proven. Broken C++ and dishonest proofs are refused |
| `compare` | C++ functions and their Lean translations give the same results, and panic exactly where C++ is undefined |
| `modules` | Lifetimes are read from imported modules, and auvld compiles the modules itself if those of the build are missing or of no use |
| `normal` | Ordinary builds get no warnings and the same machine code as with no macros |

## License

Copyright © 2026 IASoft (PVT) LTD. Licensed under either of, at your option:

- the [Apache License, Version 2.0](LICENSE-APACHE)
- the [MIT License](LICENSE-MIT)

Unless you explicitly state otherwise, any contribution you submit for inclusion in auvld is licensed as above, without any additional terms or conditions.
