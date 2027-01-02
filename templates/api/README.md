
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
compare-and-publish locking across workers: at most 64 notes at a time, with 200
bytes per title. A 65th is 507 until one is deleted. Its slot is then used again,
but its id never is. 409 means that the note was deleted or has another revision.
When other writers hold the lock or are faster each time, the answer is 503 after
bounded retries without spinning, so clients can retry with backoff.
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
