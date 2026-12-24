# auxid

One command for writing safer C++20: it makes projects, checks borrows, lifetimes and threads with rules much like Rust's, proves functions, finds out why a program crashes, and moves existing code over step by step. Your own compiler still builds the program.

It works with [Auxid](https://github.com/auxid-org/libauxid), the library, and checks against the [Rigid C++](https://github.com/I-A-S/Rigid-Cpp) contract.

**Status: version 0.10.** It works end to end, but it is young. The borrow checking **must not be described as sound yet**, and [these are the reasons](docs/validator.md#what-is-missing).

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
cd Hello && auxid validate
```

## Commands

| Command | Does |
|---------|------|
| `new [type] [name]` | Makes a project with Auxid that builds, has tests, and passes as Strict. [More](#new-projects-and-files) |
| `add class`, `source`, `test` | Makes a file in it, with everything around the code. [More](#new-projects-and-files) |
| `validate [files]` | [Checks](docs/validator.md) the project, or some files or folders of it |
| `prove` | Also checks the [Lean proofs](docs/validator.md#how-proofs-are-checked) of functions that have one |
| `report` | Also lists trusted code with its reasons, and what needs a proof |
| `explain [rule]` | Says what a rule wants, and how such code is usually fixed |
| `migrate report`, `baseline`, `check`, `fix`, `remove` | [Moves an existing project](docs/migrate.md) to Strict, and out again |
| `debug why`, `who`, `hang` | [Asks one question about one run](docs/debug.md) of a program |
| `doctor` | Says what is missing on this computer |

`auxid` makes the build directory that the checks need in `out/auxid`, with the right compiler, flags and modules, and keeps it up to date. The exit code is 0 if everything passed, 1 if something was found, and 2 if something could not be checked. `--agent` makes the output short and complete [for AI agents](docs/validator.md#output-for-ai-agents).

Each tool is also a program of its own, for projects that do not want `auxid`:

| Tool | Does | More |
|------|------|------|
| `auxid-validator` | Checks and proves code | [docs/validator.md](docs/validator.md) |
| `auxid-migrate` | Moves a project to Strict, and out again | [docs/migrate.md](docs/migrate.md) |

[docs/rules.md](docs/rules.md) says what Strict code may do, and what that is meant to guarantee.

## New projects and files

`auxid new` asks for a name, type, description, author and license, which Auxid to use, and whether you want tests and a git repository. Each of them is also an option, and what you give is not asked. Without a terminal, as in CI or for an AI agent, nothing is ever asked:

```bash
auxid new executable Hello --license=mit --description="Says hello." --yes
```

`auxid new --help` lists all options, types and licenses. The project gets the version of Auxid that these tools were tested with, as a git submodule in `libauxid`. `--auxid=latest` takes the newest release instead, and `--auxid=<url>#<tag>` any other. Its `AGENTS.md` tells AI agents how to work in it.

```bash
auxid add class HttpClient --about="Sends requests to one server."
```

This makes the interface, the source and a test, with the license header, module lines and namespace, and adds them to `CMakeLists.txt`. `auxid add source <name>` is for functions, and `auxid add test <name>` for more tests. What it makes builds and passes as Strict before you write a line. `--agent` prints only the files, each with the line where the code goes.

## Settings of a project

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
| `project.name`, `type`, `description`, `author`, `license` | Written by `auxid new`, and used by `auxid add`. The license is an [SPDX](https://spdx.org/licenses/) name, or `proprietary` |
| `validate.profile`, `validate.compliance` | As the options of the validator |
| `validate.paths` | Only check these files and folders |
| `libraries.exclude` | Other people's libraries. They are treated like system headers: not checked, and Strict code needs a wrapper with trusted code to call them |
| `libraries.believe` | Libraries that are checked in a project of their own, such as Auxid. Strict code may call them, and their lifetimes are taken as they are written |
| `build.cmake` | Arguments for configuring `out/auxid`, the build directory that it makes |
| `build.directory` | Another build directory to use instead. `auxid` does not configure or build that one |
| `sanitize.cmake`, `sanitize.ctest` | Arguments for `--sanitize`, as `--sanitize-cmake` and `--sanitize-ctest` of the validator |

Only `auxid` reads this file. It passes the settings to the other programs as options, so those work without it. A setting that does not exist is an error. The file is [TOML](https://toml.io), of which `auxid` reads what is needed here: tables, texts, lists of texts and comments.

**Only believe what really is checked.** A mistake in a library that is believed is not found here, also not when one of its templates is used with a type of yours. The output says how many files were believed. It is an error if the project turns on the checks of the standard library or of arithmetic, and the library is built without them, because it may have been checked with them. The validator has the same two settings as `--exclude=PATH` and `--believe=PATH`.

It needs CMake, or a `build.directory` with a `compile_commands.json`.

In `out/auxid`, the macro `__auxid_validator__` and the CMake variable `AUXID_VALIDATING` are set. Nothing from that directory is shipped, so a project can leave out what gets in the way there. For example, stack frames are larger than in the real build: `if(NOT AUXID_VALIDATING)` before `-Werror=frame-larger-than=384`.

## Build it

You need CMake 3.28 or newer, Ninja, Python 3, and the compiler that Auxid needs for your platform. On macOS that is `brew install llvm`. Proofs also need [Lean](https://lean-lang.org), through `elan`.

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
