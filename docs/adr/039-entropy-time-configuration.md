# ADR 039 · Random bytes, the time of day and settings

Gives programs random bytes, the time of day and the settings that their operator chose. Implemented as EryIR 16, with the state of its checks in HANDOFF.md. Extends [ADR 024](024-arguments-and-files.md) and [ADR 025](025-sockets.md).

## Context

A server cannot make a session, a salt, a nonce or an identifier that nobody guesses: `std::crypto` has the hashes and takes every secret from its caller. It cannot say when a record was made or whether a token has expired, since the only clock is monotonic. It cannot be told a port, a key or the address of another service but by its arguments, which other users of a host can read.

All three are facts of the host that a program reads and cannot change. None needs a handle or leaves state behind.

## Decision

* **Three operations, each complete**, after the last one of EryIR 15, in EryIR 16:

  | Operation | Takes | Gives |
  | --- | --- | --- |
  | `ENTROPY` | a `LOAN` of `u8` | fills all of it, or an outcome that says it did not |
  | `WALL_CLOCK` | nothing | nanoseconds since 1970-01-01 in UTC without leap seconds, or 0 if the host has none |
  | `SETTING` | the bytes of a name, a `LOAN` of `u8` for the value | an outcome and a count, as `ARG_GET` |

* **Entropy is whole or an error.** `random::fill(buffer)` is true or false. After false every byte of the buffer is 0, and nothing stands in for the source: no time, no number of a process and no generator of our own. An empty buffer is true. The source is `getrandom` without flags on Linux, which waits until the kernel is ready, and `getentropy` on macOS. Both are asked for at most 256 bytes at a time.
* **Numbers and identifiers are Erydan.** `std::random` has `below(limit)` without bias, by rejection, and a version 4 UUID and a token of letters, over the one operation.
* **The time of day is not for measuring.** It can go back. Deadlines stay with the monotonic clock. `std::time` has `now()` and, in Erydan alone, the calendar: RFC 3339 and the date of HTTP, both ways, in UTC. Zones are not provided, as they are files of the host.
* **A setting is a variable of the environment that the project names.** A name has 1 to 64 bytes of `A` to `Z`, `0` to `9` and `_`, does not begin with a digit or with `ERYDAN_`. Each engine checks that before it asks the host. A value has at most 65,536 bytes, as an argument, and is bytes, not text. `Missing` and an empty value are different. `Small` says how many bytes it takes. If a name stands twice, the first counts.
* **Permission.** Names are the grant, so there is no second switch for them:

  ```toml
  [permissions]
  random = true
  time = true

  [settings]
  names = ["PORT", "SESSION_KEY"]
  ```

  For one command there are `--allow-random`, `--allow-time` and `--allow-setting NAME`. `ery run` and `ery test` hand over the variables that are named and no others, as they do for `ERYDAN_STORE_DIR`. Each missing grant has a diagnostic code of its own. `inspect` and the record of a build get new versions that list `entropy`, `wall_clock` and `settings`.
* **A secret stays out of every message.** No diagnostic, record or log has the value of a setting. A name can be in the manifest and in what `ery run` says is missing.
* **Tests repeat.** The interpreter takes the three from its caller, as it takes files. A handler gets its time and its random bytes as parameters, so that its test states them. `run --json` refuses the operations.

## Native, without a new path through C

The rule of the repository is that new work does not add to what depends on C. So:

* The modules are Erydan, and each native target has the routines: `x86_64-linux` by calls of the kernel, `x86_64-macos` and `aarch64-macos` by `getentropy` and `clock_gettime` of libSystem, and settings from the environment that the entry already finds.
* The routines are written as instructions of the backend and are not taken from what Clang makes of a C source, as those of the store were. The reviewer reads the instructions. The witness knows each form by its digest, and `runtime` follows each in the emulator with every change of one instruction.
* The C backend refuses the three with E504. This has a price: `aarch64-linux`, and TLS on Linux, have only that backend, so programs there do not get them until they are native. A server on Linux can have TLS ended by a proxy before it.
* The interpreter is C and needs an adapter in the driver for the three. It is the one addition in C, and the reference that native code is compared with.

The runtimes exist in forms for what a program uses, and one more choice would double them. So each of the three is a part behind a complete runtime, which needs no change in its entry, and a form is a sum and not a product.

## Checks

* Interpreter and native code against the same model of the host: a source that gives parts, is interrupted, fails at once and fails after a part; a buffer of 0, 1, 255, 256, 257 and 65,536 bytes; a clock that goes back and one that fails.
* After a failed fill every byte is 0, also those that the host had written.
* Names at 0, 1, 64 and 65 bytes, with each byte that is not allowed, and `ERYDAN_STORE_DIR`. Values at, one under and one over the buffer.
* A child of `ery run` has the named variables and no others.
* The calendar against written dates: both ends of leap years, 1970, 2000, 2100 and the last second that fits.
* Planted defects: a partial fill that is `Ok`, a missing zeroing, a name that is not checked, and one grant taken for another.

## Order

| Step | Gives | State |
| --- | --- | --- |
| 1 | the three operations and modules, `[settings]` in the manifest | written |
| 2 | sessions and signed tokens in the `api` template | not begun |

## Not chosen

* **A generator seeded once.** After a fork two workers would give the same bytes. The system has solved that.
* **The whole environment.** A program would see the secrets of others that started it.
* **A file of settings.** It is one more format and one more file with secrets. A program that wants one has `std::fs`.
* **A time with the zone of the host.** The same program would write other records on another machine.

## Settled

1. The C backend refuses these operations, with the price above.
2. A built program is not held to the names. Its operator chooses its environment, and a list inside of the program would be a second copy of the manifest.
3. Random bytes need a grant. They give a program no access, but its runs no longer repeat, and `inspect` should say so.
4. Importing all standard modules fits the program's declaration budget. The
   declaration limit is now 80. The EryIR type encoding is unchanged.
