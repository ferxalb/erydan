
`ery build` makes `build/wasm/NAME.wasm`, a module with no imports. Its exports
are the public functions of `src/main.ery`, the entry. A module cannot print or
own buffers. `ery run` runs `main` as a native program and ends with its result.
