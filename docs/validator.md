# The validator

`auxid-validator` checks C++20 against the [Rigid C++](https://github.com/I-A-S/Rigid-Cpp) contract, and translates selected functions to Lean 4 so that they can be proven. It does not compile anything: your own compiler still builds the program, and the macros mean nothing to it.

**It works end to end, but its borrow checking must not be described as sound yet.** [What is missing](#what-is-missing) says why.

[checks.md](checks.md) lists every report with examples. Most of the time you use it through `auxid`, which finds the compiler flags by itself: `auxid validate`, `auxid prove`, `auxid report` and `auxid explain`. This page is about what it checks, and about running it directly.

| Command | Does |
|---------|------|
| `check` | Checks every file against its profile |
| `emit-lean` | Also writes `name.gen.lean` next to `name.cpp`. With `--verify`, fails if it is out of date instead |
| `prove` | Also looks for the [proofs](#proofs-without-writing-them) that Lean finds by itself, and checks these and the ones in `name.proof.lean` |
| `report` | Also lists trusted code with its reasons, the library functions trusted by their type alone, and what needs a proof |
| `explain` | Says what each rule wants, and how such code is usually fixed: `auxid-validator explain maybe-empty` |

`--agent` is for [AI agents](#output-for-ai-agents), and `--json` prints the results for tools. `--profile=strict` sets the profile of files that do not state one. `--compliance` is explained [below](#code-that-is-not-ready-yet). `--stack=24K` says how much stack a thread has, which counts for recursion. Without `--`, the compiler flags come from `compile_commands.json` (`-p build`). `-p` can be there several times, for a project of several builds, and then the files of all are compared with each other. Where there is no `compile_commands.json` but a `build.ninja`, the flags come from Ninja, also those of custom commands. `auxid-migrate` reads such a build too.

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

[include/auxid/validator.hpp](../include/auxid/validator.hpp) lists the macros. There are two proven examples, each with its generated definitions, its statement and its proof:

- [examples/arena](../examples/arena): a block from an arena fits in the buffer, is aligned, and has the size that was asked for.
- [examples/isqrt](../examples/isqrt): a binary search finds the right integer square root of every 32-bit number, and always finishes.

## Proofs without writing them

`--inputs` tries some calls. `AU_PROVEN` asks for all of them, and for simple arithmetic nobody has to write the proof:

```cpp
auto pages(unsigned bytes) -> unsigned
{
  AU_PROVEN;
  AU_REQUIRES(bytes <= 1'000'000'000);
  AU_ENSURES(r, r * 4096 >= bytes && r * 4096 - bytes < 4096);
  return (bytes + 4095) / 4096;
}
```

`auxid prove` lets Lean look for a proof of each `AU_PROVEN` function that has none in `name.proof.lean`. It takes a few seconds for each function, and at most a minute. There are three answers:

- **Proven.** The proof is [checked](#how-proofs-are-checked) like one that you wrote.
- **Wrong**, with values that show it: `'next' does not do what it promises, or something undefined, for x = 2147483647`. Overflow counts, because a function that overflows returns nothing.
- **No proof was found.** Then it can still be right. Simpler conditions help, and so does a function of its own for each step. Otherwise write the theorem `NAME.proof` yourself. If only `bv_decide` found it, the report says so, and `--allow-bv-decide` accepts that.

It works best without loops, for comparisons, `+`, `-`, a product or division by a constant, and `&`, `|` and shifts. Loops need a proof by hand.

## How proofs are checked

`prove` accepts a proof only if all of these hold:

1. The theorem's type is exactly the statement generated from the C++.
2. It depends on no axiom beyond Lean's standard three. `sorry`, new axioms and `native_decide` are refused. `bv_decide` is refused unless you pass `--allow-bv-decide`.
3. Lean's kernel accepts it when run again from outside the proof file.
4. `nanoda`, a separate kernel written by other people, accepts it too. This step is skipped with `--allow-bv-decide`.
5. If the function has an `AU_REQUIRES`, there is also a proof that some values satisfy it. Under `n > 0 && n < 0`, anything could be proven. The validator looks for such values and writes this proof itself. If it finds none, or needs a loop to check them, the generated file says so, and the theorem `NAME.possible` goes in the proof file.

A proof file can run code while Lean compiles it, so treat one from someone you do not trust like any other program.

## Loops

**Borrow checking.** Loops need no annotations. A loop body is checked against everything any earlier round could have left behind, so a borrow that only goes wrong in the second or third round is found. In a range-based `for`, the container stays borrowed until the loop ends: `v.push_back(x)` inside `for (int x : v)` is an error, unless the loop always leaves before its next round.

**Proofs.** One round of a loop becomes a Lean function, and `Auxid.loop` repeats it. A loop that never finishes counts as a panic, so there is no proof without termination. `Auxid.loop_spec` is the usual way in. It needs a property that holds before every round, and a number that gets smaller with every round. Both go in the proof file, not in the C++, because nobody has to trust them: a wrong one just fails to prove the statement.

## Lambdas, classes and pointers

- **Lambdas** need no annotations. The body decides how each capture is borrowed. One that changes what it captured can be moved or passed by reference, but not copied, because two copies would be two ways to change the same thing. What a lambda returns may come from what it captured. So if a function calls a lambda and returns a borrow, that result also borrows what the lambda captured, whatever the lifetimes of the function say.
- **Initial values.** Every member needs a value before the body of a constructor starts, and may only use members that already have one.
- **A member that is a mutable reference**, such as `std::string &AU_IN(a) out`, makes what it refers to a part of the object. It can be changed through the object, but not through a const one, and nobody else can use it until the object is done. Such an object can be moved, but not copied. What `out` refers to must not hold borrows itself.
- **Without `AU_IN`**, a function of a class returns a borrow of the object. Any other function returns one of its only parameter that can be borrowed from. If there are several, but only one is a reference to something that can be changed, then a result that can be changed refers to that one, as in `Out &operator<<(Out &out, const T &value)`. That needs parameters that hold no borrows themselves. In all other cases, the validator asks for `AU_IN`. The body is checked against these rules like against an annotation, but in trusted code that is up to you.
- **A base class that holds borrows** keeps its lifetimes under their names: a class with a base that has `AU_LIFETIME(a)` needs `AU_LIFETIME(a)` too, and both are the same. For a template, write it at the argument, as in `struct Name : Holder<std::string_view AU_IN(a)>`.
- **Virtual functions.** An override must have the same lifetimes as the function it replaces, and must be Strict or Trusted if that one is. A class cannot be used through a base class with virtual functions if it has a lifetime that the base does not have, because that one would be forgotten.
- **Raw pointers** can be held, compared and passed on, and are tracked like references. Following one is an error, and so is giving a non-const one to Trusted code outside a trusted block.
- **Your own ranges** work in a range-based `for`. If `begin()` returns a pointer or a library iterator, `end()` must be a single trusted statement, because nothing else says that both belong together.
- **Arrays** need a constant index or a range-based `for`, unless the compiler [checks the index](#arithmetic).
- **A list** such as `{1, 2, 3}` can be used in a range-based `for`, and so can a parameter of type `std::initializer_list`. A reference to one of its elements ends with the loop or the function, but a copy may be kept.
- **A reference to a member**, as in `auto &v = m_items;`, borrows the object. Calling a function that changes the object ends it, as in Rust, even if that function does not touch the member.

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

The validator proves this kind of `AU_INVARIANT` itself: every constructor has to give the member a value before its body, and nothing may empty it later. Two functions cannot rely on it, because they also run on an object that was moved from: a destructor, and an `operator=` that is not `= default`. Several can be joined with `&&`. Any other `AU_INVARIANT` is only checked [while running](#runtime-checks).

A function never returns an empty one if each of its `return`s gives something from `make_unique`, `make_shared` or another such function. If a `return` is trusted, write `AU_ENSURES(r, r != nullptr)` in the function, as `make_box` of Auxid does.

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
| Has an exact rule | `string`, `string_view`, `span`, `vector`, `optional`, `unique_ptr`, `shared_ptr`, `pair`, `map`, `set` and their `multi` and `unordered` kinds, `min`, `max`, `clamp`, `erase_if`, and maths such as `abs`, `sqrt` and `pow` | Checked by that rule |
| Its type says enough | `popcount`, `numeric_limits`, `atomic`, `array`, `tuple`, `variant`, `deque`, `queue`, `stack`, `chrono`, `filesystem::path`, `swap`, `exchange` | Used by assuming the worst: the result borrows from every argument, and whatever is not `const` may have changed. A function that only takes and returns plain values cannot affect a borrow at all |
| Has rules that its type does not show | iterators, except [these](#iterators), `mutex`, `thread`, `weak_ptr`, `function`, raw pointers, wrong memory orders | An error (`unknown-library`). Call it from trusted code |

A class is only in the second group if nothing inside it is a pointer or a reference that its template arguments do not show, or if it is one of a few that are known to own what they point to. `report` lists every function that was used this way.

### Objects that the library makes

`make_unique<T>(...)`, `make_shared<T>(...)` and `v.emplace_back(...)` call a constructor that you do not see, or set the members of a struct. The validator looks up which one, and checks the call as if you had written it. It is refused if

- the library would first convert an argument by code of the project. A number may become another number, and a text literal a `std::string` or a `std::string_view`. Write any other conversion yourself, as in `std::make_unique<Order>(Price(3))`;
- the constructor takes a pointer, a lambda or a reference that is not `const`;
- the object holds borrows. Make it first, and use `push_back`.

`std::clamp(x, low, high)` needs two constants as its limits, because it is undefined if they are the wrong way around. `std::min(std::max(x, low), high)` works for any.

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
- **Algorithms** take a first iterator and `end()`: `find`, `count`, `lower_bound`, `upper_bound`, `binary_search`, `min_element`, `max_element`, `adjacent_find`, `sort`, `stable_sort`, `reverse`, `unique`, `fill`, `remove`, `accumulate` and `equal` for numbers and strings, and `find_if`, `find_if_not`, `count_if`, `all_of`, `any_of`, `none_of` and `remove_if` with a lambda for elements of any type. `sort` takes no floating-point numbers, because a NaN could make it leave the container.
- **`sort` with a comparison of your own** can leave the container too, if the comparison contradicts itself, as `a.id <= b.id` does. So it has to compare the same part of both elements with `<` or `>`, and that part has to be a whole number, an enum, a string, or of a class that says `AU_SORTABLE`: `[](const Person &a, const Person &b) { return a.id < b.id; }`. A function that only returns a member is fine, as in `a.id() < b.id()`. For more than one part, write `std::tie(a.name, a.id) < std::tie(b.name, b.id)`, or `if (a.name != b.name) return a.name < b.name;` and go on with the next. `min_element` and `max_element` take any comparison. Auxid's `sort_by(items, comparison)` takes any comparison too, because it checks every index.
- **`AU_SORTABLE("reason")` on a class** promises that its `==` and `<` agree and never contradict themselves, and that a copy or a move has the same value. Then `sort` takes its objects, and classes with such members. Auxid's `String` and `StringView` say it. A class without copy, move and `swap` functions of its own only needs it if you sort by the class itself: `class AU_SORTABLE("compares the two numbers one after the other") Version { ... };`. It counts as trusted code.
- **The versions in `std::ranges`** take the container itself, as in `std::ranges::sort(v)`. `sort`, `min_element` and `max_element` also take a member: `std::ranges::sort(people, {}, &Person::id)`. `all_of`, `any_of`, `none_of`, `count_if`, `count` and `contains` also take a `std::string_view`, a `std::span`, or a class of your own that a range-based `for` could use, if its elements are numbers or characters. They and `binary_search` also take a vector without a name of its own, such as `tasks[i].needs`.
- **`copy`, `copy_if` and `transform`** write to `std::back_inserter(other)`. `transform` can also write over the elements it reads, from `begin()` to `begin()`. `other.begin()` is refused, since nothing checks that there is room.
- **`insert(it, x)`** and `insert(it, w.begin(), w.end())` work on a vector or a string, but not with its own elements.
- **An iterator is a local variable.** It cannot be a parameter, a result, a member, or captured by a lambda. `++it` and `it = ...` are statements of their own.
- **Refused:** `--it`, `it + n`, `it[n]`, and iterators of other containers.

`for (const int x : v | std::views::reverse)` goes backwards. `std::views::keys(m)` and `std::views::values(m)` work the same way. Other views are refused.

`std::from_chars(s.data(), s.data() + s.size(), n)` is accepted if both are the same string, by its name, and if only the error is used: `if (std::from_chars(...).ec != std::errc())`.

## Function pointers, spans and moves

- **A function pointer** may be null, so check it before calling it, as with a `unique_ptr`. Only Strict and Trusted functions can be pointed to, and only if their lifetimes are those that the type alone would give.
- **A callback** in a class such as Auxid's `Function<auto(int)->int>` hides which function it is. Its constructor marks the parameter with `AU_CALLED_LATER`, and then only gets a function, or a lambda whose parameters have types. The result may not be a borrow, and the lambda may not keep a borrow of what it is called with. Together with `AU_IN(static)`, which refuses captured borrows, nothing is hidden that matters.
- **A deleter of your own** has to be Trusted. A `unique_ptr` turns into one with another deleter if that one has an `AU_TRUSTED` constructor which takes the old one.
- **A `std::span<T>` that can change its elements** is a mutable borrow. It can be a variable, a parameter, a result, a member, or something a lambda captures. Copying it borrows the original until the copy is no longer used. As a member it follows the object: a const object cannot change the elements, although C++ allows that.
- **Moving out of something borrowed**, such as a member of `*this`, is allowed if it gets a new value before the function returns. A function marked `&&` can keep what it takes.
- **Moving an element out of a container**, as in `std::move(items.back())`, leaves a hole in it. The container may not be used until the hole is gone, and that has to happen before the function returns, unless the container is a local variable. `pop_back()` removes the hole of `back()`. `clear()`, `reset()` and a new value for the container remove every hole. `std::exchange(items[0], {})` leaves none.
- **A `unique_ptr` with its own deleter** works if the deleter's `operator()` is Trusted, or says in a trusted block why it is right.
- **A function that returns a borrow** and gets nothing to borrow from is held to `AU_IN(static)`, as in `auto text_of(Code c) -> std::string_view`. A trusted function has to write that itself, and so does one that returns it from a trusted block.
- **A class of a library in `believe`** that has a pointer, a reference or a view, and no destructor, must say that it borrows (`hidden-borrow`): `AU_LIFETIME(a)` on the class, or `AU_IN(static)` on the member. Otherwise nobody would notice when what it leads to is gone.
- **A class that can be changed through a const reference**, such as Auxid's `Mutex`, may not hold views. Nothing shows what goes in there, so let it own its values: `Mutex<Vec<String>>`, not `Mutex<Vec<StringView>>`.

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

`AU_TRUSTED("reason")` marks a function, a block, a variable or a member that is not checked. A pointer member needs a destructor in its class for that, or its users would not know that it is a borrow. Auxid's `AU_UNSAFE` means the same, and its reason is the `// SAFETY:` comment right above it. A mark without a reason is an error. `report` lists every mark with its reason.

A trusted function vouches for itself, so Strict code may call it with anything. A function that is only right if its caller keeps a promise has to say so:

```cpp
AU_NEEDS_TRUSTED("i is below size()") auto get_unchecked(std::size_t i) const -> char;
auto open(AU_NULL_TERMINATED const char *path) -> File;
```

- **`AU_NEEDS_TRUSTED("the promise")`**: only trusted code may call the function, or take its address. It can also stand at the parameter that it is about. This is Rust's `unsafe fn`. A constructor with this mark is also found when a template calls it, as in `optional<View>().emplace(p, 100)`.
- **`AU_NULL_TERMINATED`** on a `const char *` parameter: the argument has to be a string literal, `c_str()`, or something else with this mark. On a function, it says this about its result. In a template it only counts for types that are char pointers. Text inside another object, such as a `pair`, is not followed.
- **A forgotten mark is a warning (`missing-mark`)** where Strict code could give trusted code something wrong:
  - a raw pointer that is read without comparing it with null, used as an array, passed to a library, or kept in a member for later
  - a number that leads to a place in raw memory and is never compared with anything
  - a public member that trusted code uses to find a place in raw memory. Make it private.
- **It does not find every forgotten mark.** Any comparison counts as a check, also a wrong one, and a handle that is a plain number, such as a file descriptor, looks like any other number. If a `SAFETY` reason says "the caller", the function probably needs a mark.
- **An override may not ask for more** than the function that it overrides, because callers only see that one (`annotation-mismatch`).

## Projects with modules

Only the Clang that compiled a module can read it, and the module only keeps its annotations if `__auxid_validator__` was defined. The validator uses the modules of your build if both are right and none of their source files has changed since. Otherwise it compiles them itself, to a temporary directory, or with `--keep-modules=DIR` to one where the next run finds them. One is only used again if the validator, the command, and the time and text of every file that it was made from are the same. `auxid validate` does that in the build directory. The validator says when it has compiled some:

```
modules: the validator compiled 14, because those of the build were compiled without __auxid_validator__
```

So any build directory will do, even one that was only configured. It needs `compile_commands.json`, and the flags that Strict asks of the program itself:

```bash
cmake -B build -G Ninja "-DCMAKE_CXX_FLAGS=-D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_FAST -fsanitize=undefined -fsanitize-trap=undefined -fno-finite-loops -fstack-clash-protection" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
auxid-validator check -p build src/*.cpp
```

- **The files that define the modules must be in `compile_commands.json`**, because that is where the validator finds them. A module of an installed library is not there. With Ninja, the validator asks Ninja how it is compiled. With another generator, the module still has to fit.
- **To save those seconds**, give the validator a build directory of its own that defines `__auxid_validator__`, and build the validator with the Clang that builds your modules. It takes over the revision of that compiler.
- **Without a build directory**, as in `auxid-validator check a.cpp -- -fmodule-file=text=text.pcm`, a module that does not fit is an error.
- **If two targets have a module of the same name**, the validator takes the one that the build says, or else the one in the same target, or else the one with the most similar flags.

## Running it with sanitizers

The checks above read the code. `--sanitize` also builds it again with sanitizers in a temporary directory and runs it. That covers trusted code too, but only finds mistakes that happen during that run. It is off unless you ask for it, because it runs your program and takes as long as a full build.

```bash
auxid-validator check --sanitize -p build src/main.cpp
```

- **A CMake project** (`-p`) is configured with the same settings, built, and its tests are run with `ctest`. `auxid validate --sanitize` also runs the [cases](auxid.md#cases) of the project. Your build directory is not changed.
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

Reports are errors with the rule `sanitizer`, or `runtime` for the [runtime checks](#runtime-checks). A test that fails for another reason is an error too, and so is a project without tests. It needs Clang. Data races cannot be found on Windows, because Clang has no ThreadSanitizer there. `--sanitize-dir` also has to be a path in plain ASCII there. The project itself can be anywhere.

## Runtime checks

`AU_REQUIRES` says what has to be true when a function starts, `AU_ENSURES` what is true of its result, `AU_ASSERT` what is true at some point in it, and `AU_INVARIANT` what is true of every object of a class. They do nothing in a normal build. If `RIGID_RUNTIME_VALIDATION` is defined, a false one stops the program, and `--sanitize` always builds that way:

```
src/text.cpp:11:1: error: while running: AU_REQUIRES failed: i < size() [runtime]
src/main.cpp:22: note: called from here
```

This is for what the validator cannot see, which is mostly trusted code. `AU_NEEDS_TRUSTED` only makes the caller promise something, so write the promise as an `AU_REQUIRES` as well:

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

### Inputs that the validator makes up

A test only checks the calls that it makes. `--inputs=200` makes up to 200 calls for each function that has an `AU_REQUIRES`, `AU_ENSURES` or `AU_EXAMPLE`, or that has to keep an `AU_INVARIANT`, with values that its `AU_REQUIRES` accepts. `auxid validate` and `--sanitize` do this too, unless you pass `--inputs=0`:

```
src/math.cpp:12:3: error: AU_ENSURES failed: r > x, because f(7) returns 7 [runtime]
src/math.cpp:30:10: error: value 2147483648 is outside the range of representable values of type 'int', in distance(-2147483648, 0) [runtime]
```

- **Nothing really runs.** Clang evaluates the functions as it does `constexpr` ones, although they need not be `constexpr`. So a function that deletes files is safe to have here, and no build is needed.
- **It notices** false conditions, also in the functions that are called, undefined behavior, and checks of the standard library that stop the program.
- **It takes** functions whose parameters are numbers, `bool`, enums, simple structs of those, text (`StringView`, `String`, `std::string_view`, `std::string` and what is `AU_NULL_TERMINATED`), or lists of the first four (`std::span<const T>`, `std::vector<T>` and `Vec<T>`). Texts are put together from the characters and texts in the function. What Clang cannot evaluate is left out, such as C functions, `reinterpret_cast` and global variables. The summary names what was not tried, and why.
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
- **It knows** `malloc` and its relatives, `new (std::nothrow)`, functions with `__attribute__((malloc))`, and system calls such as `open`, `read`, `write`, `mmap`, `socket` and `pthread_create`. Only the calls in the files given to the validator fail, not those inside libraries. A plain `new` is left out, because it throws.
- **A test may fail or panic then.** Only what the sanitizers find is an error, and an `AU_REQUIRES`, `AU_ENSURES`, `AU_INVARIANT` or `AU_ASSERT` that fails.
- **Tests that never end are a warning**, because a test may wait for a thread that has given up. A lower `--sanitize-timeout` helps here.
- **The tests run many times**, so leave out those that must not, with `--sanitize-ctest=--exclude-regex=NAME`.
- **It does not work on Windows yet.**

### Threads in unusual orders

Threads nearly always meet in the same order, so a mistake can stay hidden for years. `--orders=50` runs the tests as `--sanitize=thread` does, and then 50 times more. Each time, threads pause at a few other places in your code:

```
the program:0:0: error: while running: these tests fail when threads run in another order, such as AUXID_ORDER=8: cache [sanitizer]
```

- **It finds** data races that ThreadSanitizer does not see in the usual order, tests that fail in another order, and an `AU_REQUIRES`, `AU_ENSURES`, `AU_INVARIANT` or `AU_ASSERT` that does. So assert what has to be true once all threads are done.
- **To see it again**, keep the build with `--sanitize-dir=DIR`, and run the test in `DIR/thread` with that `AUXID_ORDER` set. The same number pauses at the same places. That mostly gives the same result, but the system still decides when a thread runs.
- **Keep the machine idle meanwhile**, and use a lower `ctest -j` if the tests are many. If all processors are busy, threads hardly ever run at the same time, and it finds much less: one planted mistake showed in 28 of 60 orders on an idle Mac, and in 1 on a busy one.
- **Each thread pauses for up to 0.2 seconds in all**, so a test that measures time may fail. Leave it out with `--sanitize-ctest=--exclude-regex=NAME`.
- **It does not try every order.** More runs find more. This needs Clang.
- **It does not work on Windows**, where Clang has no ThreadSanitizer.

### What to know about these checks

- **They find mistakes, but prove nothing.** Only calls that a test makes are checked. The validator also learns nothing from an `AU_ASSERT`, because the program you ship does not check it.
- **A condition must not change anything**, or the two builds would behave differently. This is checked in Strict code, but not in trusted code.
- **A test may want a check to fail.** So one that fails in a test that passes is not an error, but is counted in the summary.
- **Your own panic** can replace the message: define `AU_VALIDATOR_PANIC(message)` before the header is included. `--sanitize` reads `file:line: panic: message`.
- **`AU_ENSURES` and `AU_INVARIANT` are only checked by `--sanitize`**, because a macro cannot see what a function returns, or change the functions of a class. The validator builds changed copies of the files that were given to it, in the temporary directory. Your files stay as they are, and reports name their lines. This needs Clang.
- **In an `AU_ENSURES`, a parameter is what it was at the start**, even if the function changed it. What a reference leads to is what it is at the end.
- **A function may break an `AU_INVARIANT` for a moment**, also while it calls other functions of the same object. Only the first one that was called checks it.
- **An `AU_INVARIANT` is not checked** after `const`, `static` and `&&` functions, after friends and functions of derived classes, or when somebody changes a public field.
- **A class that locks a mutex in its functions** needs the `AU_INVARIANT` in the class that the mutex protects. The check runs when the function has already unlocked it, so it would be a data race.
- **Some functions are left out, with a warning:** those that delete their object, whose `AU_INVARIANT` cannot be checked any more, those without a trailing return type, and those whose `AU_ENSURES` uses a parameter that cannot be copied, such as a `unique_ptr`. If the program cannot be built with these checks, it is built without them, and the summary says so.

### Whether anything says what a function should do

A function that keeps every rule can still compute the wrong thing. Only you can say what it should compute, in a condition or an example from the task:

```cpp
auto percent(int x) -> int
{
  AU_ENSURES(r, r >= 0 && r <= 100);
  AU_EXAMPLE(percent(5) == 5);
  return x < 0 ? 0 : x > 100 ? 100 : x;
}
```

`AU_EXAMPLE` goes at the top of the function, is nothing in the program, and is evaluated with `--inputs`: `AU_EXAMPLE failed: percent(5) == 5, because percent(5) is 4 [runtime]`. The function needs a trailing return type that names the type. With `--inputs`, two warnings come for Strict code:

- **`missing-goal`**: nothing says what these functions should do. It names those that decide something or have a loop, and could be tried. Within a file, only those with a loop count. One that another condition uses needs none.
- **`weak-goal`**: the `AU_ENSURES` also hold for wrong results. The validator changes the result, for example to one more or to an empty list, and looks whether a condition notices: `this also holds for wrong results. percent(1) returns 1, and 0 would be right too, in 30 of 40 calls`. An `AU_EXAMPLE` in the function turns this off. Sometimes any of several results is right, and then the warning is wrong.

Neither can tell whether the condition is what you want.

## Arithmetic

C++ leaves it undefined when a signed number overflows, when something is divided by zero, when a shift is too far, when a floating-point number does not fit the integer it is converted to, and when an index is outside an array. Strict code may only do these if the program stops when they go wrong (`unchecked-arithmetic`):

```sh
-fsanitize=signed-integer-overflow,integer-divide-by-zero,shift-exponent,float-cast-overflow,array-bounds
-fsanitize-trap=signed-integer-overflow,integer-divide-by-zero,shift-exponent,float-cast-overflow,array-bounds
```

The second flag turns a failed check into one instruction that stops the program, so no sanitizer library is needed and the flags are meant for the program you ship. The program must be built with the same flags that the validator sees.

- **An index into an array** can only be checked this way if the array is a variable, as in `table[i]`, and its element is read or gets a new value. The compiler does not check an array that is a member of a class, because some programs make the last one longer than it says. Use a `std::array` there.
- **Not reported:** arithmetic on unsigned numbers, which wraps, and an operation whose constants show that it is fine, such as `n / 7`.
- **The library:** a call to a function outside the model is followed into its body, so `std::byte` shifts and `std::chrono` arithmetic need the flags too.
- **Not enough:** `-fwrapv` defines overflow, but not `INT_MIN / -1`. A list of exceptions, or `-fsanitize-skip-hot-cutoff`, leaves places without a check.
- **Refused:** `-ffast-math` and `-ffinite-math-only`, and a value that an enum without a fixed type may not hold (`enum-range`).
- **Cost:** in a small test on Auxid, containers and text took about as long as before, except that filling a vector took a third longer. Tight loops that sum or convert integers took 2.4 to 3.4 times as long there, and about 7 times in another test, because the compiler no longer runs them on several numbers at once.
- **Loops that never end:** C++ lets the compiler assume that most loops end, and Clang then may remove one that does not, with the code after it. So a Strict file with a `while`, `do` or `for`, or a call that may be a recursion, needs `-fno-finite-loops` too (`finite-loops`).
- **Large variables:** below each stack is a guard page that ends a program which runs out of stack. A function with a frame larger than that page can skip it, and then changes the variables of another thread. With `-fstack-clash-protection` every page is touched in order. On Linux, Strict asks for that flag (`stack-probes`). On macOS, Clang ignores it, so Strict asks for `-Wframe-larger-than=16384 -Werror=frame-larger-than` there, and the compiler refuses such a function.
- **On Windows**, Clang lets signed numbers wrap around unless `-fno-wrapv` is given. That is defined, so overflow is not reported there, but the program gives other results than one that stops. Division, shifts and conversions still need the flags.
- **MSVC** has no such flags, so Strict code with this kind of arithmetic needs Clang.

## Attributes, pragmas and `__auxid_validator__`

- A `[[nodiscard]]` result that nobody looks at is an error (`ignored-result`), such as a `Result` with an error in it, or `std::remove` without the `erase` that belongs to it. If it does not matter, `static_cast<void>(f())` says so.
- A function that calls itself, also through others, gets the warning `recursion` if nothing shows a limit: a long input could use up the stack. A limit is a depth that each call counts and something compares with a constant of at most 10000 (for a stack of 8 MB, see `--stack`), or a call for a fraction of the problem, such as its half. A list whose nodes own the next one gets it too, unless a destructor takes the list apart in a loop: each node frees the next, so a long list uses up the stack.
- A number from `parse_int` with a signed type that is only checked with `< 0` gets the warning `signed-digits`, because `-0` gets through. `parse_digits` takes no sign. There is no warning if the function looks at the text itself.
- A position from `list.size()` that is used as the start of a block after a loop gets the warning `mixed-range`, if the loop adds to that list and can call the same function again. What the nested calls add is then in between.
- Strict code may only use attributes and pragmas from a [list](../src/validator/written.cpp) of harmless ones, such as `[[nodiscard]]` and `#pragma GCC diagnostic`. Any other is an error, also one that Clang does not know. Trusted functions and blocks may use any attribute.
- Code that depends on `__auxid_validator__` is an error (`hidden-code`), except the definitions of macros that start with `AU_`. Otherwise a file could show the validator other code than the compiler.
- For the same reason the validator reads each Strict file twice, once as the compiler does, and compares the two. Only what `AU_` macros stand for may differ. Code outside of these macros may not use the namespace `au::validator`.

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
auxid-validator check -p build $(git ls-files '*.cpp' '*.ixx')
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
| RTTI is off, and there is no `dynamic_cast` or `typeid` | |
| `<iostream>` is not included | |
| In Strict, no `default` in a `switch` over the project's own enum | |

`--compliance=error` turns both into errors, for CI. `--compliance=off` leaves out `not-compliant`, but still says what was not checked.

### Likely bugs

Code can be safe and still not do what was meant. The validator warns about signs of that, in files of every profile, each time it runs:

```
plan.cpp:15:10: warning: both sides of operator are equivalent (Clang: misc-redundant-expression) [likely-bug]
plan.cpp:99:17: warning: 'bad' is set here, but it can be that nobody looks at it: the condition in line 124 leaves before that [lost-flag]
```

- **`likely-bug`** comes from the checks of clang-tidy, which are built in. About 50 of them are used: conditions that are always the same, arguments that seem to be swapped, `a < b < c`, a division of integers that is used as a `double`, a loop counter that is too small, and more. Those that were mostly wrong, or that Strict already decides, are left out.
- **`lost-flag`**, only in Strict code: a `bool` is set to say that something happened, and the function is then certain to leave before it is read. In the example, a line whose first word is wrong has no words yet, so it was taken for an empty one.
- **Others**, only in Strict code, are `recursion`, `signed-digits` and `mixed-range`. [checks.md](checks.md#advice) says more about each.
- **A comment `// NOLINT(misc-redundant-expression)`** silences a check of clang-tidy in that line.

In 63 programs that AI agents wrote, `likely-bug` and `lost-flag` gave three reports: a mistake that no test had found, and twice a condition that made no difference.

#### Bugs that Clang finds with more time

Most mistakes in such code can be found without lifetimes, only not all of them. `--hints` also lets Clang look, with its static analyzer and its lifetime warnings:

```
cache.cpp:12:52: warning: local variable 'v' is later invalidated (Clang: -Wlifetime-safety-invalidation) [likely-bug]
```

- **It finds** uses of a moved or freed value, of a variable without a value, of a null pointer, and of a reference into a container that has changed since, and more.
- **It looks at every file you give to the validator**, whatever its profile. Trusted code is where this helps most, because nothing else checks it.
- **They are warnings, because Clang can be wrong.** The validator's own code, about 16,000 lines, gets three, and Auxid gets one. All four are false alarms. The validator leaves out leaks, and the kinds of report that were nearly always wrong. `[[clang::suppress]]` on a statement silences what the analyzer says there.
- **No hint does not mean that the code is right.** Only Strict can say more.
- **It takes several times longer** than the check alone, and needs Clang. It uses the one that built the validator, or `CXX` if that is set.

## Output for AI agents

`--agent` prints what an AI agent needs to fix the code, in as few words as possible:

```
validator: FAILED, 2 errors, 0 warnings, 14 Strict functions checked
src/text.cpp:18:13,22:13 error maybe-empty: 'p' may be empty, and the library may not notice. Check it first, as in if (p)

rules:
maybe-empty (2): An empty unique_ptr, shared_ptr or function pointer must not be used, and neither may an iterator at end(). Fix: Check it right before, as in if (p), and return or handle the other case. An AU_ASSERT is no such check.
```

- **The verdict** is the line that starts with `validator:`. `INCOMPLETE` means that something could not be checked, so there may be more. It also counts the files that were not borrow checked. With `prove`, what Lean prints comes before it.
- **One line for each report**, with its notes after `|`. The same report in several places of a file is one line. What others depend on comes first. `--limit=N` prints N of them (50 if not given, 0 for all) and says what it left out.
- **Every rule once**, with what it wants and the usual fix.
- **Exit codes**, also without `--agent`: 0 passed, 1 found errors, 2 could not check.

An agent, like anyone in a hurry, may silence a report instead of fixing the code. `--since=COMMIT` compares with a git commit and warns (`silenced`) about new trusted code, `AU_SEND`, `AU_SYNC`, `AU_SORTABLE` and `AU_IN(static)`, about lifetimes, requirements and profiles that were removed or changed, about sanitizer and hardening flags that are gone, and about new flags such as `-fno-sanitize` and `-ffast-math`. Such a change can be right, so these are only warnings, for whoever reviews it. It reads the text of the change, so it does not see everything, such as trusted code inside a macro with a name of your own.

## What is missing

**Strict, not supported yet, and reported as an error:** `goto`, `volatile`, local rvalue references, iterators other than [these](#iterators), virtual base classes, classes with a mutable reference to something that holds borrows itself, a `std::span<T>` of non-const `T` inside another library type or as the result of a lambda, structured bindings of anything but a `std::pair` or a class with public members of its own (so not of arrays and tuples), pointers to members, variadic functions, and the library functions in the third group [above](#the-standard-library).

**Not checked:** Standard and Legacy files. The tool says so for each one, and `--hints` finds [likely bugs](#likely-bugs) in them. Several contract rules are also not checked, such as layers, and `const` on variables that never change.

**Known holes:** clean Strict code can still have undefined behavior. There have been many programs that showed it. In December 2026 a review found six in Auxid itself, whose trusted functions were not all marked, and four in the validator. The ones we know of are fixed, and [tests/validator/holes](../tests/validator/holes) is where the next one goes. Files are only compared if they are given to the same run. See [Several files](#several-files).

**Why not "sound":**

- [The rules](rules.md) are written down, each with examples that are tests. But nobody except their authors has reviewed them, and nothing is proven about them.
- Attacks keep finding ways past it. While writing the first tests, its author found seven. Later attacks by the same author found none, but two other AI models then found 35 more in about 20 minutes each, and a third round found more again. Those that are fixed are kept in [tests/validator/attacks](../tests/validator/attacks) and [tests/validator/strict/attacks.cpp](../tests/validator/strict/attacks.cpp). There are probably more.
- The library model is a [table](../src/validator/rules/Library.lean) written by hand. A test calls the member functions in it with AddressSanitizer, and then does what the row allows. That finds a wrong row only if one of these calls shows it, and the lists of other names are not tested like this. Outside the model, the validator goes by types and a list of functions known to have other rules. A function with a rule that is missing from that list is accepted.
- Trusted code is only as good as its author. A library with one wrong or unmarked trusted function lets Strict code break memory.
- A template is only checked for the types it is used with. One that is never used gets a warning.

**Only checked when the program runs:** an index that is out of range, `front()` of an empty `vector`, or `*` on an empty `optional`. The library stops the program at these, but only when it is built with its own checks. See [Empty values and bounds](#empty-values-and-bounds).

**Lean, not translated yet:** range-based `for`, a `break` in the middle of a `switch` case, methods, templates, references that change something, floating point, and any class that is not a plain struct. All are errors. Nothing is dropped quietly.
