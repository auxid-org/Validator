# auxid

One command for writing safer C++20: it makes projects, checks borrows, lifetimes and threads with rules much like Rust's, proves functions, finds out why a program crashes, and moves existing code over step by step. Your own compiler still builds the program.

It works with [Auxid](https://github.com/auxid-org/libauxid), the library, and checks against the [Rigid C++](https://github.com/I-A-S/Rigid-Cpp) contract.

**Status: version 0.11.** It works end to end, but it is young. The borrow checking **must not be described as sound yet**, and [these are the reasons](docs/validator.md#what-is-missing).

## Install it

For macOS on ARM64, and Linux on x64 as new as Ubuntu 24.04:

```bash
curl -fsSL https://raw.githubusercontent.com/auxid-org/auxid-cli/main/install.sh | sh
```

It goes into `~/.auxid`, and needs no administrator rights. Run the same line again to update, and delete that folder to remove it. The archives are also on the [release page](https://github.com/auxid-org/auxid-cli/releases). For other systems, [build it](#build-it).

To compile projects you also need Clang (`brew install llvm` on macOS, version 23 on Linux), CMake 3.28 or newer, Ninja and git. `auxid doctor` says what is missing.

```bash
auxid new executable Hello
```

It asks for the rest, such as the license.

```bash
cd Hello && auxid run
```

```bash
auxid validate && auxid test
```

## Commands

| Command | Does |
|---------|------|
| `new [type] [name]` | Makes a project with Auxid that builds, has tests, and passes as Strict. [More](docs/auxid.md#new-projects-and-files) |
| `add class`, `source`, `test` | Makes a file in it, with everything around the code. [More](docs/auxid.md#new-projects-and-files) |
| `add package <name>` | Adds a library by IASoft that was validated. [More](docs/auxid.md#packages) |
| `packages [words]` | Lists those libraries |
| `build [targets]` | Compiles the project |
| `test [name]` | Compiles it, and runs its tests |
| `run [program] [-- arguments]` | Compiles it, and starts it |
| `validate [files]` | [Checks](docs/validator.md) the project, or some files or folders of it |
| `prove` | Also checks the [Lean proofs](docs/validator.md#how-proofs-are-checked) of functions that have one |
| `report` | Also lists trusted code with its reasons, and what needs a proof |
| `explain [rule]` | Says what a rule wants, and how such code is usually fixed |
| `edit replace`, `rename`, `show`, `uses`, `undo` | [Changes code by its name](docs/auxid.md#changing-code), and checks the result |
| `migrate report`, `baseline`, `check`, `fix`, `remove` | [Moves an existing project](docs/migrate.md) to Strict, and out again |
| `debug why`, `who`, `hang` | [Asks one question about one run](docs/debug.md) of a program |
| `help <topic>` | Looks something up, offline: a rule, a guide, or a part of the library such as `String::append` |
| `doctor` | Says what is missing on this computer |

`auxid` makes the build directory that the checks need in `out/auxid`, with the right compiler, flags and modules, and keeps it up to date. The exit code is 0 if everything passed, 1 if something was found, and 2 if something could not be checked. `--agent` makes the output short and complete [for AI agents](docs/validator.md#output-for-ai-agents).

Each tool is also a program of its own, for projects that do not want `auxid`:

| Tool | Does | More |
|------|------|------|
| `auxid-validator` | Checks and proves code | [docs/validator.md](docs/validator.md) |
| `auxid-migrate` | Moves a project to Strict, and out again | [docs/migrate.md](docs/migrate.md) |

[docs/auxid.md](docs/auxid.md) is the manual of `auxid`, with the settings that a project can have. [docs/rules.md](docs/rules.md) says what Strict code may do, and what that is meant to guarantee. [docs/checks.md](docs/checks.md) lists every report with examples.

## Build it

You need CMake 3.28 or newer, Ninja, Python 3, and Clang 23 or newer. On macOS that is `brew install llvm`, on Ubuntu and Debian it comes from [apt.llvm.org](https://apt.llvm.org). Proofs also need [Lean](https://lean-lang.org), through `elan`.

```bash
git submodule update --init
cmake --preset auxid-arm64-darwin
cmake --build --preset auxid-arm64-darwin --config Release
ctest --preset auxid-arm64-darwin -j4
```

The programs are in `out/build/auxid-arm64-darwin/bin/Release`. They use files from this source tree and from their build directory when they run, so keep both. To get a folder that works by itself:

```bash
cmake --install out/build/auxid-arm64-darwin --config Release --component auxid --prefix ~/.auxid
```

`cmake --list-presets` shows the presets for other platforms. macOS on ARM64 and Linux on x64 are tested on every push. Windows on x64 builds and passed every test by hand on 2026-12-23, but is not tested regularly. CMake downloads the source of Clang 23.1.8 (180 MB, 2.5 GB unpacked) and builds the parts that the validator uses, so the first build takes a while. To reuse source that you already have, add `-DFETCHCONTENT_SOURCE_DIR_LLVM=<path of llvm-project>`.

| Folder | Has |
|--------|-----|
| [src/cli](src/cli) | `auxid` |
| [src/validator](src/validator) | `auxid-validator` |
| [src/migrate](src/migrate) | `auxid-migrate` |
| [src/shared](src/shared) | What more than one tool needs |
| [templates](templates) | The projects that `auxid new` makes |
| [include](include) | The macros. Auxid has a copy |
| [tests](tests) | One folder for each tool |

## License

Copyright © 2026 IASoft (PVT) LTD. Licensed under either of, at your option:

- the [Apache License, Version 2.0](LICENSE-APACHE)
- the [MIT License](LICENSE-MIT)

Unless you explicitly state otherwise, any contribution you submit for inclusion in this project is licensed as above, without any additional terms or conditions.
