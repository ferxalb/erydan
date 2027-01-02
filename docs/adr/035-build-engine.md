# ADR 035 · Accepted

On macOS, and on Linux on x86-64, Erydan can be built and rebuilt by an engine of its own, `ery-build`, without CMake or make. Extends [ADR 031](031-erydan-in-erydan.md). How to run it: [development](../../DEVELOPMENT.md#building-without-cmake). CMake stays for the suites, the gates, installation, releases and every other host.

## Context

A build without changes of `erydan` alone took about 5 s with Unix Makefiles, all of it processes that look for work. What has to be decided is small: a graph of under 200 actions and the digests of their files.

## Decision

* **The planner is Erydan.** tooling/erydan/plan.ery has the closure of the goals, their order, the cycles, why an action is stale and what a change can reach. tooling/build, in C17, is its adapter: files, digests, processes, the lock and publication. The planner is given numbers and digests and no names, and reaches nothing of the host.
* **One statement of what both builds share.** tooling/sources.txt has the sources, the parts, the warnings, the macros of the driver, the settings of the runtimes and the libraries of each system, and CMakeLists.txt reads it. tooling/build/product.txt has what CMake says in its own terms. `equivalence` compares the commands of both.
* **Legitimate differences.** The engine states the optimization of CMake's Release build; it calls `/usr/bin/cc` where CMake records the compiler that it was configured with; it gives every source the same include directories, a superset of CMake's; it compiles a source once, so `ery-build` has driver/sha256.c with macros of the driver, which that file does not read; it orders objects differently; and it installs, tests and cross-builds nothing. Like CMake it links the driver against archives, so that the driver has only what it uses.
* **Content decides.** An action runs if it never did, or if its command, an input or a product differs from what was recorded. A command includes the paths of nothing but the sources and the output, and the size and time of the compiler, archiver and linker and the digest of the SDK's settings, or on Linux of the headers that state the versions of the C library and of OpenSSL. A product that has the bytes of the one before is not written, and what reads it does not run. Headers are those that the compiler names (`-MMD`).
* **No work, no process.** While the recorded tools are unchanged nothing is asked of the host. Before anything runs, `xcrun` is asked again, so that no tool is executed from a path that was read from the output directory.
* **Linux has its tools in fixed places.** They are `/usr/bin/cc`, `ar` and `ld`, so nothing is asked of a process. OpenSSL is used where its header and library are in the places of the system. CMake looks in more, which is a difference where it finds one there. The runtime of `std::netx` for native programs has sources of the other runtime with settings of its own, so the recipe keeps such a group apart and compiles those twice.
* **The output is derived and private.** It must be a directory of the user that nobody else writes, empty or with the engine's mark in its lock. See [the security model](../security-model.md#building-erydan). There is no cache of programs of users and none is added.
* **No daemon, no database, no download.** One process, one lock, one record file of at most 4 MiB, at most 1,024 actions and 4,096 files. Actions run one at a time, each with a deadline of 300 s, in a process group that an interrupt ends. Products of actions that are gone are removed.

## Bootstrap

| Stage | What builds it | State |
| --- | --- | --- |
| 0 | CMake and a C17 compiler | the reference, unchanged in what it needs |
| 1 | a C17 compiler: tooling/bootstrap.sh once, then `ery-build`. The parts in Erydan become machine code without C | reached on macOS and on Linux on x86-64 |
| 2 | an earlier Erydan, with no new C to compile | not reached |

Stage 1 still compiles all C sources with the C compiler of the system and links with its linker, against libSystem and the SDK or the C library of Linux. Stage 2 is not a matter of the build engine. It needs:

* the compiler in Erydan: the frontend, semantic, EryIR and its validator, and a backend are C, and `stage` is that C. No Erydan compiler of Erydan exists;
* the rest of the native backend and the witness, the driver and the runtime of `std::netx`, which are C;
* a host adapter for an engine in Erydan: the language starts no process, names one file in one directory and can neither rename nor list ([files](../language/files.md#not-provided)).

### The way to Stage 2

Each step leaves a compiler that builds and a check that can fail. None is a date, and a later one needs those before it.

| Step | What it gives | Shown by | State |
| --- | --- | --- | --- |
| 2.1 | the parts in Erydan are made again, byte for byte, by a compiler that has them | `self_made` | reached |
| 2.2 | what the native backend decides and writes is in Erydan: after the writers, the multipliers and the scan for registers, the order of values, facts, the rest of allocation, selection and the fixed sequences | each part against its C reference, and the witness in C | begun |
| 2.3 | the witness in Erydan, from [its contract](../internals/native.md#witness) and not from the generator | the forgeries and planted defects that hold the one in C | not begun |
| 2.4 | the frontend and the validator in Erydan, as two implementations as they are now | the same EryIR and the same diagnostics as in C, for every source of the suites | not begun |
| 2.5 | the driver, the runtime of `std::netx` and the host adapter in Erydan | the suites of both | begun with parts of the driver |
| 2.6 | an earlier Erydan builds the next one, and that one builds itself to the same bytes | 2.1 for the whole compiler | not begun |

C references stay until 2.6, since `stage` starts from them. Until then a part in Erydan takes C out of the driver and not out of the bootstrap.

## Qualification

`plan`, `builder` and `equivalence` run in the `local` profile. `bootstrap`, which builds everything from nothing, is in the full set and not in `local`. All of them exist where the engine does, so the job of a pull request runs them on Linux. The tools and the SDK of macOS are seen only there: tooling/affected.cmake names `sanitizers-macos`, which runs the full set on both architectures of macOS, for a change to the engine, the bootstrap, the source manifest or the two parts in Erydan that are new here. Sanitizers instrument the C; the parts in Erydan are checked by their own bounds and by the suites.

## Consequences

* A change to the compiler changes `stage`, which makes the parts again with it. A change to the planner or the engine takes effect on the run after the one that built it.
* Two builds into one directory wait for each other. A kill that cannot be caught loses the record of that run, and a tool that was running ends by itself.
* The engine knows no Linux on ARM64 and no cross build, builds no suite and installs nothing.
