# Asking about a run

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

`--seconds=N` before the program changes the time limit. It exits with 1 if the program crashes, fails or hangs, and with 2 if there is no answer. The program has to be built with `-g`, and best without optimization. On Linux with glibc, `hang` also says who holds the lock that a thread waits for, and names a deadlock. macOS needs developer mode, and `auxid doctor` says if it is off. `who` does not work on macOS yet, because LLDB misses changes there. On Windows, `auxid debug` does not work yet.
