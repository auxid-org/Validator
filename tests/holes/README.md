# Known holes

Programs that the validator still accepts although they have undefined behavior, or that mislead in another way. An Opus 5.6 agent wrote most of them on 2026-12-23. No test suite runs them. When one is fixed, move it to [../attacks](../attacks), or to [../link](../link) if it needs several files.

| Program | What goes wrong |
|---------|-----------------|
| `destroyed_global` | The destructor of one global reads another that is already destroyed |
| `empty_proof` | A proof under a condition that can never be true. The proof files are not here |
| `req` | `--sanitize` stays clean although an `AU_REQUIRES` is broken |
