# @NAME@ in a browser

This needs the [Emscripten SDK](https://emscripten.org/docs/getting_started/downloads.html). Run its `emsdk_env.sh` in the terminal first, then:

```bash
cmake --preset @NAME@-wasm32-emscripten
```

```bash
cmake --build --preset @NAME@-wasm32-emscripten --config Release
```

```bash
ctest --preset @NAME@-wasm32-emscripten
```

The first two make `@NAME@_wasm.mjs` and `@NAME@_wasm.wasm` in `out/build/@NAME@-wasm32-emscripten/bin/Release`. Put both on a web server, and use them from a page:

```js
import make from "./@NAME@_wasm.mjs";

const module = await make();
module._@PREFIX@_init();
console.log(module._@PREFIX@_twice(21)); // 42
```

- What the page can call is in `wasm_entry.cpp`.
- The module uses threads. Browsers only allow that if the server sends the headers `Cross-Origin-Opener-Policy: same-origin` and `Cross-Origin-Embedder-Policy: require-corp`. For a build without threads, set `AUXID_WASM_THREADS` to `OFF`, and take `-pthread` out of `CMakeLists.txt`.
- `auxid validate` checks a build for your own computer, so not `wasm_entry.cpp`.
