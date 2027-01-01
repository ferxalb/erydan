# ADR 038 · Proposed store publication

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

Start with the interpreter host model for missing, busy, conflict, invalid,
failed, uncertain and successful outcomes. The first native target must run
the same state transitions through its verified runtime. Add other native
targets only after running the same cases on their hosts. Connect the
capability to web handlers after two independent processes demonstrate that
only one proposal for the same generation can publish.
