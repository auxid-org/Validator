# The auxid command

One command for every tool of Auxid. What the tools themselves can do is in guides of their own, such as [the validator](validator.md).

## Commands

| Command | Does |
|---------|------|
| `new [type] [name]` | Makes a project with Auxid that builds, has tests, and passes as Strict. |
| `add class`, `source`, `test` | Makes a file in it, with everything around the code. |
| `validate [files]` | [Checks](validator.md) the project, or some files or folders of it |
| `prove` | Also checks the [Lean proofs](validator.md#how-proofs-are-checked) of functions that have one |
| `report` | Also lists trusted code with its reasons, and what needs a proof |
| `explain [rule]` | Says what a rule wants, and how such code is usually fixed |
| `migrate report`, `baseline`, `check`, `fix`, `remove` | [Moves an existing project](migrate.md) to Strict, and out again |
| `debug why`, `who`, `hang` | [Asks one question about one run](debug.md) of a program |
| `help <topic>` | Looks something up, offline: a rule, a guide, or a part of the library such as `String::append` |
| `doctor` | Says what is missing on this computer |

`auxid` makes the build directory that the checks need in `out/auxid`, with the right compiler, flags and modules, and keeps it up to date. The exit code is 0 if everything passed, 1 if something was found, and 2 if something could not be checked. `--agent` makes the output short and complete [for AI agents](validator.md#output-for-ai-agents).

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

## Looking things up

```bash
auxid help HashMap::get
```

This prints the declaration, what is written above it, where it is, and lines of code that use it. It reads the source of the Auxid in `libauxid`, or else of the one that comes with these tools. `auxid help HashMap` lists the members of the class. Names of rules (`bounds`), macros (`AU_IN`) and titles in the docs (`lambdas`) work too, and `auxid help topics` lists all titles. The same guides are pages for `man`: `man auxid`, `man auxid-validator` and `man auxid-migrate`.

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
