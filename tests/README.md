# Tests

Every suite is a script that gets the path of `auxid-validator`, finds the other tools next to it, and exits with 0 if all is well. `ctest` runs all of them. To run one:

```bash
python3 tests/validator/rules.py out/build/auxid-arm64-darwin/bin/Release/auxid-validator
```

| Suite of `auxid` | Checks |
|-------|--------|
| `cli` | Every type of new project builds and passes. The settings, the build directory and the exit codes are right |
| `install` | An installed copy works without the source tree and the build directory |
| `debug` | `auxid debug` gives the right answer about programs that crash, hang and change values |

| Suite of `auxid-migrate` | Checks |
|-------|--------|
| `migrate` | The report, and that `check` fails for new problems only |
| `fix` | It only writes lifetimes that follow from the code |
| `remove` | Every annotation goes, and the machine code stays the same |

| Suite of `auxid-validator` | Checks |
|-------|--------|
| `agent` | The output for AI agents, that every rule is explained, and what `--since` finds |
| `rules` | Every report on every line of the test programs, with none missing and none extra |
| `rulebook` | Every example in [docs/rules.md](../docs/rules.md) is accepted or refused as it says |
| `attacks` | Programs written to get past the checker are all still refused, for the same reasons |
| `believed` | A library that is believed has to be built with the same checks as the code that uses it |
| `hardening` | A standard library built without its own checks is an error, for every function that relies on them. With the checks, each such call on an empty object stops the program |
| `inputs` | Functions that are wrong for some input are found without running them, and right ones are not reported |
| `hints` | `--hints` finds likely bugs in code without lifetimes, and does not report code that is right |
| `compliance` | Code that is not compliant, or was not checked, is always reported |
| `arithmetic` | Undefined arithmetic is an error without the flags, and stops the program with them |
| `link` | Files of one program that disagree are refused, and files that agree are not |
| `sanitize` | `--sanitize` finds mistakes that only show when the code runs, including false `AU_REQUIRES`, `AU_ENSURES`, `AU_INVARIANT` and `AU_ASSERT`, in single files and in projects |
| `proofs` | The examples are proven. Broken C++ and dishonest proofs are refused |
| `compare` | C++ functions and their Lean translations give the same results, and panic exactly where C++ is undefined |
| `modules` | Lifetimes are read from imported modules, and the validator compiles the modules itself if those of the build are missing or of no use |
| `normal` | Ordinary builds get no warnings and the same machine code as with no macros |
