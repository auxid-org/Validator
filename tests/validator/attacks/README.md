# Attacks

Programs written to get past the borrow checker. `tests/validator/attacks.py` checks that every one is still refused, on the same line and by the same rule as in `expected.txt`. A `hole_` file was once accepted with no error, although it is wrong.

| Folder | Written by | Date |
|--------|------------|------|
| `opus` | Claude Opus 5.6, told to break the checker, and later to compare it with Rust | 2026-12-23 |
| `neon` | Gemini 4 Neon, given the same task | 2026-12-23 |
| `own` | The author of the checker, while fixing what the other two found | 2026-12-23 |

These programs are kept as they were written, so read the comments in them with care:

- Some of the programs in `neon/caught_*.cpp` are valid C++, such as `v.push_back(v[0])` and `std::vector<bool>`. Refusing them is a limit of the checker, not a success.
- Others are refused only because Strict does not support what they use, such as `goto` or `std::swap`. They start to test something on the day it is supported.
- Most of `neon/bounds_preconditions.cpp` is accepted, because the tests use a standard library that stops the program at these mistakes. Without such a library, `check` refuses the file.
- Many programs follow a `unique_ptr` without checking it. That became an error later, so `maybe-empty` is often reported next to the mistake that the program is about.
