---
name: erydan
description: Write, test and build programs in the Erydan language (.ery files, ery.toml, the ery command). Use when creating an Erydan project, editing .ery code or fixing an Erydan error code.
---

# Erydan

Erydan is an experimental systems language with checked arithmetic, owned
buffers and exclusive loans, without a garbage collector. Do not present it as
ready for production. It is young: check what you write, never guess a function.

## Start

Look for `ery.toml`. Without one, make a project:

```sh
ery --version
ery templates
ery new NAME --template cli    # or web, api, tool, wasm
cd NAME
```

`ery init --template T` does the same in the current directory and keeps the
files that are there. If `ery` is missing, ask before installing anything.

## Work in a loop

```sh
ery check          # first error, without a build
ery test           # tests/*_test.ery
ery fmt            # one layout
ery run            # build and run, ery run -- WORDS passes arguments
ery build --release
```

Run `ery check` after each change and `ery test` before you say it works. Add
`--diagnostics json` to read errors as data. A code such as E203 keeps its
meaning forever.

## The language

```erydan
struct Point
    x: Int
    y: Int
end

def norm(p: Point)
    p.x * p.x + p.y * p.y
end

def main()
    total = 0
    for value in [10, 20, 30]
        total += value
    end
    p = Point(x: 3, y: -4)
    print("total {total}, norm {p.norm()}")
end
```

* `Int`, `UInt`, `Byte` are `i64`, `u64`, `u8`. Conversions are written, as `Byte(x)`.
* `Text` is UTF-8, `Bytes` is any bytes. `"{name}"` inserts a value into text.
* `and`, `or`, `not`. Comments start with `#`.
* `x = try call() else other` handles a result with `ok` or `status`.
* `own(Byte, n)` makes a buffer with one owner. `move(b)` hands it over and
  `copy(text)` makes a second one. A moved name cannot be used again.
* A function that changes a sequence takes `mut Bytes`. Two loans of one
  buffer cannot overlap if one of them changes it.
* The last expression of a function is its result. The result of `main` is the
  exit status.

## Modules and tests

`use name` reads `name.ery` beside the entry. Only `pub` items are reached, and
a `pub` function that nothing in the program calls states its types.

```erydan
def half(n)
    n / 2
end

test "half of an even number"
    assert half(10) == 5
end
```

## The library

`io`, `args`, `fs`, `text`, `json`, `net`, `http`, `netx`, `web` (and
`std.store` for bounded compare-and-publish snapshots under `ERYDAN_STORE_DIR`,
`std.random`, `std.time` and `std.config` for random bytes, the time of day and
named variables of the environment).
There is no other package source. `fs` reads a whole file and creates one that
is not there (`fs.read_file`, `fs.create_file`). It cannot replace, append to,
list or remove a file.

## Permissions

A program reaches files, the network, the snapshot store, random bytes and the
time of day only with permission: `[permissions]` (`files`, `network`, `store`,
`random`, `time`) in `ery.toml`, or `--allow-files`, `--allow-net`,
`--allow-store`, `--allow-random` and `--allow-time` for one command. Variables
of the environment are named in `[settings] names = ["PORT"]` or with
`--allow-setting PORT`. Never write a secret into a file or print it. Ask before
you give a program a permission that it did not have.

## When something is refused

Read the message and fix the cause. Do not work around a check. For web servers
see the skill `erydan-backend`.
