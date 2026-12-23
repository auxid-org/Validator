# TODO

What auvld still needs, roughly in the order it should be done. The rules and their proof come last on purpose: they describe the checker, so they are written once it has stopped changing.

## Next

- [ ] **Linux.** Make the `build-linux` job pass, then remove its `continue-on-error`. auvld has only been used on macOS with libc++, so libstdc++ needs testing too.
- [ ] **Honest specifications.** Today `AU_REQUIRES` is only used by proofs. Nothing reports a call that breaks one, not even `--sanitize` ([tests/holes/req.cpp](tests/holes/req.cpp)), and one that can never be true proves anything ([tests/holes/empty_proof.cpp](tests/holes/empty_proof.cpp)).
  - [ ] Check `AU_REQUIRES` when the program runs, at least in sanitizer builds
  - [ ] Report an `AU_REQUIRES` that can never be true
  - [ ] Add `AU_ASSERT`, `AU_INVARIANT` and `AU_ASSUME`
- [ ] **Globals.** Refuse a destructor of a global that reads another global which may already be destroyed ([tests/holes/destroyed_global.cpp](tests/holes/destroyed_global.cpp)).
- [ ] **Standard and Legacy files.** Look for likely bugs in them. Today they are only reported as not checked.
- [ ] **Forgotten marks.** Warn when trusted code uses a raw pointer parameter that has neither `AU_NEEDS_TRUSTED` nor `AU_NULL_TERMINATED`.

## Later

- [ ] The Strict features that are not supported yet, listed under [What is missing](README.md#what-is-missing)
- [ ] The rest of the Rigid C++ contract, such as layers, and `const` on variables that never change
- [ ] Lean: range-based `for`, methods, templates, references that change something, and floating point

## Last: write the rules down and prove them

Until this is done, borrow checking must not be described as sound.

- [ ] **Write every rule down**, each with examples that are accepted and examples that are refused. Use the examples as tests, so that the text and the checker cannot drift apart.
- [ ] **Have the rules reviewed** by someone who did not write them.
- [ ] **Model a small core language in Lean**, with places, borrows, lifetimes, calls, loops, moves and destructors, and define what counts as an error when it runs.
- [ ] **Prove that an accepted program never reaches such an error.**
- [ ] **Cover trusted code.** State what a trusted function has to prove so that Strict code can use it safely, as [RustBelt](https://plv.mpi-sws.org/rustbelt/popl18/) does for Rust.
- [ ] **Connect the model to the checker**, because a proof about the model says nothing about the C++ code of auvld by itself.
