# Erydan handoff

## Current state

The [2027 edition](docs/language/edition.md#2027) is the default (ADR 041):
`break`, `continue`, `match`, tables with lists, maps and Text, and handler
blocks that share state (ADR 042). All in the frontend (`match.c`, `table.c`,
`inlined` and `responded` in `serve.c`) and `std::core`. EryIR is unchanged.
`serve.c`, `statement.c` and `table.c`: over 700 lines where so, each keeps one
responsibility. The host primitives moved from `expr.c` to `host.c`, which
leaves `expr.c` at about 800 lines of operators, literals and names.

A review of this found, and `edition_2027` now covers: columns of a `const`
table and of keys could be written; two Text fields or a `region` around
`listen` gave E301; `break` in a handler block left the server loop; a row
took an `own Byte[]`; the index was made again after each `add`; `ery fmt`
misread a handler line with a comment; and a row with Text could not be stored
from its name. After the last of these fixes `edition_2027` and `state` passed on
`Ubuntu 24 x86_64`, in Release and with sanitizers. The planted defects 3 and 5 of
that list in `tests/defects_loops.cmake` are in the run that
[Linux on x86-64](#linux-on-x86-64) describes. The other seven failed the suite.

Not verified for this: the last tree on `macOS 26 x86_64`. No performance was
measured.

For backends, not built: state shared between workers, or kept after the
server ends (`std::store` is separate); tables that grow past their room;
Text over 128 bytes in a row; a trap for a long Text has its place in
`std::core`, not in the program; enums with data.

The source says **v0.0.2**, which is not tagged or released. `ery new` and
`init` take `--template`. The files of each kind are in [templates/](templates/)
and are held in the driver as the standard library is, by
driver/starter.c.in, with a `starter` line each in tooling/sources.txt. Adding a
file needs that line, a line in starter.c.in and one in the table of
driver/project.c. [skills/](skills/) holds two skills in the format of
skills.sh. Their programs are checked by `project`; their prose is not, and
installing them with the `skills` command has not been tried against the
published repository.

The templates are data in the C driver. No host work was moved to C for them,
but the driver that writes them is still C. `templates/api` now uses
`std::store` (ADR 038) for create, read, update and delete with revisions.

A review found, and `project` now covers: a note cut inside a character ended a
worker of `api` with E407, a lookup that always failed ended it with E401, and
`ery init` granted permissions to a program that was there without saying so.
`templates/api/src/notes.ery` now uses `encoding.is_utf8()` from the new
`std::encoding` module instead of probing via `web.request(...).is_text()`.

Three pure-Erydan modules were added first (`encoding`, `crypto`, `client`), and
`store` (`compiler/std/store.ery`) brought `STANDARD_MODULES` to 18, and ADR 039 to 21. The 2026
edition reaches them as `use std.encoding`, `use std.crypto`, `use std.client`
and `use std.store`. They are not among the bare names of
`compiler/frontend/head.c`, which would take the files of those names away from
existing projects:

- `compiler/std/encoding.ery` (`is_utf8`, `ct_equal`, strict RFC 4648 hex,
  base64 and base64url, RFC 3986 percent coding, HTML escaping);
- `compiler/std/crypto.ery` (SHA-256 one-shot and streaming, SHA-512,
  HMAC-SHA256/512, HKDF-SHA256, PBKDF2-HMAC-SHA256);
- `compiler/std/client.ery` (effect-free HTTP/1.1 request writer and strict
  response head parser with `Content-Length`, chunked and bodiless handling).
  It refuses `extra` that is not whole fields or that frames the request, and
  reports `close` for a body that ends with the connection.

`compiler/std/http.ery` now emits reason phrases for `202`, `301`, `302`, `303`,
`307`, `308`, `502` and `504` (`304` left unchanged for `tests/conformance/http.c`)
and exposes `find_header_after`, `query_param_after` and `find_cookie`.
`compiler/std/serve.ery` marks a connection whose stream ended with bit 64, and
`excuse()` restarts its time when the server is back to wait, so neither its own
handler nor a later one of the same batch counts. `serve_watch` covers both, and
the shorter time of a connection whose body nobody read.
`open_tls()` no longer prints a macOS-only error message for all `Failed`
results. Differential suites `std_encoding`, `std_crypto` and `std_client` live
under `tests/backend_std.cmake` and `tests/profiles.cmake` (keeping
`CMakeLists.txt` at 990 lines).

`tooling/erydan/sha256.ery` and `tooling/erydan/sha512.ery` are removed.
`compiler/std/crypto.ery` now holds the single implementation of SHA-256 and
SHA-512, adding stack-only `sha256_state_init`, `sha256_state_k`,
`sha256_state_blocks`, `sha256_state_finish`, `sha256_hex`, `sha512_state_init`,
`sha512_state_blocks` and `sha512_state_finish` (all returning `Status`, zero
`own()`). `revision.ery`, `digest.ery`, `digest64.ery`, `blake2b.ery` and
`ed25519_core.ery` import `std::crypto`. `compiler/std/crypto.ery` is 915 lines
and keeps one responsibility (FIPS 180-4, RFC 2104, RFC 5869 and RFC 6070
primitives). To stay within `ARRAY_CELLS` when all 17 standard modules are
imported together, `sha256_k` and `sha512_k` assign entries directly,
`sha512_block` uses a 16-word `w` ring (`sha256_state_blocks` had one too, which
made `digest` a seventh slower, and has its 64 words again), `sha256_hex` computes hex
digits arithmetically, and `sha512_state_finish` calls `sha512_state_blocks`.
`tests/differential/std_crypto.cmake` covers the new state primitives, including
`Small`/`Invalid` boundaries and the 112-byte two-block FIPS 180-4 SHA-512
vector.

- `std::store` (ADR 038, EryIR 15): `STORE_READ` and `STORE_COMMIT` behind
  `--app --allow-store` (`E029`), `ERYDAN_STORE_DIR` opened once with
  `O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC`, fixed names `snapshot.ery`,
  `snapshot.lock` and `snapshot.tmp`, nonblocking `flock`, header subset check,
  stale `snapshot.tmp` removal, exclusive write + sync + `renameat` +
  directory sync, each `F_FULLFSYNC` on macOS (`UnknownCommit` on any failure after `renameat`). Includes
  [inspect.v9.json](schemas/inspect.v9.json),
  [build.v14.json](schemas/build.v14.json), deterministic interpreter host model
  (`interpreter/store.c`), C backend parity (`compiler/backend/c/store.c`), and
  digest-verified native runtimes for `x86_64-macos`, `x86_64-linux` and
  `aarch64-macos` (`compiler/backend/native/x64/store.c`, `store_linux.c`,
  `compiler/backend/native/arm64/store.c`, `compiler/backend/check/runtimes.c`).
  WebAssembly, libraries and C parts refuse store operations (`E504` / `E507`).
  Connected to
  projects via `tooling/erydan/manifest.ery` (`store = true` at cell 50),
  `driver/project.{h,c}`, `driver/develop.c` (forwarding `store` and treating
  `E029` as unplaced), `driver/start.{h,c}` (forwarding only
  `ERYDAN_STORE_DIR`, bounded to 4,095 bytes before `fork()`, when granted and
  used), and `templates/api/` (pure-Erydan
  64-slot × 200-byte snapshot CRUD with `PUT`/`DELETE`, monotonic revisions,
  no ID recycling, immediate `UnknownCommit` error, `503` on nonblocking lock
  contention without spinning). Covered by `store`, `store_darwin`, `std_store`
  (`tests/conformance/store_race.c`), `project`, and eight planted defects in
  `tests/defects_store.cmake`.

Still left for backend completeness and reduced C dependence: qualifying store
durability per host and filesystem, byte-based
`HEAP_BYTES` beyond 1 MiB, shared handler context, non-blocking streaming,
IPv6/peer IP/`AF_UNIX`/UDP in `std::netx`, pure-Erydan DNS/TLS and
`aarch64-linux` native code.

CHANGELOG.md says `Unreleased`. Rename the heading to `## v0.0.2` before the
release, which tooling/release_notes.cmake requires.

`compiler/backend/native/x64/darwin.c` is 870 lines (single responsibility:
Darwin libSystem stubs and entry), `tests/conformance/darwin.c` is 976 lines,
`compiler/std/crypto.ery` is 915 lines, and `tests/defects.cmake` is 1,000 lines
(ADR 038 defects live in `tests/defects_store.cmake`).
driver/develop.c is over 700 lines and keeps one responsibility, the commands
for people. The files of templates are embedded by cmake/starters.cmake, which
keeps CMakeLists.txt under 1,000 lines.

On `macOS 26 x86_64`, Release: the 103 suites of the `local` profile and
`bootstrap` passed (`bootstrap` before the corrections above, and not since), and `skills add` with `--list` on a clone found both skills.
Not run: sanitizers, Linux, arm64, and `sanitizers-macos`, which
tooling/affected.cmake names for driver/develop.c.

With the three modules and the corrections above, the 106 suites of the `local`
profile passed on `macOS 26 x86_64`, Release, and each of the six new planted
defects of `serve.ery` and `client.ery` was noticed there by `serve_watch` or
`std_client`. Not run since: `bootstrap`, sanitizers, Linux, arm64, and the
defects, mutation and `sanitizers-macos` that tooling/affected.cmake names.

With the hash unification above, the 106 suites of the `local` profile and
`bootstrap` (86.03 s) passed on `macOS 26 x86_64`, Release, along with
`public.cmake`. Not run: `sanitizers-macos` (named by `tooling/affected.cmake`
for `tooling/bootstrap.sh`), Linux, arm64, sanitizers, `-DERYDAN_C_PARTS=ON`,
and re-benchmarking `digest` throughput after the unification.

With ADR 038 (`std::store`, EryIR 15) above, the 109 suites of the `local`
profile (`764 s`, including `public.cmake`, `store`, `store_darwin`, and
`std_store`) and `bootstrap` (`88.39 s`) passed on `macOS 26 x86_64`, Release.
`tests/conformance/store.c` also covers forged witness checks (`VIEW` on
`STORE_READ`, `ROUTINE_STORE_COMMIT` link on `STORE_READ`). Not run: Linux,
arm64, sanitizers, `-DERYDAN_C_PARTS=ON`, executing `tests/defects.cmake`
(including the five new defects in `tests/defects_store.cmake`), durability
across power loss, and the 10 `exhaustive.yml` jobs named by
`tooling/affected.cmake` (`defects` for `compiler/ir/flow.c`, `defects-macos`
for `compiler/ir/rules.c`, `campaigns` for `compiler/backend/c/emit.c`,
`sanitizers-macos` for `compiler/backend/check/macho.c`, `mutation` for
`compiler/frontend/expr.c`).

With `std::store` connected to `ery.toml` and `templates/api`, the four focused
suites `project` (`31.14 s`), `std_store` (`3.84 s`), `self_made` (`7.58 s`)
and `built_parts` (`3.52 s`) passed on `macOS 26 x86_64`, Release (incremental
`erydan` build, `--parallel 2`, `-j1`). Not re-run after this change: the full
109-suite `local` profile, `bootstrap`, Linux, `arm64`, sanitizers,
`tests/defects.cmake`, and the `exhaustive.yml` jobs named by
`tooling/affected.cmake`.

`tests/conformance/store_race.c` of 95e3b4f did not compile on Linux: `usleep`
was not declared and the result of `read` was ignored, so the gates stopped at
the build. With both corrected, the 107 suites of the `local` profile passed on
`Ubuntu 24 x86_64`, Release. Not run there: sanitizers, `bootstrap`, and what
`tooling/affected.cmake` names for ADR 038. The correction was not built on
macOS.

Two slowdowns of unreleased changes are corrected, with numbers in
[benchmarks/results.md](benchmarks/results.md#two-slowdowns-before-v002). The ring
of SHA-256 cost an `and` for each of four reads and writes of 48 rounds. And
`excuse()` of compiler/std/serve.ery looked at every place after every wait, so a
server with many places and few busy ones paid for all. Word 23 of the state now
says whether a streaming handler ended since. The `digest` program is still about
twice as large as before `std::crypto`, as it carries the whole module.

[ADR 040](docs/adr/040-declared-limits-and-records.md) (limits that the program
states, a log of records) is recommended for a later version. Nothing of it is
built. Its first step is the budget of memory.

[ADR 039](docs/adr/039-entropy-time-configuration.md) (random bytes, time of day,
settings, EryIR 16) builds on `macOS 26 x86_64` in Release. The `std_ambient`
suite passes on that host with the interpreter, the native program and
`ery run`. Its launcher case selects Classic explicitly so it reaches the
developer command. The routines are `ambient.c` in `compiler/backend/native/x64`
and `arm64`, the host of the interpreter is `driver/ambient.c`, and the planted
defects are in `tests/defects_ambient.cmake`. The first local run found the
ARM64 routines returning in `x0` where the private convention reads `x8`.
After correction, `ambient` passes with modeled execution of all three
targets on the Intel host. Sessions and signed tokens in
`templates/api` remain pending. Linux arm64 is outside this native backend work.

Importing all standard modules had exceeded both the fixed array element and
type declaration limits. `std::web` now shares its fixed response header buffer
between JSON and text and uses a smaller buffer for its fixed parse error.
The header uses 101 bytes: 65 for fixed text, at most 16 for the content type
and 20 for the request ID. The declaration limit is 80 with the same type
encoding, as recorded in ADR 039 and the grammar. `modules`, `backend_core`,
`macho_netx`, `types` and `direct` passed in Release on `macOS 26 x86_64`.
The declared type boundary has a planted validator defect for `types`.
Review of the files above 700 lines that this change touches: `modules.c`,
`resource.c` and `types.c` still cover their existing responsibilities.
`compiler/backend/check/runtimes.c` (732 lines) has one, to know every runtime
by its bytes. Most of it is the tables of digests.
`tests/conformance/store_followed.c` (705 lines) has one, to follow the store
runtimes of two processors against the same model. The two drivers are the part
to move out if it grows.

Before the store correction, `project` returned 500 for a concurrent first
creation on `macOS 26 x86_64`. The opening of `snapshot.lock` could report
`ENOENT` with `O_CREAT`. The macOS host adapters and both native runtimes make
that open up to 8 times in all and then report `Failed`, so a directory that was
removed is a permanent fault and not `Busy`. A probe on that host hit `ENOENT`
in most contended creations and never needed more than a second attempt. The
rule belongs to the host operation since Erydan cannot observe the failed lock
open. `std_store` compares the interpreter, generated C and native results for
an `ENOENT` that passes, one that stays and `EIO`. `store` and `store_darwin`
hold the bound in the runtimes.
It has since run on `Ubuntu 24 x86_64` and `macOS 26 arm64`. The next step of ADR 040
is still a declared memory budget with startup admission checks.
The final Release `local` profile passed all 111 suites on `macOS 26 x86_64`.
`tooling/affected.cmake` selects defects, campaigns, mutation and both macOS
sanitizer jobs. Those on `macOS 26 x86_64` remain pending.

Human CLI shortcuts, default permissions and `E003` guidance (keeping
`ery.toml` and keeping the tool protocol deny-by-default):

- `driver/streams.c` keeps `E003 start end [mN]` and exit status `121` on
  `run FILE --app`, and adds a `note:` line on stderr pointing to `ery run`.
  `driver/human.c` adds an explanation for code `3`.
- `driver/project.{h,c}` keeps tri-state permission cells (`PERM_UNSET`,
  `PERM_DENY`, `PERM_ALLOW`) from `ery.toml`. `write_project()` writes
  `[permissions]` entries only for permissions a template enables.
  `driver/develop.c` grants `files`, `network`, `store`, `random` and `time` by
  default in `ery run`, `ery dev`, `ery test`, `ery build` and `ery FILE.ery`
  unless `ery.toml` explicitly sets one to `false` (overridable with
  `--allow-*`). `[settings]` remains explicit everywhere, and the tool protocol
  (`erydan ... --app`, `--json`, `build --out`) stays deny-by-default.
- `driver/watch.{h,c}` (registered in `tooling/sources.txt`) implements
  `ery dev`: polls `.ery` files beside the entry (and `ery.toml` in a project),
  rebuilds natively via `start_program()` (extracted in `driver/start.{h,c}`),
  keeps the previous process running on build failure, restarts cleanly in its
  own process group on valid saves, and stops cleanly on `SIGINT`/`SIGTERM`.
- `driver/develop.c` is 903 lines and keeps one responsibility (human CLI
  command dispatch and compilation); watching and restarting live in
  `driver/watch.{h,c}`.
- On `macOS 26 x86_64`, Release (incremental `erydan` build, `--parallel 2`,
  `-j1`): `project` (`41.06 s`), `std_ambient` (`13.17 s`), `std_store`
  (`10.47 s`), `streams` (`0.06 s`), `access` (`0.08 s`), `network` (`0.20 s`),
  `network_programs` (`50.06 s`), `update` (`28.77 s`), `command` (`2.27 s`),
  `access_programs` (`64.83 s`), `streams_programs` (`52.07 s`) and `protocol`
  (`22.46 s`) passed, plus `public.cmake`. Not run: full `local` profile,
  `bootstrap`, Linux, `arm64`, sanitizers, and the three `exhaustive.yml` jobs
  selected by `tooling/affected.cmake` (`defects` for `driver/streams.c`,
  `sanitizers-macos` for `driver/develop.c` and the other changed host files).

Corrected with them:

- A client of HTTP/1.0 that asked for `keep-alive` was not told that it got it, and
  waited for the timeout after each response. Its connection now ends, and says so.
  It also got chunks from `stream.begin`, which it cannot read (`serve_burst`).
- If the head of a stream could not be sent, what followed was, and the connection
  stayed until its timeout. Nothing follows now and it ends (`serve_watch`).
- `templates/api`: the number of notes is one constant, its buffers leave room for
  about 1,000 by calculation, equal ids are found in one pass, and a writer tries
  for 250 ms. With `SLOTS` at 1,000 the workers of 95e3b4f ended with E405.
- `examples/edition/load.ery` ended with E405 above about 60 connections. They
  share its memory now, so with 256 a response may have 3,515 bytes.

On `macOS 26 x86_64`, Release, `serve_watch`, `serve_burst`, `stream_web`,
`shortener`, `edition_web`, `http` and `format` passed with these changes. Three of
the four new defects were planted and noticed. **Not run:** the fourth, which gives
chunks to HTTP/1.0; `project`, which has the new case of 1,000 notes; the template
as a server after its change, and `load` with many connections; the rest of the
`local` profile; Linux, arm64, sanitizers and what `tooling/affected.cmake` names.
These have to pass before a push, on a host other than the maintainer's machine.

Recommended for later, besides the two decisions: `digest` and every program with
`std::crypto` carry the whole module, as native code keeps functions that nobody
calls; `std::fs` needs a file that appears whole or not at all, for the shortener;
the routines of the store for Linux and ARM64 were made with Clang; the suites,
installation and releases still need CMake.

A review of the store then found, and the suites named now cover:

- `templates/api` took a slot for each note for good, so the 65th creation was
  507 even when every note had been deleted. A slot now holds the id beside the
  title and is used again. The next id is one more than the highest in any slot,
  deleted ones included, so none is given twice. The snapshot has 14,368 bytes,
  and one of the earlier layout is refused as damaged, with 500 (`project`).
- A writer that lost to others four times got 409. It gets 503, and 409 is only
  for a note that was deleted or has another revision (`project`, with a store
  that always loses).
- On macOS a commit used `fsync`, which leaves the bytes in the cache of the
  drive. The interpreter, generated C and native code use `F_FULLFSYNC`, and
  `fsync` only on `ENOTSUP`, `ENOTTY` or `EINVAL` (`store_darwin`, and
  `std_store` with `tests/conformance/store_sync.c` between each program and the
  system). The eight digests of the store runtimes changed with the adapter.
- A project that has to go through C on a host without a C compiler ended with
  E501 as if the compiler had failed. It is E502 (`std_store`, with a driver
  that finds no compiler).
- The `api` template needed that compiler on every target but `x86_64-macos`, as
  only that one had a native store runtime. `x86_64-linux` and `aarch64-macos`
  have one now, both made with Clang from native/store_source.c, which no build
  compiles, as the rest of the ARM64 runtime is from host_source.c. `store`
  follows both on every host against a directory in memory
  (tests/conformance/store_disk.c, store_followed.c): each call of the system
  fails in turn, and order, status, count and the files left are compared. 25
  changes to that source, each put in by hand, were all noticed. That of
  `x86_64-linux` has since run on [its own system](#linux-on-x86-64), by `std_store`
  and `project`, and that of `aarch64-macos` on `macOS 26 arm64`.
- Four planted defects had a text that was gone or there twice, and
  tests/defects.cmake did not copy `templates`, which the configure step reads.
  The texts of all 920 are in their files exactly once.

The [web guide](docs/language/web.md#crud-and-storage) describes the gap between CRUD
routes and the storage API. The shortener distinguishes a missing link from a
failed or oversized file read.

The [record store example](examples/store/crud.ery) exercises a bounded,
versioned CRUD core in Erydan, with no host operations. The direct suite
compares its interpreter and machine-code results against zero. The examples
now include a versioned snapshot codec with validation before
restore and preserved deletion revisions. The format is described in the
[web guide](docs/language/web.md#record-snapshots).
The remaining storage work is qualifying durability per host and filesystem. Keep the record logic in Erydan.

The maintainer authorized replacing the live snapshot inside a dedicated
store when necessary. [ADR 038](docs/adr/038-store-publication.md) is now
implemented through EryIR 15 (`std::store`), `E029`, `inspect.v9`, `build.v14`,
the interpreter host model, C backend parity, the verified native runtimes,
`ery.toml` (`[permissions] store = true`), selective
`ERYDAN_STORE_DIR` forwarding and `templates/api`. Durability qualification per
host/filesystem remains open.

The snapshot module now checks a proposal's header and successor generation
against the generation supplied by the caller. The restoration example
models two distinct proposals for the same generation and checks that the
second becomes stale after the first advances the generation. This verifies
the comparison in isolation. OS locking and durable publication remain
unverified.

The [checkpoint CLI](examples/store/checkpoint_cli.ery) exercises export
and restore across process boundaries through the existing file runtime.
It writes only new files. The access suite checks the exact checkpoint
bytes for the first two generations, refusal to replace the original and
rejection of missing, truncated and oversized input.

The first public version is **v0.0.1**, with [EryIR 14](docs/internals/ir.md). Public release notes live in [CHANGELOG.md](CHANGELOG.md). The [architecture](docs/architecture.md), [security model](docs/security-model.md) and [CLI reference](docs/cli.md) describe the implementation and its contracts.

## Linux on x86-64

The changes since 5850316 (ADR 039, `ery dev`, the 2027 edition) had been built
and run on macOS alone. On `Ubuntu 24 x86_64` they did not compile. Corrected:

- `driver/watch.c` used `P_tmpdir`, which the C library of Linux declares for
  XSI sources only, and `driver/develop.c` ignored whether `fchdir` worked. A
  failure to go back to the project is said now.
- `sockets` and `mutate` failed on every host and nobody saw it, as they are in
  the full set and not in `local`. Both were behind the contract, not the compiler:
  `sockets` took `ROUTINE_RETURN` for the last routine, and `mutate` required C
  for programs with random bytes, the time or settings, which the C backend
  refuses (ADR 039). `mutate` now requires the refusal of exactly those.

`ery-build` and `tooling/bootstrap.sh` know Linux on x86-64
([ADR 035](docs/adr/035-build-engine.md)), with `libery_netx_linux.a` among the
goals. `plan`, `builder`, `equivalence` and `bootstrap` run there, also in the job
of a pull request, to which `bootstrap` adds about 50 s of one processor. The
settings of the Linux runtime and of OpenSSL moved from CMakeLists.txt to
tooling/sources.txt, which both builds read. Found on the way: `ery-build` gave
`realpath` a buffer smaller than `PATH_MAX`. The suites of the engine are in
tests/builder.cmake now.

| Build of `ery-build` on `Ubuntu 24 x86_64` | Result |
| --- | --- |
| from nothing by tooling/bootstrap.sh, one compilation at a time | 48.5 s |
| without changes | 0.07 s, no process, also with new processes refused by the kernel |
| one empty line added to driver/human.c | 0.16 s, 1 process |
| against CMake's Release build | the 184 objects of sources and all generated parts are the same bytes, and the driver has the same imports |

Run on `Ubuntu 24 x86_64`:

- In Release, all 160 suites of that tree: 157 passed, and `sockets`, `sockets_1`
  and `mutate` failed as above. After the corrections those three, `plan`,
  `builder`, `equivalence`, `affected` and `bootstrap` passed. Among the suites
  that ran here for the first time are `edition_2027`, `state`, `std_store`,
  `std_ambient` and `project`, the last three with native programs.
- In Release with address and undefined-behavior sanitizers, 164 suites: 163
  passed. `bootstrap` failed, since leak detection cannot start in a program that
  may not create processes. Its helper is built without sanitizers now, and it
  passed on its own.
- The `local` profile passed all 113 suites on the files of this change.

**Planted defects.** Those that `tooling/affected.cmake` names for the changes
since 5850316, which include all those of 2027, ran on Linux: 340 were noticed
and 13 were not, none of them for a fault of the compiler.
`tests/harness.cmake` and `tests/defects.cmake` did not ask `edition_2027` about
`serve.c` and the modules of std, where eight are. `store` changed a copy that
shared its instructions with the original, so every check after the first was
refused for the first reason, and it and `ambient` had cases that another rule
refused: five more. With the corrections `tests/defects.cmake` finds all 13 noticed.

The longer mutation and the five campaigns passed there too.

**On `macOS 26 arm64`**, by exhaustive.yml on e19ea71: all 157 suites with
sanitizers passed, among them `bootstrap`, `builder`, `plan` and `equivalence`,
which had never run there, `edition_2027` and `std_store`, and the 18 defects that
only that system shows were noticed. What followed changes tests, lists of
suites and this file, and ran on Linux alone.

**Not run:** `macOS 26 x86_64`, by decision of a maintainer for this work. The
sanitizers and the defects that `tooling/affected.cmake` names for it are due
before a merge. `platform` of exhaustive.yml starts the jobs of one runner.

**Names of hosts** are in native code on Linux since then
([ADR 043](docs/adr/043-names-on-linux.md)): tooling/erydan/resolver.ery reads the
files and answers, runtime/netx/netx_names.c has the sockets. `needs_tls` stands
in the place of `needs_names`. On `Ubuntu 24 x86_64` the `local` profile passed
all its suites on the files of this change, and each planted defect of the reader,
of its sockets and of the writing of addresses was noticed by `netx_names` or
`netx_linux`.

What remains there:

- **TLS in native code.** By decision of a maintainer it is work of its own, with a
  design for security before any code. Until then it needs the C backend, and a
  program with TLS cannot have `std::random`, `std::time` or `std::config`.
- Dynamic libraries are made for macOS alone, and `aarch64-linux` stays refused.
- Names have no DNSSEC, no cache and no services but the two files and DNS.
- `nx_connect` keeps the first address that can start a connection, in every
  engine. It does not try the next one if that one never answers. RFC 6724 orders
  the addresses, which avoids the usual case, but there is no race of two.

## Loops over bytes and `ewc`

In `a371d6b`, `std::text::find_bytes` scanned the pattern to choose its first pair even when the starting offset ruled out a match. The `std_edges` reproducer returned E003 on `macOS 26 x86_64` with a 65,536-byte pattern and repeated offsets past the last possible match. It was the only failure in the 99-suite local pass before the fix. The library now checks the offset before choosing a pair. After the fix, 15 focused Release suites passed on `macOS 26 x86_64`, including `std_edges` in the interpreter and with C and native programs for that host. The full local profile remains to be rerun before pushing. `tooling/affected.cmake` selects the planted defects of `compiler/std/text.ery` for CI.

Native code for x86-64 has three new ways to be shorter in loops ([ADR 037](docs/adr/037-loops-over-bytes.md), [contract](docs/internals/native.md#shorter-loops)): bytes sixteen at a time, the element that the next turn reads kept in a register, and a multiplier for `x + 1` in place of one of 65 bits. EryIR, the C backend and ARM64 are as they were. [examples/ewc](examples/ewc/ewc.ery) counts lines, words, characters and bytes with `std::text` and such loops. Measurements are in [benchmarks/results.md](benchmarks/results.md#loops-over-bytes-on-linux).

Follow-up patches on top of `1441031`:

- **`compiler/backend/native/x64/wide.c` and `native.h`**: raised `PIECES` from 4 to 8 and `WIDE_BYTES` from 480 to 768; allocated constant `xmm` registers dynamically from the registers left below `xmm15 - nsums` (up to 12 with no sums, 8 with four); added `PIECE_ADD` (`c + is`, reusing `-is` via `psubb` and extending leading zero bytes for `c - low`) and `PIECE_SUB` (`k - c`, reversed subtraction). Ranges of two bytes that change by the same amount stay one piece each, as before this change (`pairs` in `wide`). Witness `check/wide.c` accepts all generated instructions and constant registers unmodified. This widens `else if c == 44 || c == 59` with two sums (`352.05 ms` -> `15.99 ms`), 3-branch mutate + `||` (`482.60 ms` -> `28.93 ms`), 5-range hex/sep + `||` (`520.12 ms` -> `28.09 ms`) and `57 - c` (`207.23 ms` -> `15.34 ms`) on 100 MB equivalents.
- **1-bit `bool` state wide loops (`compiler/backend/native/x64/wide.c`, `compiler/backend/check/wide.c`)**: added independent 512-case `(prev, byte)` analysis and emission (`X_NEXT` in `xmm11`, `X_CARRY` in `xmm12`, up to 3 sums in `xmm13..xmm15`, up to 7 constants in `xmm4..xmm10`, `pslldq` by 1, `psrldq` by 15, `por`), direct `X_NEXT`/`X_MASK` computation for all four `(mode, invert)` combinations (avoiding constant overflow on inverted masks), and a shared `wide_prologue()` helper eliminating duplicate entry checks. Loops whose next state depends on `prev` (such as parity toggles) remain scalar. Widens `benchmarks/text/words.ery` (`347.98 ms` -> `34.93 ms` on 100 MB, exact match across lengths `0..65537`).
- **`examples/ewc/tally.ery`**: `measure()` checks `continuations(bytes) == 0` with a wide loop once per chunk and skips per-line `characters()` calls for pure ASCII chunks (`82.91 ms` -> `52.03 ms` for `ewc -L` on 100 MB). `characters()` remains intact for UTF-8 chunks and planted defects. Larger read buffers (`262144`, `1048576`) were tested and dropped (`65536` kept as the best balance).
- **`benchmarks/text/matching.ery`**: `scan()` searches buffers directly with `text::find_bytes` and looks up line endings only on matches (`84.23 ms` -> `43.58 ms` on 100 MB, identical count to `grep -c error`).
- **`x64_pair` 64-byte unroll tested and reverted**: measured slower than the 16-byte loop on both frequent hits (`45.39 ms` -> `46.02 ms`) and rare hits (`36.24 ms` -> `38.58 ms`), so `native/x64/bulk.c`, `check/bulk.c` and `native/x64/x64.h` stay unchanged.
- **`tests/conformance/wide.c` and `tests/defects_loops.cmake`**: added `chain_or`, `branch3_or`, `cond3_or`, `rev_sub`, `rev_sub_all`, `stateful()` (all four `(mode, invert)` direct combinations, two non-direct extra-sum cases and parity-toggle negative) and `state_grafts()` (missing carry update, carry updated before a sum uses it, and mismatched `prev == 0` sum table). Each stateful loop is compared with an account in C, by the interpreter and by the native code, also for words that begin at the first byte of each vector. Updated 14 `wide.c` defect anchors in `tests/defects_loops.cmake` so every anchor stays unique and added six planted defects for `check/wide.c` stateful checks (the update of the carry, its order, `lane1`, a constant that changes, and the two jumps over the rounds). The new cases had made the share of harmless changes that `wide` allows too wide to notice three older defects, in the jumps over the rounds and in a constant that changes. `rounds()` now forges each of these for both kinds of loop, and the share is one in 250.

Files above 700 lines that this change touches: `CMakeLists.txt` and `tests/defects.cmake` are unchanged since `1441031`. `compiler/backend/native/x64/wide.c` (959 lines) and `compiler/backend/check/wide.c` (971 lines) each stay under 1,000 lines and hold one responsibility (lowering and independently checking wide loops over bytes, with or without one `bool` state slot); keeping them together avoids changing `tooling/sources.txt` and `ery-build` before macOS target validation. `tests/conformance/wide.c` (968 lines) holds the wide-loop conformance, differential and forgery tests.

Follow-up patches on top of `b49519d` (PR #14):

- **`compiler/backend/native/x64/wide.c` (`bytes` regression fix)**: in `apply()`, restored the 2-instruction additive fast path (`pand`, `paddb`/`psubb`, reusing `-is` when already loaded) for disjoint `PIECE_ADD` ranges when `r->itself == true`, instead of clearing `X_RESULT` (3 instructions) and recomputing `byte_plus` + mask + add (4 instructions). This cuts the `bytes` vector loop from 34 instructions back to 24 instructions per 16 bytes and eliminates the +33% regression (`13.77 ms` -> `10.71 ms`, matching `1441031` on `Ubuntu 24 x86_64`, 7 alternating rounds, identical output `900005813`).
- **`compiler/backend/native/x64/wide_two.c` and `compiler/backend/check/wide_two.c` (two-slice wide byte loops)**: added independent lowering and witness checking for loops that read `src[i]`, unconditionally write `dst[i]` on every byte value, and optionally add `0..255` to up to four `u64` sums, with condition `i < len(src)` or `i < len(dst)`. `Widened` in `compiler/backend/check/check.h` gained `dst_base` and `dst_length` (`0, 0` for single-slice loops). The prologue checks all lengths, counter and sums below `2^55`, `dst < src || dst - src >= 16` (so every 16-byte chunk matches forward byte-by-byte execution; equal addresses stay with the scalar loop, since a turn that writes before it reads would see its own byte), and `i + 16` within both lengths (stopping at the shorter length so the scalar loop hits any trap at its exact index and span). Registered in `tooling/sources.txt`, `native/x64/build.h`, `check/witness.h`, `docs/architecture.md`, `docs/adr/037-loops-over-bytes.md` and `docs/internals/native.md`. On `Ubuntu 24 x86_64` (100 MB equivalent, 7 alternating rounds): pure copy `dst[i] = src[i]` `34.82 ms` -> `5.94 ms`, `wrapping_add` copy `40.42 ms` -> `5.98 ms`, and case-toggle copy with sum `194.85 ms` -> `11.54 ms` (16.9x faster, exact outputs).
- **`compiler/std/text.ery` (`find_bytes`)**: for `len(needle) >= 3`, prefers the first non-zero non-space repeated adjacent pair as the initial `bulk_pair` anchor, checks `haystack[start]` and `haystack[start + nlen - 1]` inline before calling `starts_with`, and rotates the adjacent pair offset on false positives. On `Ubuntu 24 x86_64` (100 MB log input, 5 rounds of `bench_text`), `matching` drops from `59.3 ms` to `33.3 ms` (min `31.7 ms`, identical output `246901`). On ARM64 its `needle[k + 1]` in a loop was refused by the witness, as `a[i + 1]` of a slice was before this change: `compiler/backend/native/arm64/encode.c` added the distance to the base. It now adds a whole number of elements to the index, which is how the witness writes that address, with as many instructions. `tests/conformance/arm64.c` covers each width, below and above the counter, and the trap.
- **`compiler/backend/native/x64/bulk.c`, `compiler/backend/check/bulk.c`, `compiler/backend/native/x64/x64.h`, and `examples/ewc/tally.ery` (`x64_find` hit path and `ewc -L`)**: `x64_find` (244 -> 294 bytes) preserves `xmm0`, `xmm2`, `xmm3`, `xmm4` match masks across the 64-byte loop so hits extract bitmasks directly with `pmovmskb` instead of reloading and recomparing up to four 16-byte chunks. `continuations()` in `examples/ewc/tally.ery` checks `bytes[i] >= 128u8` (single upper-range comparison, exact for pure ASCII and falling back to `characters()` for any non-ASCII chunk). On `Ubuntu 24 x86_64`, `x64_find` line-scan microbenchmark drops from `38.8 ms` to `36.5 ms` and `ewc -L` (6 alternating rounds, 100 MB) drops from `56.8 ms` to `52.7 ms`, matching `wc` on all 20 ASCII/UTF-8 edge checks.
- **Investigated and left unchanged (`sha256`, `scan`, `mix`)**: on `Ubuntu 24 x86_64` (100 MB), `digest` (`tooling/erydan/sha256.ery`) measures `421.4 ms` median, already faster than scalar `clang -O2` (`477.05 ms`) and within 2.3% of scalar `gcc -O2` (`412.53 ms`); the gap to hardware SHA-NI tools (`sha256sum` `84.56 ms`) comes from staying on baseline x86-64 + SSE2 without `CPUID` or SHA-NI ([native contract](docs/internals/native.md#read-only-bulk-byte-operations)). Removing the spilled `both`/`other` slots in `sha256.ery` measured unchanged (`~440 ms`). `scan` and `mix` already emit tight reciprocal-multiply loops with no unnecessary bounds checks.
- **`tests/conformance/wide_two.c`, `CMakeLists.txt`, and `tests/defects_loops.cmake`**: added differential tests (pure copy with `len(src)` and `len(dst)`, case toggle + sum, `wrapping_add` + `k - c` + 2 sums, `2^55` boundary, conditional-write negative, unequal lengths, trap code/span on short `src` and short `dst`, `find_bytes` edge cases), direct runtime overlap tests across offsets `-32..+32`, a store before the read at equal addresses, seven witness forgery checks (`cmp 16 -> 15`, `jb -> ja`, `jb -> jbe`, and each of the four ways out of the code with a wrong target) and five grafts, which put the right code of one loop before a loop that does something else and require the reason of the refusal. The grafts share `tests/conformance/graft.h` with `wide`. Seven planted defects for `check/wide_two.c` are in `tests/defects_loops.cmake`, and `wide_two` notices each of them.

Costs of the compiler for PR #14 against `b49519d` on `Ubuntu 24 x86_64`, as medians of 301 emissions in three runs. Plain copy: code `73` -> `175` bytes, emission with its witness about `25` -> `68 us`. Case toggle with a sum: `268` -> `537` bytes, about `43` -> `185 us`. A program with `find_bytes`: `5051` -> `5679` bytes, about `620` -> `895 us`. Peak memory is about 3 MiB in each case, without a clear increase. The two new files take about `1.1 s` to compile. The cost of the witness alone was not measured, nor was the build as a whole.

Files above 700 lines touched or added: `compiler/backend/native/x64/wide.c` (979), `compiler/backend/check/wide.c` (976), `compiler/backend/native/x64/wide_two.c` (718, single responsibility: two-slice wide loop lowering), `CMakeLists.txt` (961). `compiler/backend/check/wide_two.c` is 624 lines.

Left to do:

- **Wide loops**: loops whose state depends on the previous state, loops with more than one bit of state, early exits, elements of more than a byte, and functions that fail to get registers for the slices, counter, state and sums. ARM64 has none.
- **`ewc`**: `-L` calls `text::find_byte` per line on ASCII chunks and `characters()` per line on chunks with non-ASCII bytes. A named file may have at most 1,048,576 bytes, the limit of `std::fs`, and has to be in the working directory. The input may have any length.
- **Still ahead on `Ubuntu 24 x86_64` / external comparisons**: `SHA-256` (`tooling/erydan/sha256.ery`) remains pure scalar Erydan (baseline x86-64 + SSE2 without `CPUID` or SHA-NI); `x64_pair` stays at 16 bytes per iteration; `mix` remains scalar with checked arithmetic.
- **Checked for PR #14 in `exhaustive.yml` only**: planted defects, campaigns, and the suites with sanitizers on `macOS 26 arm64` and `macOS 26 x86_64`. All passed. The benchmarks were not repeated after the corrections of the review, which change one instruction outside the loop on x86-64, nor run on ARM64.

| Check of PR #14 | Host | Result |
| --- | --- | --- |
| Direct C17 build (`stage` + native-parts `erydan`, `-Wall -Wextra -Wpedantic -Werror -Wconversion -Wshadow`) | `Ubuntu 24 x86_64` | passed |
| `wide`, `wide_two`, `bulk_read`, `lasting`, `forged` (Release and ASan+UBSan) | `Ubuntu 24 x86_64` | passed |
| `bench_text` (`1441031` vs `b49519d` vs PR #14), 100 MB kernel alternating runs, `ewc` 20-case differential vs `wc` | `Ubuntu 24 x86_64` | passed |
| Cross-emission and witness check (not target execution) of `copy_xform_100m`, `copy_100m`, `bytes`, `words`, `matching` | `Ubuntu 24 x86_64` -> `x86_64-linux`, `x86_64-macos`, `aarch64-macos` | passed, before the correction of ARM64 (`repeated=1` on `aarch64-macos` `matching` then) |
| Single-line anchor uniqueness check of `tests/defects_loops.cmake` | `Ubuntu 24 x86_64` | passed |
| After the corrections of the review and of ARM64: `local` gates, Release, and every suite with ASan and UBSan | `Ubuntu 24 x86_64` | 98 and 147 suites passed |
| The seven planted defects of `check/wide_two.c` against `wide_two` | `Ubuntu 24 x86_64` | each noticed there |
| The same files built with Clang too, as macOS asks for (no enumerator beyond `int` in C17) | `Ubuntu 24 x86_64` | built; `wide`, `wide_two`, `arm64`, `lasting`, `forged`, `bulk_read` and `ewc` passed |

| Check of this change | Host | Result |
| --- | --- | --- |
| `local` gates, Release (`1441031`) | `Ubuntu 24 x86_64` | 97 suites passed |
| 42 suites of native code, the witness, memory and libraries, ASan and UBSan, before the correction below (`1441031`) | `Ubuntu 24 x86_64` | passed |
| `wide`, `lasting`, `forged`, `facts`, `reciprocal`, `native_code`, `ewc`, `installer`, `update` and the three of `witness` after all corrections, ASan and UBSan (`1441031`) | `Ubuntu 24 x86_64` | passed |
| 50 planted defects of tests/defects_loops.cmake, each against `lasting`, `wide`, `forged` and `reciprocal`, or `ewc` (`1441031`) | `Ubuntu 24 x86_64` | 48 noticed there. Two more, for what follows, were noticed there too. The other two, in the generator, stop the build of the parts in Erydan with E505, and `netx_engines` noticed them in tests/defects.cmake |
| First follow-up patch (`aa507cb`, PR #13 CI `ci.yml`) | `Ubuntu 24 x86_64` | passed (sanitizers, full) |
| Follow-up patch (stateful wide loops): direct C17 build (`stage` + `erydan` with `-Wall -Wextra -Wpedantic -Werror -Wconversion -Wshadow`), `wide_test` (Release and ASan+UBSan, with `state_grafts()`), `lasting_test`, `forged_test`, `bulk_read_test`, `words.ery` edge cases (`0..65537`), `ewc` and `matching` differential checks, 54 unique anchors in `tests/defects_loops.cmake`, and both new stateful planted defects | `Ubuntu 24 x86_64` | passed (`CMake 4.5+` gates and `tooling/public.cmake` could not run: host lacks `CMake 4.5+`) |
| Order of the carry in stateful loops: `local` gates, Release, and `wide`, `lasting`, `forged` and `bulk_read` with ASan and UBSan | `Ubuntu 24 x86_64` | 97 suites passed, and the four with sanitizers |
| Cross-emission and witness check (not target execution) of `examples/ewc`, `tooling/erydan/digest`, `matching`, `words`, `counting`, `bytes`, `stencil`, `mix` and inverted-state repro | `Ubuntu 24 x86_64` -> `x86_64-macos`, `aarch64-macos` | 18 of 18 valid Mach-O objects passed the witness (`examples/ewc` `wide=2`, `words` `wide=1`, `bytes` `wide=1`, `state4` `wide=1` on `x86_64-macos`) |

The first witness of stateful loops had one name for the state before a round and the one after it, so it accepted code that updated `xmm12` before a sum used it. The generator never made such code. The two are now apart.

The first version of wide loops lost a trap: a turn that added to a variable that it did not change, as `let x = d + 1`, was taken without a look at how large that variable is, and generator and witness agreed on it. Both now refuse such a loop, each by its own account, and `wide` has it at the largest value. Two claims that the witness refused made whole functions again with every check: a number known before the loop that is no CONSTANT, and one element in two registers. Neither is claimed any more, and `wide` and `lasting` require that no function is made again.

Not run locally for the follow-up patch: the full `tests/defects.cmake` campaign, target execution on macOS (`x86_64-macos` and `aarch64-macos` were cross-emitted and witness-checked only), and the jobs that `tooling/affected.cmake` names (planted defects, campaigns and sanitizers on macOS). They have to pass on the last commit before a merge.

## `Expect: 100-continue` and the first steps of Stage 2

**Servers of `use web` answer `Expect: 100-continue`** ([contract](docs/language/web.md#the-server)). A client that waited for it sent its body only after its own time. On `macOS 26 x86_64`, native code, one `curl` with a body of 4,000 bytes and that field, three times each: 1.00 s before and 0.4 ms now. 4,000 requests without it on one connection took 0.59 s (median of five alternating rounds) and the same 0.05 s of processor time on both sides.

**The multipliers that divide by a constant are in Erydan**, tooling/erydan/multiplier.ery, in the driver ([ADR 031](docs/adr/031-erydan-in-erydan.md)). A program with 800 such divisions is the same bytes as before and takes the same time to build, 0.33 s. **`self_made` shows that the parts are a fixed point**: `stage` and the same program with the parts in it make the same bytes of every part, for the three native targets and as C. The steps that remain are in [ADR 035](docs/adr/035-build-engine.md#the-way-to-stage-2). Stage 2 itself is not reached.

**So is the scan that gives registers to values**, tooling/erydan/registers.ery behind native/scan_part.c. native/allocate.c keeps what each value would like, the order of the values and the frame. native/scan.c is the reference in C. For 106 builds of programs and libraries of this repository for the three native targets the bytes are those of the driver before it, and the 50 that one refuses the other refuses. A program of 1,500 functions took 0.081 s to build and 0.080 s before (medians of nine alternating rounds, `macOS 26 x86_64`), which is no difference that this measurement can show.

`serve_watch` failed on a499a7a. Its case for a parked client asked for two buffer pairs of 160,000 bytes a side, and with the parser state that the pool counts since then only one fits. It asks for 159,000 now and still requires exactly two.

compiler/std/serve.ery has over 700 lines and one responsibility, the connections of a server. The functions behind `stream` are the part to move out before it reaches 1,000. CMakeLists.txt is at 984 and tests/defects.cmake at 999: the next suite or defect needs a file of its own.

| Check | Host | Result |
| --- | --- | --- |
| `local` gates, 101 suites, with `Expect` and the multipliers and before the scan | `macOS 26 x86_64` | passed |
| `local` gates, 102 suites, with the scan, before it met the Ed25519 change (b1b1c58) | `macOS 26 x86_64` | passed |
| 17 planted defects of these changes, by hand, each against the suite that is for it | `macOS 26 x86_64` | noticed |

Not run: sanitizers, anything on Linux or arm64, the way by C of the driver (`-DERYDAN_C_PARTS=ON`), `bootstrap`, and what `tooling/affected.cmake` names. They have to pass on the last commit before a merge.

## Small buffers and what is left in C

`new` in the runtimes of x86-64 clears a block of up to 512 bytes by a loop, and its request stays in registers where nothing is mapped. The size of every runtime and the place of every routine are what they were, and the digests in check/runtimes.c are new, for Linux and macOS. The bytes stand once, in native/x64/buffers.h, where memory.c and host.c each had a copy. Measurements are in [benchmarks/results.md](benchmarks/results.md#small-buffers-on-linux). `runtime` follows the new bytes and changes each of their bits. What it does not notice is in tests/conformance/excused.c with a reason.

SHA-512 and BLAKE2b of the driver are in Erydan ([ADR 031](docs/adr/031-erydan-in-erydan.md)). On `Ubuntu 24 x86_64` SHA-512 took 176 MB/s and the C before it 114, BLAKE2b 152 and the C 339. Only `ery update` uses them.

Left to do:

- **ARM64 has another runtime**, whose `new` did not change.
- **Loops that stay slower than optimized C**: see [loops over bytes](#loops-over-bytes-and-ewc).
- **Ed25519**: `tooling/erydan/ed25519_core.ery` verifies signatures with SHA-512 from `sha512.ery`; `ed25519.ery` exports it and `driver/ed25519.c` is the adapter. `minisign` compares the Erydan verifier with the C test reference and checks the RFC vectors and message-size boundary. `ed25519_engines` compares interpreter and native results for invalid scalar and point encodings. Next are the parts of the native backend that `stage` links and that so stay twice, in the order of [the way to Stage 2](docs/adr/035-build-engine.md#the-way-to-stage-2). The frontend, validator and witness still need Stage 2 of [ADR 035](docs/adr/035-build-engine.md).

On `macOS 26 x86_64` in Release, `minisign` passed with both the verified native part and `-DERYDAN_C_PARTS=ON`, in 6.4 s and 5.4 s. `ed25519_engines` and `format` passed in 0.5 s each; `built_parts` passed in 3.5 s. These are suite runtimes, not an Ed25519 throughput comparison. The local gates, sanitizers and checks selected by `tooling/affected.cmake` have not run for this change.

| Check of this change | Host | Result |
| --- | --- | --- |
| `local` gates, Release | `Ubuntu 24 x86_64` | 94 suites passed |
| 48 suites of the runtimes, the witness, memory, objects, libraries and `ery update`, ASan and UBSan | `Ubuntu 24 x86_64` | 47 passed. `minisign` passes by itself in 66 s and has a limit of 60 s. The revision before takes as long there |
| `minisign` with the parts made by way of C | `Ubuntu 24 x86_64` | passed |
| planted defects of check/runtimes.c | `Ubuntu 24 x86_64` | 21 planted, all noticed |

Not run: anything on macOS, whose x86-64 runtimes changed too and are known by new digests, and the other suites with sanitizers. `tooling/affected.cmake` names the planted defects, the campaigns and the sanitizers on macOS. They have to pass on the last commit before a merge.

## First install and command-line welcome

The bootstrap shows the target, download, checks and next commands. A terminal run of `tooling/get.sh --verify-only --require-minisign` on `macOS 26 x86_64` reached 100% for the published v0.0.1 archive and checked its index signature, archive digest and 49 files. The welcome screen is in the compiler source. It will reach users in a new release archive.

All 93 suites of the local Release profile passed on `macOS 26 x86_64` for the host target. `tooling/affected.cmake` selects no extra jobs for the bootstrap and documentation changes. For the earlier revision containing the driver change, it selects the macOS and Linux arm64 sanitizer jobs among the checks for that revision. Those runs were not started here.

## Build engine

On macOS `ery-build` builds `erydan`, `libery_netx.a` and itself without CMake or make, and tooling/bootstrap.sh makes it from the C compiler alone ([ADR 035](docs/adr/035-build-engine.md)). The Mach-O object writer is in Erydan in the driver. This is Stage 1 of the ADR. Stage 2 is not reached and needs a compiler in Erydan.

On `macOS 26 x86_64`, one compilation at a time, the product of `--target erydan`. The engine also makes `libery_netx.a` and itself:

| Build | CMake, Unix Makefiles | ery-build |
| --- | --- | --- |
| from nothing, wall / CPU | 79 s / 78 s, after 5 s of configuring | 36 s / 35 s |
| without changes, wall / CPU | 5.04 to 5.07 s / 5.0 s | 0.09 to 0.10 s / 0.09 s |
| one empty line added to driver/human.c, wall / CPU | 6.2 s / 6.2 s | 0.57 s / 0.53 s, 5 processes |
| without changes, processes started | at least 21 by make | 0, also with `fork` denied by the kernel |
| largest resident set, without changes | 13.8 MB | 5.6 MB |
| output directory | 10.7 MB, BUILD_TESTING off | 5.4 MB |

The first build with tooling/bootstrap.sh took 77 s, since it compiles the compiler once for itself and again in the engine. Bytes written were not measured. That a build without changes writes no file was checked by times and contents.

Left to do:

- The engine runs one action at a time and knows no Linux on ARM64. `macOS 15` has not run it. `macOS 26 arm64` and `Ubuntu 24 x86_64` have since, see [Linux on x86-64](#linux-on-x86-64).
- On `macOS 26 x86_64` the two builds gave the same bytes for the generated parts, the objects of C and the members of `libery_netx.a`, the same imports and symbols for the driver, and the same output for all example programs. The drivers differ by the order of their objects, and so by a few bytes of padding.
- The `erydan` of the engine passed the protocol suite (tests/differential/cli.cmake) and builds native programs. The other suites run against the one that CMake builds.
- The `local` gates passed all 91 suites in Release on `macOS 26 x86_64`, with one job and one suite at a time, and `bootstrap`, which is not one of them, passed on its own. tooling/affected.cmake names six jobs of exhaustive.yml: planted defects, campaigns, and planted defects and sanitizers on both macOS architectures. None of them ran for that revision.
- tooling/build, macho_part.c, `plan` and `builder` passed a focused ASan and UBSan build on `macOS 26 x86_64`, without leak detection. The job of a pull request runs the engine on Linux alone, so tooling/affected.cmake names `sanitizers-macos` for it.
- ARM64 instruction forms are still C.

## Servers of `use web`

The server keeps an HTTP parser checkpoint in each active buffer pair and invalidates it before dispatch, so a partial header resumes at its cursor and a completed header stays available while a buffered body arrives. The checkpoint costs 168 bytes per pair. The size of the pool counts it since a server of 1,000 connections with buffers of 1,024 bytes left a handler 9,807 elements less than before, and one that made 70,000 ended the server with E405 (`serve_burst`). On `macOS 26 x86_64`, all 99 Release suites of the local profile passed, including `http`, `serve_burst` and `stream_web`. Removing the checkpoint reset made `serve_burst` receive 404 for a pipelined request whose expected status was 200. The affected defect campaign remains for CI. The [fragmented-header comparison](#fragmented-http-headers-on-macos) measured a 27% reduction in median CPU per request on `macOS 26 x86_64`, with overlapping whole-header CPU and peak RSS ranges.

Found by reading the code of the server and by programs that use it, each with a reproducer that fails before:

| Defect | Test |
| --- | --- |
| **A body longer than the buffer for a route that is not there, or that a guard refuses, ended the server with E401.** Anybody who can reach a server can do this. It was tried on v0.0.1 too, which ends | `serve_burst` |
| the same body in chunks was read as the next request | `serve_burst` |
| a request behind the body of a streaming one was lost, with the connection left open | `serve_burst` |
| a full server used a whole processor while another client waited | `serve_burst` |
| clients were cut off after a handler that took longer than the timeout | `serve_burst` |
| the mistake of one client with TLS could close the connection of another, by the queue of errors of OpenSSL | `serve_tls` |
| bytes that TLS had already taken from the system waited until the timeout | `serve_tls` |
| on Linux a wait said that a socket at its limit was writable, and the write said `Again`, without end: `netx_engines` failed by it on `Ubuntu 24 x86_64` | `netx`, `netx_engines` |
| `bytes[i]` of a variable named `bytes` was read as a literal | `edition` |

The defects 798 to 807 of tests/defects_netx.cmake break the rules for the server, TLS and the limit. Planted on `Ubuntu 24 x86_64`, each was noticed, one of them only after `serve_burst` was made stricter, and so was **763**, the one that run 52900508422 did not notice ([below](#the-checks-of-the-change-before-8)).

| Check of this change | Host | Result |
| --- | --- | --- |
| every suite, ASan and UBSan, as in ci.yml | `Ubuntu 24 x86_64` | 136 of 137 passed. `infer` failed, since the new load generator was among the Classic examples. It was moved, and `infer`, `edition`, `format`, `serve_burst` and `shortener` passed again |
| `local` gates, Release | `Ubuntu 24 x86_64` | 94 suites passed |

What `tooling/affected.cmake` names has to pass on the last commit before a merge, and the pull request names the run.

### Fragmented HTTP headers on macOS

Host and target: `macOS 26 x86_64`, Release compiler, `--host --app --allow-net`. The two builds use the same worktree based on `a371d6b`, with the event-wait failure handling present on both sides. The baseline uses that revision's server parser path and the other build saves parser state across reads. One worker and one persistent loopback connection serve `GET /health` with an 8,192-byte header and a two-byte body. The client checks status, length and body on every response, and compares every response with the first one in its run.

There are seven alternating rounds. Whole headers are offered in one write, 10,000 measured requests per round after 100 warm-up requests. Split headers are offered in 32 writes of 256 bytes with a requested pause of 250 µs between writes, 240 measured requests after 12 warm-up requests. Write boundaries describe the client workload. TCP determines the read boundaries. Throughput and p99 exclude warm-up. CPU is user plus system time of the server process, including startup and teardown, divided by all requests. RSS is the server process peak. Each result is a median with its range in brackets.

| Writes per header | Server | Req/s | CPU, µs/request | p99, µs | Peak RSS, KiB |
| --- | --- | ---: | ---: | ---: | ---: |
| 32 | Reparse | 92.52 [91.71–93.72] | 951.04 [915.71–972.98] | 12,292 [11,267–13,287] | 9,328 [9,328–9,372] |
| 32 | Resume | 92.19 [92.04–96.76] | 691.65 [575.92–706.69] | 11,489 [11,100–13,391] | 9,332 [9,332–9,400] |
| 1 | Reparse | 21,563 [21,241–21,851] | 35.81 [34.98–36.22] | 86 [66–88] | 9,328 [9,328–9,444] |
| 1 | Resume | 21,671 [21,420–21,933] | 35.60 [35.10–36.02] | 85 [84–87] | 9,332 [9,332–9,404] |

CPU per split request fell by 27% by the median, with separated ranges. The client pacing controls the split request rate. The ranges for whole-header CPU, p99, throughput and peak RSS overlap. These short runs cover one host and workload.

### Runs of the checks by change (#9)

| Run of exhaustive.yml | Commit | Result |
| --- | --- | --- |
| 52958691240 | ed780c6 | **failed** on macOS: `serve_tls` on arm64 and x86_64, `watch` on x86_64 |
| 52963827606 | 0bc7e73 | passed: 134 suites on `macOS 26 arm64`, 135 on `macOS 26 x86_64`, 26 planted defects, campaigns, mutation |
| 52975454321, first attempt | 5d9437a | **failed** on `macOS 26 x86_64`: 129 of 135 suites, [see below](#time-limits-on-macos-26-x86_64). The rest passed: 134 suites on `macOS 26 arm64`, 30 planted defects, campaigns, mutation |
| 52975454321, second attempt | 5d9437a | passed: 135 suites on `macOS 26 x86_64`, though `memory_native` took 167.72 s of 170 s, `typed_native` 148.32 s, `compose_random` 144.86 s, `native` 133.85 s, `watch` 129.53 s and `typed_random` 128.57 s |

The job of the pull request, every suite with ASan and UBSan on `Ubuntu 24 x86_64`, passed on 0bc7e73, 5d9437a and 44cdf0b (run 52983581611, 137 suites). Of the four CodeRabbit comments on `compiler/std/serve.ery` on 0bc7e73, 5d9437a fixed three (restoring the read watch after `stream_done`, handling a failed flush in `stream_make`, and reserving heap capacity in `buffers_of`/`stream_make`), and the fourth (`excuse` extending newly reset streaming deadlines) was left as non-blocking and has been corrected since.

What failed and is corrected:

- **`serve_tls`, a limit of the test.** TLS of macOS waited for the rest of what a client without TLS had sent, and the idle connection of the test was over by then. The test ends its side now. A client that stops in the middle of a record shows the same on Linux.
- **`watch`, a limit of the test.** Its first case starts 150 processes, which took nearly all of the 20 s for a case. The limit is 50 s, and a wake that is lost still fails.
- **Three defects that 0bc7e73 had and v0.0.1 has not**, found by the review of the pull request while every check was green. `serve_burst` has them since 5d9437a, and the planted defects 808 to 811 stand for them. A body that was there whole could take the last memory of a server with large limits (E405). A response that could not be sent in time was followed by another one on the same connection. A connection whose responses had waited used a processor while it was idle.

### Time limits on `macOS 26 x86_64`

**Corrected** on the follow-up branch without reducing program counts or checks:

- **`native` split** into `native` (handwritten, traps, non-termination), `native_random` (generated cases 0..19) and `native_random_1` (20..39), `TIMEOUT 200`. `native_random` and `native_random_1` were added to tests/harness.cmake.
- **`memory_native` split** into `memory_native` (handwritten, traps, non-termination), `memory_random` (2,000 generated, 12 native) and `memory_random_1` (2,000 generated, 12 native), `TIMEOUT 200`, and `memory_random` / `memory_random_1` were added to tests/defects.cmake.
- **`compose_random` and `compose_random_1` balanced** to 12 native cases each (from 24 / 0) across the 10,000 generated programs, `TIMEOUT 270`.
- **`typed_native` split** into `typed_native` (examples and sweeps) and `typed_native_1` (traps, legacy numbers and allocation failures), and **`typed_random` split** into `typed_random` (5,000 generated, 12 native) and `typed_random_1` (5,000 generated, 12 native) with a 180 s generator limit in tests/differential/typed.cmake; `TIMEOUT 240` for all typed differential suites.
- **`driver`:** `TOOL_DEADLINE_MS=2500` and `TIMEOUT 120` in CMakeLists.txt, with `stray` child pause raised to 6,000 ms (`< 2.5` check), `hang` child pause raised to 4,000 ms, `hang` lower bound `>= 2.25`, and `survived` wait raised to 4,500 ms in tests/conformance/driver.c. Planting the defect that removes `kill(-child, SIGKILL)` in driver/posix.c was noticed by `driver` (`failed line 362: access("survived", F_OK) != 0`).
- **Sanitizer margins:** under `SANITIZE`, `edition` and `edition_web` have `TIMEOUT 300`, `watch` `TIMEOUT 420`, `direct` and `protocol` `TIMEOUT 240`, and `streams_programs`, `access_programs`, `streams_random` and `update` `TIMEOUT 180`.
- `scalar_native_*` and `campaign_*` moved to tests/campaigns.cmake so CMakeLists.txt stays under 1,000 lines (944 lines).

On `Ubuntu 24 x86_64`, Release, 93 of 94 suites of the `local` gates passed (`netx_engines` exited 41 because the container hard file-descriptor limit is 4,096) and all 17 modified/split differential, `driver`, `edition_web` and `affected` suites passed; `watch` failed on this container kernel because `wait4` reports `ru_maxrss == 0` for an immediately exiting child (`plain, in time: used.ru_maxrss > 0`), while passing on CI `Ubuntu 24 x86_64` and `macOS 26`. `tooling/affected.cmake` selects no extra checks.

`exhaustive.yml` (`sanitizers-macos`, run 52987530722, commit `0113db9`): passed on the first attempt on both runners — `macOS 26 x86_64` (141 of 141 suites, 1753.34 s) and `macOS 26 arm64` (140 of 140 suites, 919.21 s). Key timings on `macOS 26 x86_64` with sanitizers: `watch` 131.14 s / 420 s, `direct` 111.51 s / 240 s, `compose_random` 105.42 s / 270 s, `compose_random_1` 101.25 s / 270 s, `typed_programs` 85.48 s / 240 s, `update` 81.60 s / 180 s, `protocol` 80.45 s / 240 s, `typed_native_1` 79.44 s / 240 s, `edition_web` 75.17 s / 300 s, `typed_random_1` 70.63 s / 240 s, `typed_native` 70.51 s / 240 s, `streams_programs` 70.65 s / 180 s, `typed_random` 68.25 s / 240 s, `streams_random` 67.74 s / 180 s, `access_programs` 58.76 s / 180 s, `native_random` 55.08 s / 200 s, `native_random_1` 53.92 s / 200 s, `memory_random` 50.12 s / 200 s, `memory_native` 48.59 s / 200 s, `memory_random_1` 48.29 s / 200 s, `native` 45.16 s / 200 s and `driver` 17.10 s / 120 s.

A failed event wait now closes the worker's sockets and returns status 3. An empty event buffer reproduced the old loop in `serve_burst` and is checked in the interpreter and the built server. All 99 Release suites of the local profile passed on `macOS 26 x86_64` with the event-wait fix. `tooling/affected.cmake` selects the defect campaign for CI.

### A change of interest that the system refuses

compiler/std/serve.ery stored the mask that it asked for also when `netx::watch` failed. It stores one now only after `Ok`. `Failed` does not say what the system has: on macOS a change from reading to writing is two changes in one `kevent`, and the first can have been made while the runtime keeps the old mask. So a connection is closed and not asked for again. The listener only goes between reading and nothing, which is one step, so there a refusal leaves it as it was.

| What is refused | Before, reproduced | Now |
| --- | --- | --- |
| a client, for writing or for reading after a handler with a stream | open and not heard of until the timeout | closed at once |
| a client, for reading after its response | 8,161 waits without a pause, until the fuel of the interpreter ended | closed at once |
| a client that waits for a buffer, when it is parked or taken up again | open, with a mask that the system does not have | closed at once |
| the listener, to rest while every place is taken | 27,743 waits without a pause, until the fuel ended | the worker closes everything and returns 3 |
| the listener, to be watched again | never accepted again | tried again by `sweep`, at most once in 250 ms, and given up with status 3 after ten refusals |
| the listener, to rest while the server ends | 21,462 waits without a pause, until the fuel ended | closed, and what was begun is answered |

`serve_watch` is the suite, in the interpreter, as C and as native code. A refusal by the system itself was not provoked: the test refuses in its place, before the system hears of it or, for one case on macOS, after the first of the two changes. A refusal during a TLS handshake and while a closing connection lingers takes the same path as the others and has no case of its own. **The cost of the path without a refusal was not measured.** The suite shows that it makes no more calls of `netx::watch` than it needs: none for 20 requests on one connection, and one for each mask after a write that had to wait.

| Check of this change | Host and target | Result |
| --- | --- | --- |
| `local` gates, Release, one suite at a time, with `serve_watch` | `macOS 26 x86_64` | 100 suites passed |
| Ten new planted defects of compiler/std/serve.ery against `serve_watch`, and the two whose text changed | `macOS 26 x86_64` | each noticed, the one of the event wait by `serve_burst` |

Not run: sanitizers, anything on Linux or arm64, and the planted defects that `tooling/affected.cmake` selects for CI. They have to pass on the last commit before a merge.

### Left to do in the server

- **A refused change inside a wait for one socket, for a read.** For writes this is corrected: a part that could not be sent ends the connection. The record of it: `recv_until` and `send_all_until` change the mask themselves. If that is refused halfway on macOS, the runtime still has the old mask, so the `watch` after a streaming handler finds nothing to do and is `Ok`. Reproduced by hand with the host of tests/conformance/serve_watch.c: the head of the response was lost, the rest was sent, and the connection was closed only at its timeout (10.05 s with one of 10 s), without use of the processor. It is so for every write of a handler that fails, also one that expired: nothing tells `stream_done`, which keeps the connection. A correction belongs there or in both runtimes, not in the callers of `netx::watch`.
- **A body that fits the buffer is asked for before its route is looked up**, so one for a route that is not there is sent in vain. Only longer ones are refused first.
- examples/edition/shortener.ery shows a link to others while it is written, and keeps an empty one if the disk is full.
- **tests/harness.cmake takes `serve_tls` for granted** where /usr/bin has `openssl` and `curl`. CMakeLists.txt makes that suite on Linux only if it finds the development files of OpenSSL too, so without them tests/defects.cmake ends before it plants anything.
- **HTTPS on Linux needs the C backend** and OpenSSL. Native code there has no TLS.

### Runners of macOS

All jobs on macOS now ask for `macOS 26`, on arm64 and x86_64: ci.yml, exhaustive.yml, arm-lab.yml and release-package.yml. `sanitizers-macos-26`, which stood in for `macOS 15`, is gone. No change selects `sanitizers-linux-arm64` any more, and it still runs by name. The reduced job for Linux arm64 of a release stays. The records below name the systems that their runs had. Of these jobs only exhaustive.yml has run since, and the archives that release-package.yml makes there have not been tried on an earlier macOS. The driver has no deployment target of its own and takes that of its runner: reading `LC_BUILD_VERSION` (`minos`) from the published v0.0.1 archives confirms `erydan` has `15.0.0` (macOS 15) and `libery_netx.a` `13.0.0` (macOS 13) in both `x86_64-macos` and `aarch64-macos` (which tooling/sources.txt states, as driver/posix.c does for programs). The next one is expected to have macOS 26, which was not read from a file because no v0.0.2 archive has been built on `macOS 26`.

## Waits for one socket

`recv_until` and the others like it asked the queue of all sockets for one of them. So they never expired while another socket stayed ready, used a whole processor meanwhile, ended when another socket was cancelled, and took SIGTERM away from the program, which went on running. Both runtimes did the same, and on macOS nothing remembered a signal once its event was taken.

`wait_one` of compiler/std/netx.ery now asks `NETX_CTL` 23, which polls that socket alone and looks at what is there to be told without taking it. It is in runtime/netx/netx_one.c and in backend/c/netx.c. On macOS a handler keeps the signal as on Linux. EryIR, the witness and the public functions are unchanged. It is C because the runtime of sockets is, and the library cannot do it alone: it does not know which sockets are watched, whose `cancel` an event is about, or how to give an event back.

On `macOS 26 x86_64`, native code, a server with a timeout of 1 s, an upload that stops and a second client 0.2 s later:

| | v0.0.1 behaviour | Now |
| --- | --- | --- |
| the upload | no answer while the second client waited | 408 at the timeout |
| the second client | none in 5 s | 200 after 0.69 s |
| processor time while they waited | 5.05 s of 5 s | under 0.01 s of 0.69 s |
| SIGTERM during the upload | still running after 3.5 s | the upload is answered and the server ends with status 0 |

The regressions are tests/differential/netx_until.ery (in `netx_engines`: interpreter, C and native code) and `stream_web` (native code, and on macOS also C). They fail with the drivers before. `stream_web` also has two workers, in the same engines: both in an upload that stops, one of them while the other serves, and SIGTERM to the supervisor during two uploads, which are both answered. `cancel` of one handle is tested in netx_until.ery alone, since workers share no sockets. With both workers of a server waiting for 2 s, each took under 0.01 s of processor time, as native code and as C.

tests/defects_netx.cmake plants a defect in each runtime. Planted by hand, `netx_engines` noticed both: the program of the engine concerned ended with 22 in place of 42.

| Check of this change | Host | Result |
| --- | --- | --- |
| 14 suites, Release: `netx`, `macho_netx`, `netx_engines`, `netx_servers`, `stream_web`, `serve`, `serve_conc`, `serve_tls`, `edition_web`, `std_edges`, `library`, `format`, `equivalence` and `affected` | `macOS 26 x86_64` | passed |
| `stream_web` with two workers, Release, 21 s, after those 14 | `macOS 26 x86_64` | passed |
| `netx_engines` again, Release, 9 s | `macOS 26 x86_64` | passed |
| 22 suites of the native backend, the witness, Mach-O and `format`, Release, before the runtimes changed. Of these `format` ran again | `macOS 26 x86_64` | passed |

Not run on it: the rest of the `local` profile, sanitizers, anything on Linux or arm64, and what `tooling/affected.cmake` names. No Linux host was at hand. There, `netx_engines` (with `elf_netx_test`), `netx_linux`, `netx_servers`, `stream_web`, `serve`, `serve_c`, `serve_conc` and `serve_conc_c` come first, and planted defect 763. The code for Linux, netx_one.c in the archive without a C library among it, has not even been compiled. All of it has to pass on the last commit before a merge. It has since, in the runs of [#9](#runs-of-the-checks-by-change-9).

Left to do:

- **A signal that arrives between the look and the wait** is seen up to 0.1 s later.
- **On Linux a `wait` can give `ev_cancel()` once more** after it gave `ev_shutdown()` or the event of `cancel_all`, since what woke it is still there. It was so before. A server of `use web` is ending by then.

### The checks of the change before (#8)

Run 52900508422 on d0b3e03, whose files are those of 1572218, ended after the merge and **failed**: planted defect 763, without `stored > taken` in `netx_image` of backend/check/object.c, was not noticed. The 120 others that it planted and the campaigns, the mutation and the sanitizers of that run were in order. The rule is there and holds. The test for it, `as(writes + 40, 8, 1)` in tests/conformance/elf_netx.c, had come to be refused by `all_mapped` as well, so it no longer showed the rule.

`overfull` in that file now does. It makes the writable segment have as much in the file as in memory, which passes, and then one byte more, which is refused. Only that number differs, so no other rule can be the one that refuses. The witness was not changed.

This was tried on `macOS 26 x86_64` with the witness of that host and a file for `x86_64-linux` laid out by hand, with the sections and segments that the test asks for and empty functions in place of the runtime. The test before and the test now pass with the rule. Without it the test before still passes, which is the failure of that run, and the test now fails at the byte count of that segment. **The file that the linker of Linux makes has not been given to it** by hand. Its suite and defect 763 have run on `Ubuntu 24 x86_64` since, and the defect is noticed.

**The native backend for x86_64 is not Stage 2 of [ADR 035](docs/adr/035-build-engine.md).** That stage is an Erydan that builds Erydan with no C to compile, and it is not reached: the frontend, the validator, most of the native backend, the witness, the driver and the runtime of `std::netx` are C.

## Hosts and editions

The protocol now sees the edition of a file as `ery check FILE` does ([ADR 033](docs/adr/033-second-edition.md)), and `ery doctor` finds the network runtime of Linux by building a program with it. On macOS its answer still comes from the archive, by code that did not change but has not run there since.

`tests/differential/cli.cmake` and `tests/differential/project.cmake` have the regressions, and both fail with the driver before. All tracked `.ery` files that the old driver accepted by `check` and `inspect` get the same answers. `ery doctor` takes about 0.43 s on `Ubuntu 24 x86_64`, where it took 0.06 s, for the C compiler that it now starts twice. `check`, `run` and native `build` take the same time as before within the variation of identical binaries, and the native file is the same bytes.

| Check of these changes | Host | Result |
| --- | --- | --- |
| `local` gates, Release | `Ubuntu 24 x86_64` | 86 suites passed |
| Every suite with GCC ASan and UBSan, Release, as in ci.yml | `Ubuntu 24 x86_64` | 129 suites passed |
| Planted defects of driver/posix.c that need no macOS | `Ubuntu 24 x86_64` | 8 planted, all noticed |

Run 52844974742 of exhaustive.yml on ac37023 passed the planted defects and the sanitizers on `macOS 15 x86_64`. It could not be built on `Ubuntu 24 arm64`, and the job for `macOS 15 arm64` found no runner: see the next section.

### Parts by way of C

A host without native libraries makes its parts by way of C, which takes unsigned integers and slices of them alone. `macho_header` and `macho_call` of tooling/erydan/macho_object.ery had a `bool`, so no build on Linux arm64 passed since bca347d. Run 52844974742 on ac37023 showed it. The machine is now a `u8` that is 0 or 1, any other value is refused, and the contract of `emit_c_part` is the same. `built_parts` makes every part by way of C on every host, and fails with the part before.

The Mach-O objects are the same bytes as before and as those of native/macho.c, for `x86_64-macos` and `aarch64-macos`: 86 programs and 18 libraries of the tracked sources for each, from the driver before, the driver now and a build with `-DERYDAN_C_PARTS=ON`, all on `Ubuntu 24 x86_64`.

GitHub had no `macOS 15 arm64` runner for run 52844974742. `sanitizers-macos-26` of exhaustive.yml stands in for that job when this happens ([checks by change](DEVELOPMENT.md#checks-by-change)).

| Check with this correction | Host | Result |
| --- | --- | --- |
| `local` gates, Release | `Ubuntu 24 x86_64` | 86 suites passed |
| `local` suites, Release with `-DERYDAN_C_PARTS=ON` | `Ubuntu 24 x86_64` | 86 suites passed |

Not completed on this correction: the suites with sanitizers on `Ubuntu 24 x86_64`, which were stopped before their end, and every check that `tooling/affected.cmake` names (`defects`, `campaigns`, `sanitizers-macos`, `sanitizers-linux-arm64`). They are required on the last commit before the merge.

### `std::netx` in native code on `x86_64-linux`

It is there, without TLS, by the archive `libery_netx_linux.a` ([ADR 036](docs/adr/036-netx-on-linux.md), [native backend](docs/internals/native.md#stdnetx-on-linux)). The measurements are in [benchmarks/results.md](benchmarks/results.md).

Three defects of `std::netx` that were there before were found by tests/differential/netx_loop.ery and corrected in runtime/netx/netx_core.c, in its copy in backend/c/netx.c and in interpreter/netx.c: the generation of a handle never advanced, so a closed handle named the next socket in its place (it advances now, and a place is retired after its 1,048,574th socket and does not begin again, for which there is tests/differential/netx_reuse.ery); `accept` read the listener after the table had moved; and the interpreter answered `Failed` for an `accept` with nobody waiting.

Left to do:

- **One socket short.** The table has 4,096 places and the first is never used, so 4,095 sockets fit where [the documents](docs/language/network.md#many-connections) say 4,096. It is so in every engine. netx_loop.ery accepts both.
- **Two copies of the runtime.** backend/c/netx.c prints its own text of what runtime/netx does. Each of the first two corrections had to be made twice, and so had that of [the waits for one socket](#waits-for-one-socket).
- **What was run**, on `Ubuntu 24 x86_64`: all 90 suites of the `local` profile in Release. The suites named after `std::netx`, those of the server, `stream_web`, `elf_parts`, `forged` and `backend_core` passed with ASan and UBSan. The defects of tests/defects_netx.cmake were each noticed, asked of the short suites alone.
- **The checks by change.** `tooling/affected.cmake` names the planted defects of the changed sources, the campaigns, the longer mutation and the sanitizers on macOS and Linux arm64. They have to pass on the last commit before a merge. runtime/netx/netx_core.c and serve.ery changed for macOS too. Run 52866405574 on 5b67629 passed the longer mutation and the sanitizers on `Ubuntu 24 arm64`. On `macOS 15 arm64` one suite of 131 failed, `netx_engines`, since the test did not take the event that `cancel` leaves, which it does now. There was no runner for `macOS 15 x86_64`. The campaigns passed, and 110 of 111 planted defects were noticed: the one in backend/c/netx.c was not asked of `netx_engines`, and now is. Run 52873088494 on 1e09345 passed the sanitizers on `macOS 26 arm64`. On 30b1431 runs 52877877482 and 52885992896 passed all of them, `macOS 15` on both architectures and `macOS 26 arm64` included.
- **Corrected after that**, each from a reproducer: a handle has its place in 12 bits and was read with 16 by examples/backend/api.ery, which trapped at its first client, and by benchmarks/netx_server.ery, and no suite ran either (`netx_servers` does now); the last handle of the last place was the number of the runtime's own events; the witness accepted a file whose writable data was not mapped; the runtime did not link when it was compiled without optimization; an install to `lib64` was not found; and the control of tests/harness.cmake did not ask the suites of `std::netx`, which it now refuses to forget for any kind. The checks of the change have to pass again on the last commit, and the pull request names the runs.
- **The clock.** Native code asks the kernel for the time with a call. See the ADR.

## Release closure

**The project cache is gone**, not bounded. It could not refuse a planted program: the binary and its digest lay together in a directory that the project's writer controls, and a test with the earlier driver delivered and ran a planted one. A cache that authenticates needs a key outside the project, which is new work and is not done. `driver/cache.c` now builds into `build/staging` under a lock on `build/.erydan` and replaces an output only if its bytes differ. Persistent storage for a cache is 0 bytes, so there is no budget or eviction to configure.

On `macOS 26 x86_64`, one small project of `ery new`, unchanged sources, v0.0.1 behaviour against this:

| `ery build` | Wall, before | Wall, after | CPU (user + system), before | CPU, after |
| --- | --- | --- | --- | --- |
| native, debug | 0.06 s | 0.26 s | 0.05 s | 0.28 s |
| C backend, release | 0.06 s | 0.44 s | 0.05 s | 0.46 s |

After 12 edits and builds, `build/` had 28 files and 332 KiB before, and 2 files and 20 KiB after. `test` pays the same for each test.

**A build of the repository without changes** takes about 4.9 s for `--target erydan` and 46 s for the whole Release tree with suites, on this host with Unix Makefiles. Nothing is compiled or linked. The time is process launches and the `cmake_depends` step of each target, about 0.45 s for each of 8 targets; the check of the parts is 0.1 s. A project of one C file takes 1.0 s the same way, so the aim of 500 ms cannot be met with this generator here. No build file was changed for it. Ninja, which the gates use where it is found, was not there and was not measured.

## Function limits

A file has no limit of its own on functions, and a source can have 1,048,576 bytes. The program limit of 8,192 functions is unchanged. To hold the larger sources, the trap field of the runtimes has 21 bits in place of 20.

Measured on `Ubuntu 24 x86_64`, Release, with generated sources of one file in both editions: 63 to 8,192 functions are checked, run and built natively with equal results, and 8,193 are refused with E002. At 2,000 functions the native build, its witness included, takes about 16 ms and 8 MiB at its peak. At 8,192 it takes about 54 ms and 21 MiB.

| Check of these changes | Host | Commit |
| --- | --- | --- |
| 123 suites, Release, and 123 with ASan and UBSan | `Ubuntu 24 x86_64` | 331a7a4 |
| Planted defects of the changed sources, all noticed | `Ubuntu 24 x86_64` | 52b0cda, whose compiler sources are those of 331a7a4 |

Not run: the planted defects that need macOS, and the checks of exhaustive.yml that `tooling/affected.cmake` names. They are required on the last commit before the merge.

Left as they are:

- **Compile time of some programs.** `core_bench`, against c9acd66, over 41 samples: `literal/compile` 1.18, `loans/compile` 1.15, `owners/compile` 1.14 and `deep/compile` 1.13, where the same build on both sides gives 0.99 to 1.02. `names/compile` and `open/compile` are about 1.08, some `validate` stages 1.04 to 1.09 and `calls/eval` 1.06. `small/compile` is 0.98, and several `parse` stages are faster. The cause is not known.
- **Exports of a WebAssembly module.** The witness compares each export name with all before it. A build with 1,000, 2,000, 4,000 and 8,191 public functions takes 0.03, 0.08, 0.3 and 1.4 s, and with private ones under 0.01 s. Peak memory stays under 8 MiB.
- **File sizes.** `tests/conformance/modules.c` grew from 740 to 902 lines. Its `scalability` cases have rules of their own and are the part to move out before it grows further. `compiler/frontend/lexer.c` grew from 796 to 854, by the growth of the name tables, which it already owned. `expr.c`, `statement.c`, `macho.c` and `driver/develop.c` are over 700 lines and grew by 4 at most.

## Native performance

- `bytes` and `stencil` are the kernels where C is clearly ahead. In `bytes` it is the branches of the loop and where the code lies: the same instructions differ by a quarter between placements. Aligning functions needs a change of the object format and of the witness.
- Rotations, sums that wrap in 32 bits and branches on flags that are still set are done for x86_64 only. For arm64 the code of a program changes only by the choice of what is spilled, narrow shifts without a check, and stored values.
- A program of about 92,000 lines exceeds the 30 seconds that the C compiler gets, as [documented](docs/internals/backend.md#driver). It is one translation unit. Dividing it is not done.

- `&&` and `||` whose right side cannot trap are computed without a branch outside of conditions, words and pairs of bytes have operations of their own, and SHA-256 reads and hashes many blocks at once. The aims are for 100 MB of text: 200 ms for words by a loop over bytes, 48 ms for a search for each line and 400 ms for SHA-256. On `Ubuntu 24 x86_64` the three are [not reached](benchmarks/results.md): 302, 115 and 510 ms. The first words about 64 MiB compared other sizes with these aims.
- The loop of `words` is bounded by two branches that depend on the data. Without the second comparison of its range test it is about 8 % faster and without the count of lines about 5 %. What Clang makes without branches in C takes less than half the time. That needs a conditional update in selection with a rule for it in the witness, which is not done. `matching` is within 4 % of `memchr` and `memmem` in C, so the aim of 48 ms is not one of the generated code alone.
- `bench_scale` native: 1,000 lines compile 0.56 ms / emit 2.16 ms (`object_ms` 0.02 ms, peak 3,924 KiB); 10,000 lines compile 7.68 ms / emit 21.16 ms (`object_ms` 0.06 ms, peak 13,432 KiB).
- The allocator still gives a value one place for its life. The loops of these programs spill nothing, so splitting has no measurement in its favour. A version of SHA-256 that kept its state in variables across a whole block spilled and was a quarter slower. Writing it with copies in the loop settled that, and it is the case to begin with.
- AVX2 is not used, for the reason in the [contract](docs/internals/native.md#read-only-bulk-byte-operations).
- The x86-64 encoder (`tooling/erydan/x64_form.ery`) and ELF64 writers (`tooling/erydan/elf_image.ery` and `tooling/erydan/elf_object.ery`) are built in Erydan for `ery_self` with no C fallback, while `stage` links their C references in `ery` ([ADR 031](docs/adr/031-erydan-in-erydan.md)). `cmake/parts.cmake` holds the part rules to keep `CMakeLists.txt` under 1,000 lines, and tooling/sources.txt the lists of sources and parts. In C remain the frontend, the validator, the interpreter, selection, allocation, facts, jumps and links, the fixed sequences, everything for arm64, the witness and the C backend.
- `aarch64-linux` remains refused with E503: it requires an AArch64 ELF64 object writer (`EM_AARCH64`, `R_AARCH64_CALL26`), a Linux AAPCS64 `svc #0` runtime (4 KiB pages, `x18` allocatable vs Darwin reserved), witness digest allowlist updates, and qualification on actual Linux arm64 hardware (not emulation).

## Verification

The default source build leaves the suites and benchmark executables out of the build. The gates and CI enable the suites explicitly, and benchmark executables have named targets. The bootstrap publishes changed parts atomically and preserves identical declarations and objects, as described in [ADR 031](docs/adr/031-erydan-in-erydan.md). The strict Clang build also checks the unsigned capacity sum for generic callable bitsets.

The suites, gates, installation and releases still need CMake, and so does the source build on Linux on ARM64, and the macOS distribution still needs the Apple linker and SDK for native builds. Qualification of the exact release commit and the corresponding CI evidence remain pending.

On macOS 26 x86_64, a Release rebuild of `stage` preserved all 22 generated
products and left `erydan` untouched. With the changes of [Release closure](#release-closure), the `local` gates passed all 86 suites in Release, with one job and one suite at a time. `tooling/affected.cmake` selects for this change the planted defects of `compiler/frontend/generic.c`, the mutation run, and sanitizers on `macOS x86_64`, `macOS arm64` and `Ubuntu arm64` for `driver/cache.c`. None of these ran here. No sanitizer build of the new driver code has run, and no comparison of performance.

An unsigned `x86_64-macos` archive from the build before that section passed the local
install, project check, native build and run, clean, rebuild and uninstall
smoke test. Interpreter and native execution agreed with the expected result
of a separate example. The local minisign suite passed with test vectors.

The qualification checks of v0.0.1 passed on the commits below, which are before the changes of [Function limits](#function-limits). The last commit that changes code, a test or a build file is 3c4b6e7. The commits after it change documents only, so each of these checks is about the same code. The job of the pull request runs again on every commit, and its result is with the pull request, not here.

| Check | Host and target | Commit |
| --- | --- | --- |
| `local` gates, 82 suites in Release | `Ubuntu 24 x86_64` | 3c4b6e7 |
| 123 suites, Release with Clang ASan and UBSan, no warning, `minisign` in 8 s of its 60 | `Ubuntu 24 x86_64` | adae0e2 |
| Job of the pull request (ci.yml), every suite with sanitizers | `Ubuntu 24 x86_64` | 63569b5 |
| Whole list of planted defects, four shards, run 52544772777 | `Ubuntu 24 x86_64` | c821364 |
| Planted defects that need macOS, run 52563161956 | `macOS 15 arm64` and `macOS 15 x86_64` | 63569b5 |
| Campaigns, run 52544779270 | `Ubuntu 24 x86_64` | c821364 |
| Longer mutation, run 52544782600 | `Ubuntu 24 x86_64` | c821364 |
| Sanitizers, run 52544786157 | `macOS 15 arm64` and `macOS 15 x86_64` | c821364 |
| Sanitizers, run 52544790003 | `Ubuntu 24 arm64` | c821364 |

- The C backend declares and assigns only what a written statement reads. tests/fixtures/unread.ery holds that in the `native` suite under `-Wall -Wextra -Werror`. tests/differential/ready.cmake still passes `-Wno-unused-but-set-variable` and `-Wno-unused-function`.
- Four planted defects of the ELF64 writers and one of the WASM check had survived: the harness asked suites that never ran the writers, and no test broke only the count of bodies. Both are corrected.
- At 553abf4, native programs of 25 sources, linked and with `--no-linker`, were the same bytes from a GCC Release and a Clang sanitizer build of the compiler on `Ubuntu 24 x86_64`. Two GCC Release build trees gave the same `erydan` and parts. Object files and headers were not compared.

Limitations that remain:

- **Performance.** The three aims for 100 MB of text are missed, on `Ubuntu 24 x86_64`: words by a loop over bytes 302 ms against 200, a search for each line 115 ms against 48, SHA-256 510 ms against 400. No optimization pass was added for them. See [Native performance](#native-performance).
- **Debug sanitizer builds.** `minisign_test`, unoptimized, takes about 80 s with Clang ASan and UBSan, more than its limit of 60 s, and reports nothing. That build does not pass. CI and exhaustive.yml build Release, and no limit or test changed.
- **Linux on arm64.** There is no native backend, and the target is refused with E503. It needs an AArch64 ELF64 writer, a runtime for its calls and qualification on real hardware. The sanitizer run on `Ubuntu 24 arm64` does not qualify native code there.
- **The 64 MiB measurements** first recorded are of a generator that was not committed. `bench_text` with `--size 67108864 --no-linker`, run as [benchmarks/README.md](benchmarks/README.md#programs-that-read-text) says, uses the committed one and reproduces the method, not the input.
- The operations for words and pairs on arm64 have run only in the emulator of the tests.

Not done:

- The qualification of the release (ci.yml, by hand, on the final commit on `main`).

- `tests/conformance/driver.c` failed once on `macOS 15 x86_64` with sanitizers, in a build that has to succeed, and passed there on the next commit. The cause is not known. Its tools have one second, so a slow start would do it. It now prints which build it was and how long it took.
- A maintainer approved that [benchmarks/results.md](benchmarks/results.md) stays above 1,000 lines, undivided, for v0.0.1.
- A failure that only macOS shows appears in the checks by change or in the qualification of the release, not in the job of a pull request. See the [target reference](docs/internals/targets.md) for the distinction between cross emission and execution.

## Release work

- The tag `v0.0.1` is on `bca347d`, here and on the remote. GitHub lists its release as published, with 17 assets: the archives of `x86_64-linux`, `x86_64-macos` and `aarch64-macos`, the release index and `get.sh`, signed for the key in `tooling/release.pub`. Before v0.0.2 is published, confirm that who may create or move tags `v*` is restricted by a tag ruleset or a required reviewer on the `release` environment.
- Added `tooling/get.sh` as a one-command POSIX bootstrap installer (HTTPS-only `curl -q`, strict `erydan-release.txt` validation, minisign verification when available with warning + SHA-256 fallback or `--require-minisign`, archive path check, delegation to `install.sh`). `release-package.yml`, `tooling/release.cmake`, `tooling/release_notes.cmake` and `tooling/publish.sh` now check key sync, sign, verify and publish `get.sh` and `get.sh.minisig` (17 release assets). `tooling/public.cmake` explicitly allowlists Erydan's own release and `get.sh` URLs. Added `tests/conformance/get.cmake` (`get` suite in `tests/updates.cmake` and `tests/profiles.cmake`) and updated `tests/conformance/publish.cmake` and `tests/conformance/release_notes.cmake`.
- Fixed the stack-use-after-return in synthesized `Opt<T>`/`List<T>` names (`compiler/frontend/types.c`, `format` and `json_models` under ASan) and Linux `std::netx` backend selection in `tests/differential/serve_conc.c` and `tests/differential/stream_web.c`. Qualify the exact release commit in CI before running the [release procedure](DEVELOPMENT.md#publishing-a-release).
