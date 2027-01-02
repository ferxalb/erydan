# Projects

```sh
ery new hello
cd hello
ery run
ery test
```

`ery` is the short name that an [installed](cli.md#installing) compiler has. `erydan` takes the same commands.

| Command | Does |
| --- | --- |
| `ery new NAME [--template T]` | makes the directory NAME with a [project](#templates) and its tests |
| `ery init [--template T]` | the same in this directory. Files that are there stay as they are, and each is named |
| `ery templates` | lists the kinds of project |
| `ery run [-- WORDS]` | builds what changed and runs it. WORDS are its arguments |
| `ery dev [-- WORDS]` | watches `.ery` files beside the entry (and `ery.toml` in a project), rebuilds natively on changes, keeps the previous process alive on errors, and restarts on success |
| `ery FILE.ery [-- WORDS]` | shortcut for `ery run FILE.ery [-- WORDS]` |
| `ery check` | reads the program and shows the first error |
| `ery build [--debug \| --release] [--backend native \| c \| wasm] [--json]` | builds the project with an explicit profile and backend; compatible projects default to `native` in both debug and release |
| `ery build --wasm` | makes `build/wasm/NAME.wasm`, a [module](language/portable.md) of the public functions |
| `ery test [FILE]` | runs the tests |
| `ery fmt [--check] [FILE]` | lays out the sources, or says which ones are not |
| `ery clean` | removes what was built |
| `ery doctor`, `ery targets` | what this host has, and what can be built on it. `network runtime` is `found` if a program with `std::netx` can be built here |
| `ery update [--check]` | replaces an installed compiler with the newest [signed release](installation.md#updates), or says which one that is |

Commands work from every directory of the project. `run`, `check` and `fmt` also take a file by itself, which needs no project. `run` takes a Classic one with `--edition classic`, and without it only in the [form for tools](cli.md), with `--app` or `--json`. Profile (`--debug`, `--release`) and backend (`--backend native`, `--backend c`, `--backend wasm`) are independent. Compatible projects default to `--backend native` in both debug and release. When `--backend native` is requested explicitly, Erydan never falls back to C. If automatic selection must choose C (for example for TLS on `x86_64-linux`), it prints a note to stderr and records `fallback: true` in [build.v13](../schemas/build.v13.json). Human output reports `(backend=..., target=..., profile=..., runtime=..., verification=..., cache=...)` and `--json` emits `build.v13` with the verified artifact byte count and SHA-256.

| Status | Means |
| --- | --- |
| 0 | success |
| 1 | the program was refused, a test failed, a file is not laid out, or something is in the way |
| 2 | the command line or the manifest is wrong, or a permission is missing |

`ery run` ends with the status of the program once that has started.

## Templates

| `--template` | Makes | Permissions |
| --- | --- | --- |
| `cli`, if none is named | a program with a module | none |
| `web`, also `--web` | a web server with routes | network |
| `api` | a JSON API on the port 8080: validation, and notes kept, updated and deleted in a snapshot store | network, store |
| `tool` | a command that takes the name of a file and counts it | files |
| `wasm` | functions for a [WebAssembly module](language/portable.md), with `target = "wasm"` | none |

The permissions hold for whatever program is in the project, also one that was
there before `ery init`, so a kind that has some prints them. A `.gitignore`
that was there is not changed: the lines that it may lack are printed.

Each has tests and a `README.md` that says what it does and does not. The
[files](../templates/) are part of the compiler, so making a project reads
nothing from the network. A name that is no template is E012, and nothing is
made. The `api` project creates, reads, updates and deletes notes in a bounded
snapshot store under `ERYDAN_STORE_DIR` ([ADR 038](adr/038-store-publication.md)).
It is built as native code on every host that has a native target. Elsewhere it
goes through C, and a host without a C compiler answers E502.

## Skills for coding agents

[`skills/`](../skills/) teaches an agent the language and the commands
(`erydan`) and how to write a server (`erydan-backend`). Each is a directory
with a `SKILL.md`, the format of skills.sh:

```sh
npx skills add ferxalb/erydan
```

That command is not part of Erydan. It needs Node.js, and `ery` never runs it.
Every program in the skills is checked by the `project` suite.

## Files

| | |
| --- | --- |
| `ery.toml` | what the project is |
| `src/main.ery` | the entry. Modules are the files beside it |
| `tests/*_test.ery` | tests. They reach the modules in the directory of the entry |
| `build/` | what Erydan made. It can always be removed |

## ery.toml

```toml
name = "hello"
version = "0.1.0"
edition = "2027"
entry = "src/main.ery"
target = "native"

[permissions]
network = false
files = false
store = false
random = false
time = false

[settings]
names = ["PORT"]

[editions]
classic = ["old_module"]
```

`name`, `edition` and `entry` are needed. `edition` is `"2027"`, `"2026"` or `"classic"`, `target` is `"native"` or `"wasm"`. An entry is a path inside of the project. This is a part of TOML: strings on one line, `true`, `false` and lists of strings. A key that is not shown here, one that stands twice, and any other value is E018. The file is data. Nothing in it is run, and no command for projects reads the network.

Permissions default to allowed in `ery run`, `ery dev`, `ery test` and `ery build`, so neither `--allow-*` flags nor `[permissions]` entries are required for day-to-day development. Set a key to `false` in `ery.toml` (for example `network = false`) to deny it; `--allow-net`, `--allow-files`, `--allow-store`, `--allow-random` and `--allow-time` still override `false` for a single command. The [tool protocol](cli.md) remains deny-by-default. When `store` is allowed and the program uses `std::store`, `ery run`, `ery dev` and `ery test` forward only `ERYDAN_STORE_DIR` from the host environment. Every native target has the snapshot store.

`[settings]` names up to 32 variables of the environment that the program may read with [`std::config`](language/ambient.md#settings). That remains explicit: `ery run`, `ery dev` and `ery test` hand over these and no others, and `--allow-setting NAME` adds one for a single command. A value never stands in `ery.toml`.

## Building again

Every `build`, `run` and `test` makes the program again from the sources: nothing built earlier is used, as whoever can write `build/` could have put it there. `run` and `test` make it in a private directory of the system's place for temporary files and keep nothing in the project. A build writes one file for each of `build/debug`, `build/release` and `build/wasm` and name of a project, and no cache, so what `build/` holds does not grow with the number of builds. A file that already holds exactly what was built is not written again, and the build says `unchanged`. Another is replaced atomically. Every built executable is verified before publication (regular file, non-empty, executable mode, or `\0asm` header for WebAssembly).

One build or clean of a project runs at a time and another waits for it. A build works in `build/staging`, and removes what a stopped one left there, as well as the `build/cache` of version 0.0.1.

`ery clean` removes only what Erydan made under `build/`, which it knows by the mark `build/.erydan`. Other files in there stay. A `build` that has no such mark, or that is a link, is refused and not touched (E020).

## Tests

```erydan
def half(n)
    n / 2
end

test "half of an even number"
    assert half(10) == 5
end
```

`ery test` takes the files in the order of their names and the tests in the order in which they stand. `ery check FILE` checks a file with tests too. Each test is a program of its own that ends after 10 seconds, or `--timeout SECONDS`, and has no input. What a failed test printed is shown.

| | |
| --- | --- |
| E021 | an `assert` does not hold. The place is shown |
| E022 | the test took too long, ended with a trap or ended early |

A file has at most 100 assertions in one test, and no two tests of one name.

## Layout

`ery fmt` gives a source four spaces for each block, one space around operators, one empty line at most and one line break at the end. It keeps line breaks, comments and literals, and never breaks a long line. Both editions have a layout, and no file is changed from one to the other. A file that does not parse is left as it is. Before a file is replaced, the driver compares the tokens of both versions by itself and refuses a layout that changed any of them (E023). A second run changes nothing.

## Errors

```text
error[E203]: literal outside its type
 --> src/main.ery:2:15
  |
2 |     x: Byte = 300
  |               ^^^
```

An explanation follows where there is one, and `= try:` with a way out. `--diagnostics json` gives one JSON object instead, [diagnostic.v4](../schemas/diagnostic.v4.json), with the code, the file, line, column and byte offsets. Lines and columns count from 1, columns in characters. Codes never change their [meaning](internals/frontend.md).
