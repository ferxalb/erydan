# Random bytes, the time of day and settings

Three facts of the host that a program reads and cannot change ([ADR 039](../adr/039-entropy-time-configuration.md)). Each needs a [permission](#permission) of its own. The 2026 edition names the modules `use std.random`, `use std.time` and `use std.config`.

## Random bytes

`import std::random` ([source](../../compiler/std/random.ery)). The bytes are those of the system's own source, fit for keys, sessions and salts.

| Function | Gives |
| --- | --- |
| `fill(buffer)` | true, and every byte of the buffer is random. Or false, and every byte is 0 |
| `number()` | a `Number { value, ok }` of 64 random bits |
| `below(limit)` | a number under `limit`, each as likely as the others. Not `ok` for a limit of 0 |
| `token(buffer)` | like `fill`, with letters, digits, `-` and `_` only. A byte holds 6 random bits, so 22 bytes hold more than 128 |
| `uuid(buffer)` | writes a version 4 UUID in lower case to the first 36 bytes. False for a shorter buffer, which stays as it is |

Look at the answer before the bytes are used. Nothing stands in for a source that fails.

## The time of day

`import std::time` ([source](../../compiler/std/time.ery)).

| Function | Gives |
| --- | --- |
| `now()` | nanoseconds since 1970-01-01 in UTC without leap seconds, 0 if the host has no such clock |
| `seconds()` | the same in whole seconds |
| `date(at)` | the `Date { year, month, day, hour, minute, second, weekday }` of these seconds. Sunday is 0 |
| `seconds_of(year, month, day, hour, minute, second)` | the way back, a `Seconds { value, ok }`, for 1970 to 9999 |
| `days_in(year, month)` | the days of a month, 0 for one that does not exist |
| `format_rfc3339(at, buffer)`, `format_http(at, buffer)` | 20 bytes as `2026-01-01T00:00:00Z`, 29 as `Thu, 01 Jan 2026 00:00:00 GMT`. A `Result { count, ok }`. Without room `count` says how much it takes |
| `parse_rfc3339(bytes)`, `parse_http(bytes)` | the seconds of such a text. An offset of RFC 3339 is applied and a fraction is dropped |

This clock can be set and can go back. Measure with `net::now()`, which cannot. The calendar asks the host for nothing, but a program that imports the module needs its permission. Time zones are not provided.

## Settings

`import std::config` ([source](../../compiler/std/config.ery)) reads variables of the environment.

| Function | Gives |
| --- | --- |
| `get(name, buffer)` | the bytes of the value, and a `Result { count, status }` |
| `number(name, otherwise)` | a decimal `Number { value, status }`, and `otherwise` if nobody set it. Anything else in it is `Invalid` |

| Status | Means |
| --- | --- |
| `Ok` | `count` bytes are in the buffer. 0 is a value that is empty |
| `Missing` | the host has no such variable |
| `Small` | the value takes `count` bytes, and the buffer has fewer |
| `Large` | the value has more than 65,536 bytes |
| `Invalid` | this is no name of a setting, and the host was not asked |
| `Failed` | the host could not say |

A name has 1 to 64 bytes of `A` to `Z`, `0` to `9` and `_`, and begins neither with a digit nor with `ERYDAN_`. A value is bytes, and not always text. If a name stands twice, the first counts.

Settings are where a secret comes in: an argument can be read by other users of a host. No message, record or log of Erydan has a value. Do not print one.

## Permission

| Uses | `ery.toml` | Tool protocol / override | Without it |
| --- | --- | --- | --- |
| `std::random` | defaults allowed in `ery`; `random = false` denies | `--allow-random` | E030 |
| `std::time` | defaults allowed in `ery`; `time = false` denies | `--allow-time` | E031 |
| `std::config` | `[settings] names = ["PORT"]` | `--allow-setting PORT` | E032 |

`ery run`, `ery dev` and `ery test` hand over the variables that are named, and no others. **A built program reads the environment that it is started with**, by any name that is one of a setting. Who starts it chooses what is in there.

Native programs for `x86_64-linux`, `x86_64-macos` and `aarch64-macos` have all three, and so has the interpreter. The C backend refuses them with E504, so they are not there for `aarch64-linux`, nor for a program on Linux that needs the C backend for TLS. A [library](library.md) and [WebAssembly](portable.md) have no operations on a host.
