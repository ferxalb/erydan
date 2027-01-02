
A JSON API on port 8080 of this host, with two workers and a versioned
snapshot store (`std::store`, ADR 038). Set `ERYDAN_STORE_DIR` to a private
directory before starting it:

```sh
ERYDAN_STORE_DIR=/path/to/private/store ery run
```

| Request | Answer |
| --- | --- |
| `GET /health` | `{"status":"ok"}` |
| `POST /notes` with `{"title":"..."}` | 201 and the note with `revision`, 422, 503, 507 or 500 |
| `GET /notes` | how many live notes there are |
| `GET /notes/1` | the note with `revision`, 404, 503 or 500 |
| `PUT /notes/1` with `{"title":"...","revision":1}` | 200 and updated `revision`, 404, 409, 422, 503, 507 or 500 |
| `DELETE /notes/1?revision=2` | 200 with `deleted: true` and new `revision`, 404, 409, 422, 503, 507 or 500 |

Notes are stored in one bounded snapshot under `ERYDAN_STORE_DIR` with
compare-and-publish locking across workers: at most `SLOTS` notes at a time, 64
unless you change that number in `src/store.ery`, with 200 bytes per title. One
more is 507 until one is deleted. Its slot is then used again,
but its id never is. 409 means that the note was deleted or has another revision.
When other writers hold the lock or are faster each time, a writer tries again for
`PATIENCE`, 250 ms, and then answers 503, so clients can retry with backoff. Its
worker serves nobody else meanwhile.

**Choose `SLOTS` before there are notes.** A snapshot with another number is
refused as damaged, with 500. Every request reads the whole snapshot and every
change writes it, 224 bytes for each slot, so a larger number makes all of them
slower. By calculation there is room for about 1,000 with the 256 connections and
the buffers of `src/main.ery`. Above that a worker ends with E405 at its first
request: lower the connections or the buffers there first.

`UnknownCommit` is reported as 500 without
retrying, because the replacement may already have been published. A damaged
snapshot, non-UTF-8 note or unset `ERYDAN_STORE_DIR` returns 500. The API has
no authentication: add it before you let others reach it.

`ery build` makes native code on macOS and on Linux x86_64, without a C compiler.
On other hosts it builds this project through C and says so. Without a compiler
the build ends with E502 there.

| File | Holds |
| --- | --- |
| `src/main.ery` | the server and its routes |
| `src/notes.ery` | handlers, validation and status mapping |
| `src/store.ery` | snapshot codec, validation and compare-and-publish |
