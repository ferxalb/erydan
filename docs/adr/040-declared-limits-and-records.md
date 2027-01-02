# ADR 040 · Recommended for a later version

The program says how much it holds and how many records it keeps, and a write costs what it changes. Nothing of this is implemented. Would take the place of the snapshot of [ADR 038](038-store-publication.md) in the `api` template. `std::store` stays as it is.

## Context

The `api` template of 95e3b4f kept 64 notes and answered 507 to the next one. The number was a constant of its source, but it could not simply be raised:

| What was tried or measured | Result |
| --- | --- |
| `SLOTS` at 300 | works |
| `SLOTS` at 1,000 or 4,000 | the first request ends the worker with E405 |
| one creation | reads, checks, writes and syncs all 14,368 bytes, 315 each second over one connection on `macOS 26 x86_64` |
| 60 creations over 32 connections, two workers, `macOS 26 x86_64` | 25 kept, 35 answered 503 |
| 20 creations, two at a time, `Ubuntu 24 x86_64` | 13 kept, 7 answered 503 |

Since then the template takes smaller buffers, which by calculation leaves room for about 1,000 notes, finds equal ids in one pass, and tries for 250 ms before it answers 503. That moves the limits and does not remove them.

Four causes lie behind them, and the number 64 is none:

1. **The budget of memory is a constant of the language.** A program has 1,048,576 live elements. A server with 128 places for a worker takes about 950,000 of them for its buffers, by a number written in `std::serve`. What is left holds some 400 notes.
2. **A handler keeps nothing.** So each request reads the whole store and checks it.
3. **The unit of a write is the store.** The cost of one record grows with all the others.
4. **The lock is asked for once and not waited for.** The four tries of 95e3b4f followed each other at once and were over long before the one sync that they waited for, which takes about 3 ms. Trying for longer, as now, keeps the worker busy.

## Decision

### The program states its limits

```toml
[limits]
memory = "67108864"
```

* `memory` is the most live elements, 1,048,576 if it is not there. It is part of the program: EryIR holds it, and every engine ends at the same element with E405. The highest value is a constant of the compiler, with tests on both sides.
* The native runtimes are known by their digests, so the number is not written into them. The entry puts it into the state, and the witness requires that it is the one of EryIR.
* A server takes what its own limits say and no more. If its places, buffers and state do not fit, it says so when it starts. No request finds out.

### A worker has state

`app.state(n)` gives each worker one buffer of `n` bytes, lent exclusively to the handler that runs: `def create(req, state)`. Handlers of a worker run one after the other, so the rules for loans are enough. Other workers do not see it. It is not a place for what must last.

### A store of records is a log

| Operation | Does |
| --- | --- |
| `LOG_LOCK` until a time | waits for the lock of the writers, and gives the size of the log |
| `LOG_READ` at a position | reads there |
| `LOG_WRITE` at the end | adds bytes. Only with the lock |
| `LOG_TRIM` to a position | cuts an end that is no record. Only with the lock |
| `LOG_SYNC` | brings what was written to the disk |
| `LOG_UNLOCK` | lets the next writer in |

These are all that the host does. The rest is `std::records`, in Erydan: the format, the index, the revisions, the recovery and the compaction.

* **A record** has its length, key, revision, content and a digest that covers the record before it. Old bytes behind a shorter end can so never pass for a record.
* **The index** is in the state of the worker. Before it answers, a worker reads what others have added since it last looked, which is one call when nothing was.
* **A writer** takes the lock, reads what is new, compares the revision, writes and lets go. A wrong revision is 409, as now. 503 is left for a time that ran out.
* **An end that is no record** is what a writer that died has left. It is judged and cut only with the lock, so a record that is being written is never taken for one.
* **Compaction** writes the live records to a new file and replaces the log as ADR 038 replaces its snapshot.
* **The program states** the most records, the longest content and the most bytes of the file, when it opens the store. 507 then is an answer to a limit that its author chose.

### One sync for many requests

A handler does not wait for the disk. Its response is held until a sync has covered its record, and the server syncs once after the events of one wait. If the sync fails, each response held becomes 500 with an unknown outcome, as ADR 038 has it, and the worker stops writing. So no client is told of a record that the disk has not.

With 64 creations in one batch and 3 ms for a sync this can come to some 20,000 each second. That is a bound by calculation and not a measurement.

## Native, without a new path through C

As [ADR 039](039-entropy-time-configuration.md) says for its operations: routines for the three native targets, written as instructions, no C backend, and an adapter in C for the interpreter alone. `std::records` can be tested in the interpreter against a log in memory, which needs no host.

## Checks

* The same requests against the interpreter with a model of the log and against native code, with the same bytes of the log as the result.
* The log cut at every byte, and every byte changed: recovery gives the records before that place and no other.
* A call of the host fails at each place in turn. A record that was confirmed is there after it.
* Two and eight workers that write the same key and different ones, one of them killed at each step.
* Limits at their value and one above, for records, content, file and memory.
* Creations each second, p99 and processor time, for 1, 32 and 256 connections, against the snapshot of today.
* What survives a loss of power, for each system and file system, before it is promised.

## Order

| Step | Gives | Needs |
| --- | --- | --- |
| 1 | `[limits] memory`, a server that states what it takes | – |
| 2 | `app.state` | 1 |
| 3 | `std::records` over a log in memory | 2 |
| 4 | the operations of the log, one sync for each request | 3 |
| 5 | one sync for many, responses that wait | 4 |
| 6 | `templates/api` over records, compaction | 5 |

Each step is a change of its own. After step 4 the limit belongs to the user, and after step 5 the speed is there.

## Not chosen

* **A larger constant in the template.** It ends the workers, as shown above, and each write would cost more.
* **Waiting for the lock and nothing else.** It takes away the 503 and leaves every writer at some 300 each second together.
* **SQLite or another library.** It is C in the process, without the witness. A server for data behind a socket is another matter and is not excluded.

## Recommended, to be settled when it is built

1. The budget of memory becomes a number of each program and not of the language. Without it no program can choose how many records it keeps.
2. A response may wait for a sync that other requests share.
