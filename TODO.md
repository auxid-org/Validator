# TODO

What auvld still needs, roughly in the order it should be done. The rules and their proof come last on purpose: they describe the checker, so they are written once it has stopped changing.

## Next

- [ ] **Runtime validation (RTV).** Builds with `RIGID_RUNTIME_VALIDATION` are for finding mistakes, not for shipping, like builds with sanitizers. `--sanitize` builds that way, and reports a false `AU_REQUIRES`, `AU_ENSURES` or `AU_ASSERT` with the place that called the function. In every other build, all of these must compile to nothing.
  - [ ] Add `AU_INVARIANT`, checked after every public function of a class
  - [ ] Point out an `AU_NEEDS_TRUSTED` without an `AU_REQUIRES` that checks the promise, and check that `AU_NULL_TERMINATED` text ends
  - [ ] Supply inputs: call a function with many values that fulfil its `AU_REQUIRES`, and see whether its `AU_ENSURES` holds. This also finds wrong statements before anybody tries to prove them
  - [ ] Make allocations and system calls fail on purpose, and let threads take turns in unusual orders
- [ ] **Agent mode (`--agent`).** Output for AI agents that write or fix the code: short, complete, and the same every time.
  - [ ] One line for each report, with paths relative to the project. Today's `--json` is nearly three times as long as the plain text
  - [ ] What each rule wants and how such code is usually fixed, once for each rule and not for each report. Also as `auvld explain RULE`, for people too
  - [ ] Reports that have the same cause together, a limit that says how many were left out, and exit codes that tell "found something" from "could not check"
  - [ ] Point out new `AU_TRUSTED` marks, weaker lifetimes and removed checks since a given commit, because those are the easy ways to silence a report
- [ ] **Impossible requirements.** Report an `AU_REQUIRES` that can never be true, because it proves anything ([tests/holes/empty_proof.cpp](tests/holes/empty_proof.cpp)).
- [ ] **Globals.** Refuse a destructor of a global that reads another global which may already be destroyed ([tests/holes/destroyed_global.cpp](tests/holes/destroyed_global.cpp)).
- [ ] **Standard and Legacy files.** Look for likely bugs in them. Today they are only reported as not checked.
- [ ] **Forgotten marks.** Warn when trusted code uses a raw pointer parameter that has neither `AU_NEEDS_TRUSTED` nor `AU_NULL_TERMINATED`.

## Later

- [ ] **Windows in CI.** It was taken out because it took too much time. Every suite passes with a packaged Clang, but in the full CI job `sanitize` once ran into its time limit of 5 minutes, and nobody knows why yet. That job used `ccache`, had Clang under `Program Files` and ran one suite at a time. The job is in the history before this entry
- [ ] **Build modules ourselves.** auvld reads the modules that your build made, so they must come from the same Clang and be built with `-D__auxid_validator__`. If it built them itself, neither would matter
- [ ] The Strict features that are not supported yet, listed under [What is missing](README.md#what-is-missing)
- [ ] The rest of the Rigid C++ contract, such as layers, and `const` on variables that never change
- [ ] Lean: range-based `for`, methods, templates, references that change something, and floating point

## Migration tool

A program of its own that shares auvld's code for reading C++. It eases the way in, and out again. It must respect the style of a codebase: no complaints about naming or layout, no reformatting, and it only touches the lines that it has to.

- [ ] **Numbers:** how much of each file and folder would pass as Strict today, what stands in the way, and what to do first. `tools/survey.py` is a start. Rank by gain for the effort: files that many others use, need few changes, or handle input from outside
- [ ] **Step by step:** a baseline of what is wrong today, so that only new problems fail the build and files move to Strict one by one
- [ ] **Mechanical changes**, each one shown first and applied on request: `AU_PROFILE`, lifetimes that can only be one thing, `explicit`, checks before a `unique_ptr` is used. Never a guess about an `AU_TRUSTED` reason
- [ ] **Way out, annotations:** remove every `AU_` annotation and the header. They are empty in a normal build, so prove it by comparing the machine code before and after
- [ ] **Way out, library:** types such as `Option` and `Mutex<T>` are real code. Replace those with an exact match in std, list the rest, and offer a copy of the needed headers inside the project
- [ ] **A test for the way out:** annotate, remove, and get the same files back, in CI

## Someday: reflection

A language feature, not a safety feature, so it has a low priority. A tool would read marked classes and write headers about them while the project is built, as Unreal's header tool does. It would be a second program that shares auvld's code for reading C++, so that auvld itself never writes C++. Look at the reflection in C++26 (P2996) first: the macros should be able to use it once Clang has it.

## Last: write the rules down and prove them

Until this is done, borrow checking must not be described as sound.

- [ ] **Write every rule down**, each with examples that are accepted and examples that are refused. Use the examples as tests, so that the text and the checker cannot drift apart.
- [ ] **Have the rules reviewed** by someone who did not write them.
- [ ] **Model a small core language in Lean**, with places, borrows, lifetimes, calls, loops, moves and destructors, and define what counts as an error when it runs.
- [ ] **Prove that an accepted program never reaches such an error.**
- [ ] **Cover trusted code.** State what a trusted function has to prove so that Strict code can use it safely, as [RustBelt](https://plv.mpi-sws.org/rustbelt/popl18/) does for Rust.
- [ ] **Connect the model to the checker**, because a proof about the model says nothing about the C++ code of auvld by itself.
