# ADR 038 · Store publication

The record and snapshot formats stay in Erydan. A native store grant permits
publication of one snapshot in a host-selected directory. The application
does not supply paths. Replacing the live snapshot is permitted inside that
grant. The output rules for the compiler and the behavior of
[ordinary file operations](024-arguments-and-files.md) remain in force.

## Interface

The host provisions a private local directory and opens it before serving.
All workers use the same directory. The runtime uses fixed names for the
live snapshot and the lock. It keeps the directory descriptor private and
checks that the opened lock and snapshot are regular files. A trusted
operator owns the directory and all writers must honor the locking protocol.

The read operation receives an exclusive byte slice. It opens the live
snapshot once, distinguishes absence from I/O failure, and returns the byte
count. The Erydan codec validates the bytes before restoring state. A short
read or invalid snapshot must never be treated as an empty store.

The commit operation receives an expected generation and a read-only byte
slice. The expected generation is zero only for initialization. The runtime
checks the proposed snapshot tag, size and generation before writing. The
proposed generation must be exactly one more than the expected generation.
The checked Erydan module owns full format validation. The runtime enforces
the header subset necessary for publication and treats the payload as bytes.
Compare the live generation under the writer lock. A mismatch returns
`Conflict`, contention returns `Busy`, and invalid current metadata aborts
publication. Readers can retain an old snapshot while a writer publishes.
On macOS a creating open of the writer lock that races another first one can
return `ENOENT` even with `O_CREAT`, and the next attempt finds the file. The
lock open is made up to 8 times in all. A directory that was removed after it
was opened keeps returning `ENOENT`, and its link count does not show the
removal, so the commit is then `Failed`, before it touches the live or
temporary snapshot.

The snapshot example implements the header check and generation comparison
in Erydan. The check takes the current generation as an input. The native
runtime must obtain that value under the lock and keep the lock through
publication. A successful check alone has no effect on the live snapshot.

## Confirmation

Acquire the stable writer lock without waiting. Create a private temporary
file exclusively in the granted directory, write the entire snapshot, sync
the file and close it. Replace the live snapshot with the private file using
directory-relative names. Sync the directory before returning `Ok`. Keep the
lock through that final sync. A failure before replacement preserves the live
snapshot. A failure after replacement returns `UnknownCommit`. A caller that
loses its reply must also account for a possible committed change.

On macOS `fsync` leaves the bytes in the cache of the drive, where a power
failure can lose them. Each sync there is `F_FULLFSYNC`. Only if the file system
has no such call (`ENOTSUP`, `ENOTTY` or `EINVAL`) does `fsync` stand in, and
then `Ok` says no more than `fsync` does. Any other error is one of the commit,
as a later `fsync` could hide it.

Remove temporary files on handled failures. A killed worker can leave a
temporary file. Use one fixed temporary name and remove a stale entry
under the lock before creating a new one. Recovery never publishes a temporary
file. Open the stable lock separately in each commit after worker creation
so workers contend on independent opens. The operating system releases the
worker's lock on death. A nonblocking lock bounds lock waiting only.
Regular-file I/O and synchronization can still delay a worker.

## Verification

Represent the two operations distinctly in EryIR and inspection. Require
byte-slice operands of the appropriate access and a separate store grant.
Authorize the native runtime variant independently in the witness. Exercise
the interpreter against a deterministic host model, then compare the native
result with that model. Inject failures before and after replacement and
exercise two worker processes trying to commit the same generation.
Qualify durability per host and filesystem before advertising it.

## Implementation status

Implemented as EryIR 15 (`STORE_READ`, `STORE_COMMIT`), `std::store`,
diagnostic `E029`, inspection [version 9](../../schemas/inspect.v9.json),
build record [version 14](../../schemas/build.v14.json), the interpreter host
model (`interpreter/store.c`), C backend parity (`compiler/backend/c/store.c`),
and the native targets `x86_64-macos` and `x86_64-linux`
(`compiler/backend/native/x64/store.c`, `store_linux.c`) and `aarch64-macos`
(`compiler/backend/native/arm64/store.c`), with digest-authorized variants in
`compiler/backend/check/runtimes.c`. The last two have one source for the
reader, `compiler/backend/native/store_source.c`. Connected to projects via
`[permissions] store = true` in `ery.toml` (`tooling/erydan/manifest.ery`,
`driver/project.c`, `driver/develop.c`), selective `ERYDAN_STORE_DIR`
forwarding in `driver/start.c`, and the `api` starter template
(`templates/api/`, supporting create, read, update and delete with revisions).
The host supplies the directory through `ERYDAN_STORE_DIR` (opened once with
`O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC` before `main`). WebAssembly,
libraries and C parts refuse store operations (`E504` / `E507`). Qualifying
durability per host and filesystem remains open.
