# @NAME@

@ABOUT@```bash
cmake --list-presets
cmake --preset @NAME@-<platform>
cmake --build --preset @NAME@-<platform> --config Release
```

`auxid validate` checks the code. [auxid.toml](auxid.toml) says what it checks: every file has the profile `strict`.
