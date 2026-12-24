# For AI agents

This is C++20 with [Auxid](libauxid/README.md). Every file is Strict: `auxid validate` proves nothing about what the program should do, but it refuses code that could use memory wrongly. The compiler accepts much more than that, so a build that works is not enough.

## After each change

```bash
auxid validate --agent
```

It prints one line for each problem, then what each rule wants. Exit code 0 means passed, 1 means problems, and 2 means that something could not be checked, which is not a pass. `auxid validate --agent src/cpp/main.cpp` checks one file and is faster. `auxid explain <rule>` says more about a rule.

Before you say that you are done:

```bash
auxid validate --agent --since=HEAD
```

`--since=HEAD` also warns if a change since the last commit silences checks instead of fixing the code. Then test:

```bash
auxid test --agent
```

Before you write something that a library could do, look for one with `auxid packages <words>`.

`auxid build --agent` only compiles, `auxid test parser --agent` runs the tests with `parser` in their name, and `auxid run -- <arguments>` starts the program. They print the problems and nothing else. Add `--release` for an optimized build.

## Changing code by its name

```bash
auxid edit rename Parser::next advance
auxid edit replace Parser::next < new.txt
```

`rename` changes every use in the project, and none of another thing with the same name. `replace` takes the whole new function as input, so there is no need to repeat the old text. `auxid edit show Parser::next` prints it, and `auxid edit uses Parser::next` lists its uses. Both changes compile and validate afterwards, so you need not do it again, and `auxid edit undo` takes the last one back.

## New files

Do not write the boilerplate by hand. `auxid add` makes the files with their license header, module lines, namespace and test, adds them to `CMakeLists.txt`, and prints where to fill in code:

```bash
auxid add class HttpClient --about="Sends requests to one server." --agent
auxid add source parser --agent
auxid add test parser --agent
```

What they make passes as Strict already. In a project with modules, each file is a part of the module `@NAME@`, so `import @NAME@;` brings in all of them, and one part gets another with `import :parser;`. `auxid.toml` holds the name, author and license of the project.

## How to write code here

- `auto name(int x) -> int`, with the return type at the end. No exceptions, no RTTI, no `new` or `delete`, no `<iostream>`. Log with `auxid::get_thread_logger()`. Print with `io::print`, read with `io::read_line`, and get the command line from `env::arguments()`.
- A member that starts with `m_` is private.
- Own things by value, in a container or in a smart pointer. Check a smart pointer right before you use it: `if (p)`. Strict code may not follow a raw pointer at all, so ask a `HashMap` or `SlotMap` with `get(key)`, not `find(key)`: `if (const auto name = names.get(id)) use(name->get());`. `get_mut(key)` is for changing the value.
- To keep something to call, such as an event handler, use `Function<auto(StringView)->bool>`, not `std::function`. To own any class derived from `Shape`, use `DynBox<Shape>`.
- An overflow ends the program. For numbers from outside, use `AU_TRY(checked_mul(count, 16))`, `checked_add`, `checked_cast<u32>(x)` and the like. They return an error.
- A function that takes text takes a `StringView`. A `String` turns into one by itself.
- Where running out of memory must not end the program, use `try_reserve`, `try_push_back`, `try_append` and `try_insert`. They return an error.
- If a class or a result keeps a reference or a view, say what it comes from: `AU_LIFETIME(a)` on the class, `AU_IN(a)` on the member, parameter or result.
- `AU_REQUIRES(x > 0);` at the start of a function says what callers must ensure. `auxid validate --sanitize` tests it.
- `import auxid;` brings no macros. A file that uses `AU_LIFETIME`, `AU_IN`, `AU_REQUIRES` or `AU_TRY` needs `#include <auxid/macros.hpp>` before its imports. In a module, that goes between `module;` and the line that names the module:

```cpp
module;
#include <auxid/macros.hpp>
module @NAME@;
```

## Look things up

`auxid help HashMap` lists the members of a class of Auxid, and `auxid help HashMap::get` says more about one, with an example. It is offline, and shorter than reading the source in `libauxid`. It also knows macros (`auxid help AU_IN`) and the rules (`auxid help lambdas`).

## Do not do this without asking a person

- `AU_TRUSTED`, `AU_UNSAFE`, `AU_SEND`, `AU_SYNC` or `AU_SORTABLE`. They tell the validator to believe something that it cannot check.
- `AU_IN(static)` only to make an error go away.
- Changing `AU_PROFILE`, `auxid.toml` or compiler flags so that less is checked.

If the rules refuse code that you think is right, look for a simpler way to write it first: an index instead of a pointer, a copy instead of a reference, two statements instead of one. If there is none, say so and explain why.

## If the program goes wrong

`auxid debug why <program>` says where it crashes, `auxid debug hang <program>` where it is stuck, and `auxid debug who <value> <file>:<line> <program>` what changes a value. Each runs the program once and then ends by itself. A debug build, as `auxid build` makes it, has what they need.

If something is slow, do not guess: `auxid profile --agent` lists the functions and lines that cost the most time, and with `--memory` the most memory.
