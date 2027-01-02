# Web applications

`use web` is for a server in the [2026 edition](edition.md). It stands on `std::http`, `std::json` and [`std::netx`](network.md#many-connections), and is written in Erydan.

```erydan
use web

struct User
    ok: Bool
    name: Text
    age: Byte
end

def home(req)
    web.text("Hello, Erydan!")
end

def show(req)
    id = req.param("id")
    web.json(id: id, page: req.query("page"))
end

def create(req)
    user = req.json(User)
    if not user.ok
        return web.error(422, "not a user")
    end
    web.json(201, name: user.name, age: user.age)
end

def guard(req)
    if req.has_header("Authorization") or req.method() == "GET"
        return web.next()
    end
    web.error(401, "who are you?")
end

def stamp(res)
    res.header("X-Served-By", "erydan")
end

def main()
    app = web.server()
    app.before(guard)
    app.after(stamp)
    app.get("/", home)
    app.get("/users/:id", show)
    app.post("/users", create)
    app.listen(8080)
end
```

It needs [permission for the network](network.md#permission): `ery run server.ery --allow-net`, or `network = true` in the project. [examples/edition/api.ery](../../examples/edition/api.ery) is a longer one. [examples/edition/shortener.ery](../../examples/edition/shortener.ery) keeps links in files and shares them between two workers.

## Routes

`get`, `post`, `put`, `delete` and `patch` take a pattern and a handler. A pattern is a literal, `:name` stands for one part of the path that is not empty, and there are at most 48 routes. The first one that fits is taken. **Routes are read when the program is compiled**: a pattern that cannot be one, a handler that does not exist and a route after `listen` are E245, and a request leads to a direct call of its handler. There is no table of handlers at run time.

A path that no route has is answered with 404, a method that its routes do not have with 405 and `Allow`. HEAD is answered like GET without a body.

| Hook | Gets | Gives |
| --- | --- | --- |
| `app.before(f)` | the request | `web.next()` to go on, or a response instead of the handler's |
| `app.after(f)` | the response | the response that is sent |
| `app.missing(f)` | the request that has no route | a response in place of 404 |

## CRUD and storage

For a CRUD service, route handlers can decode a request into a typed model,
call a function that validates the operation, and turn its result into an HTTP
response. A handler receives the request (and a stream for streaming routes).
It cannot capture a binding from `main`. Helpers receive the values they need
as parameters. See [function results](edition.md#results) and
[call semantics](semantics.md#arguments-and-calls).

The [file API](files.md#files) offers reads and exclusive creation. It has no
operation to replace or remove a record and does not provide transactions.
The shortener therefore illustrates create and read. The HTTP verbs by
themselves supply no storage behavior. State held by one worker is local to
that process. The shortener returns 404 for a missing link and 500 when the
file cannot be read completely within its 500-byte limit.

### Versioned records in memory

[The record store example](../../examples/store/crud.ery) uses
[an Erydan module](../../examples/store/records.ery) for the storage part of
CRUD. Allocate two zeroed metadata words per slot and a separate byte buffer,
with the same positive number of bytes reserved for each slot. Keep both
buffers and their sizes together for the life of the store. Keys are zero-based
slot indices. The example takes no host permissions and runs under the
interpreter or as a native program.

Call `put(meta, data, key, 0, value)` to create an absent record. Pass the
revision returned by `get` to update or remove a live record. Every successful
mutation increments that slot's revision, including removal. An old revision
therefore cannot update a recreated record. Empty values are valid. A read
into a short destination reports the required size and leaves it untouched.
Writes that fail a precondition or capacity check leave both buffers unchanged.
Keys and buffer geometry are checked before indexing. The metadata is private
to the module's callers and must retain its contents between operations.

The buffers belong to one program instance. Across requests, the caller must
retain them and serialize access to the same instance. Deletion makes the
record absent while its previous bytes may remain in its reserved space.

### Record snapshots

[The snapshot module](../../examples/store/snapshot.ery) encodes and restores
these buffers. The example format starts with an eight-byte tag
(`45 53 4e 41 50 31 02 00` in hexadecimal), then the slot count, slot
width and snapshot generation as eight-byte little-endian integers.
Each slot contains the revision,
the length plus one (zero for an absent record), and exactly one slot width
of payload. Unused payload bytes are zero, including bytes of deleted records.
The required size is `32 + slots * (16 + width)` bytes. Pass the previous
generation to `encode`, or zero for the first snapshot. It encodes the
successor and refuses overflow. `restore` returns the saved generation.
Preparing bytes with a successor generation does not confirm a write.

`encode` reports the required size when its output is short. `restore`
requires exactly one complete snapshot with the destination's geometry and
validates all slots before it writes to the destination. Revisions of deleted
records survive the round trip. Validation detects malformed representation.
It provides no integrity check for a changed live payload or a rollback to an
older well-formed snapshot. The module transforms bytes in memory. Disk
publication, synchronization and coordination between workers are still
outside this example.

### Checkpoint files

[The checkpoint CLI](../../examples/store/checkpoint_cli.ery) uses ordinary
file permission to export a snapshot to a new file and validate it in a
different process. It has one record of up to 64 bytes. From the repository
root, using fresh file names:

```sh
erydan run examples/store/checkpoint_cli.ery --app --allow-files -- first one
erydan run examples/store/checkpoint_cli.ery --app --allow-files -- second two first
erydan run examples/store/checkpoint_cli.ery --app --allow-files -- second
```

The second command loads `first`, changes its record, then writes the next
generation to `second`. The third command validates that checkpoint and
returns zero. A destination that exists is refused. An unsuccessful create
may leave a partial file under the ordinary [file contract](files.md#files).
Checkpoint creation does not synchronize the file or directory. Distinct
processes can export different successors of the same checkpoint.
[ADR 038](../adr/038-store-publication.md) defines the runtime operation
that serializes publication of a live snapshot, now implemented for the
interpreter, the C backend and native code (`std::store`) and
connected to `ery.toml` (`[permissions] store = true`) and the `api` starter
template (create, read, update and delete with revisions under
`ERYDAN_STORE_DIR`). Qualifying durability per host and filesystem remains
open.

## Requests

| | Gives |
| --- | --- |
| `req.method()`, `req.path()` | text |
| `req.param("id")` | the part of the path, decoded |
| `req.query("q")`, `req.header("Accept")` | text, empty if it is not there. `has_query` and `has_header` tell |
| `req.body()`, `req.is_text()`, `req.text()` | the bytes, whether they are UTF-8, and the bytes as text |
| `req.json(Model)` | the body as a struct |
| `req.json_diagnose(Model)` | diagnostic struct (`ok`, `code`, `index`, `path`) describing the first failure |
| `json.decode(Model, bytes)`, `json.diagnose(Model, bytes)`, `json.encode(value)` | decode, diagnose, or serialize a typed model |

A model is a struct with `ok: Bool` whose fields may be numbers, `Bool`, `Text`, nested model structs, optional/nullable fields (`T?`), or bounded typed lists (`List[T]` or `List[T, N]`). Optional fields expose `present`, `is_null`, `missing`, and `value`, explicitly distinguishing absent keys from `null`. Lists expose `.len` and `.get(index)`. Objects are validated strictly at compile-time-generated call sites: valid UTF-8, valid JSON escapes, depth at most 16, input/output at most 65,536 bytes, at most 64 keys per object, and deterministic rejection of duplicate decoded keys (including escaped forms). `json.encode(value)` omits `missing` optional fields and emits `null` for `is_null` fields so decode/encode round trips preserve state. `json.diagnose` returns error codes (`1` invalid JSON, `2` invalid UTF-8, `3` invalid escape, `4` duplicate key, `7` type mismatch, `9` limit exceeded, `10` depth exceeded) with field path and array index.

## Responses

| | Answers with |
| --- | --- |
| `web.text(t)`, `web.html(t)`, `web.bytes(b)` | 200 and this content |
| `web.json(name: value, ...)` | 200 and an object. With a number first, that status. Text is escaped |
| `web.status(204)` | a status without content |
| `web.error(422, "why")` | a status and `{"error":"why"}` |
| `web.redirect("/login")` | 303 to another place |
| `res.header(name, value)` | the response with one more field. Invalid names, control bytes, or reserved framing headers (`Content-Length`, `Transfer-Encoding`, `Connection`) yield a 500 error response |

Requests and responses are values, so a handler can be tested without a server:

```erydan
use web

def hello(req: web.Request)
    web.text("Hello, {req.param("name")}!")
end

test "says hello"
    req = web.request_for("/hello/:name", "GET", "/hello/Ada", "")
    res = hello(move(req))
    assert res.code == 200
    assert res.content() == "Hello, Ada!"
end
```

`web.request(method, target, body)` is the same without a pattern. Neither needs the network, so the same functions can stand behind another host.

## The server

| | |
| --- | --- |
| `web.server()` | listens on this host only |
| `web.public_server()` | listens on every interface |
| `web.server_with(public, connections, input, output)` | with limits of its own |
| `app.workers(n)` | opts in to bounded POSIX process supervision (`1` default, max `64`) |
| `app.connections(n)` | sets the global connection target across workers (active buffer pool is bounded per worker) |
| `app.timeout(ms)` | sets idle/drain timeout in milliseconds (drain clamped to `[1000, 10000]`) |
| `app.max_body(bytes)` | sets the maximum request body size for streaming routes (default 16 MiB) |
| `app.get_stream(p, f)`, `app.post_stream(p, f)`, `app.put_stream(p, f)` | registers a streaming handler `def f(req, stream)` |
| `app.listen(port)` | serves HTTP requests until shutdown, or until the system no longer reports events |
| `app.listen_tls(port, identity, password)` | the same over TLS, with a PKCS #12 identity as [`std::netx`](network.md#many-connections) takes it |

## Streaming requests and responses

Streaming handlers receive `(req, stream)` without buffering the entire body or response in memory. Reuse a caller-owned bounded buffer (for example 4 KiB) with `stream.read(buf)`, which returns `{ count, status }` (`0` Ok, `1` Done, `2` TooLarge, `3` Invalid, `4` Expired, `5` Closed) for both `Content-Length` and chunked request bodies. Responses stream via `stream.begin_sized(code, content_type, length)` or `stream.begin(code, content_type)` (chunked), `stream.write(chunk)`, and `stream.finish()`. `stream.is_chunked()` and `stream.total_bytes()` report framing and transferred byte count. `web.stream_from(bytes, max_body)` constructs an in-memory stream for tests. A streaming handler has its worker to itself, and other clients of that worker wait until it returns. A read or write that has to wait beyond `app.timeout`, counted from the start of the handler, ends then, whoever else is waiting: the read with `4`, the write with `false`. After a part of a response could not be sent, every later write is `false` and the connection ends with the handler. SIGINT and SIGTERM end such a wait at once, the read with `5`, and the server ends after the handler has answered. See [examples/edition/storage.ery](../../examples/edition/storage.ery).

## Single-worker and supervised concurrency

Without other limits there are 48 connections (default `workers = 1`), each with 8,192 bytes for a request and 8,192 for a response. Connection limits configured via `app.connections(n)` represent the global target divided across workers (`ceil(n / workers)` up to 1,024 per worker); each worker allocates a decoupled active-buffer pool bounded to stay within Erydan's per-process heap limit (`HEAP_CELLS`). The server resumes header parsing across reads and keeps a completed header while waiting for a buffered body. The active pool reserves 21 words of 64 bits per buffer pair for that state, and the number of pairs takes them into account. A request that is too long is 413 or 431, a malformed one 400, and a response that is too long 500. A client that sends or reads nothing for the timeout loses its place. The time that a handler takes is not counted against the clients that wait for it. While every place is taken, new clients wait at the listener.

**A client that sends `Expect: 100-continue` is told to go on** once its body is about to be read: when the head is there, the body fits the buffer and no byte of it has come, or at the first `stream.read` that has to wait for it. So a handler or `app.before` that refuses a body longer than the buffer does so before it is sent, as 413 does. A body that fits the buffer is asked for before its route is looked up. Nothing is sent to a client of HTTP/1.0, or once a streaming handler has begun its response.

**A connection of HTTP/1.0 ends after its response**, also if the client asked for `keep-alive`, and the response says so. A response that a handler begins with `stream.begin` has no chunks there and ends with the connection.

Requests that come together on one connection are answered together, in their order. **A body that no handler reads ends the connection** once the response is sent if it is in chunks, longer than the buffer or left by a streaming handler. One that is there whole is passed over, as for a route that does not exist, and the connection stays. What comes behind such a body, or behind the body that a streaming handler reads, is not taken for a request, and `Connection: close` or the end of the connection says so. If the responses before that of a streaming handler cannot be sent in time, the connection ends without it. With more than 500,000 bytes of `input` and `output` together, a streaming handler may get only the first part of a body, 200,000 bytes or more, and then status `5`.

If the event wait fails, the worker closes its listener and active connections, writes `server event wait failed` to standard error, and the listen call returns 3. Empty waits and interrupted waits continue as usual.

The system can also refuse to change what a socket is watched for. A connection is then closed, since nothing would tell the server about it any more, and the others go on. A listener that cannot be watched again, after every place was taken, is tried again at most once in 250 ms. After ten refusals in a row, or if a listener with every place taken cannot be left alone, the worker closes everything, writes `server event registration failed` to standard error, and the listen call returns 3. A server that is ending closes its listener instead, answers what it has begun and returns 0.

With `app.workers(n)` where `n > 1`, a POSIX pre-fork supervisor binds the listener once and forks `n` independent worker processes before initializing TLS (`Security.framework`/`CoreFoundation`) or event loops (`kqueue`/`epoll`). Each worker owns independent `std::netx` state, memory, event loop, and TLS context, and monitors a non-blocking control pipe so workers exit automatically if the supervisor dies unexpectedly. Application state is **process-local** and never shared between workers. A handler trap kills only that worker process, never the entire supervised service: the supervisor logs the worker exit status/signal, applies exponential backoff (`100 ms` to `2,000 ms`), and restarts up to 5 times per 10-second window before stopping with a non-zero status to prevent restart loops. **In-flight requests on a crashing worker do not survive worker death.** On `SIGINT` or `SIGTERM`, the supervisor stops accepting new connections, signals workers over their control pipes and `SIGTERM`, waits up to the bounded drain deadline, kills stragglers, reaps all children, and exits cleanly with status 0. On `x86_64-linux` a server with `app.listen` is native code. One with `app.listen_tls` needs the C backend, which is taken unless `--backend native` is named, and that refuses it with E504.

## Handler blocks and state

In the [2027 edition](edition.md#2027) a route can be a block where it is registered. The name after `do` is the request, and the block gives the response as a handler does.

```erydan
use web

def main()
    seen = own(UInt, 1)
    app = web.server()
    app.get("/count") do req
        seen[0] += 1
        web.json(n: seen[0])
    end
    app.listen(8080)
end
```

* **The block sees what `main` holds** where the server listens, which is how requests share state. [examples/edition/stock.ery](../../examples/edition/stock.ery) keeps a [map](memory.md#arrays-of-structs-lists-and-maps).
* **The rules of a loop hold.** A block is run for each request, so it cannot move an owner that is outside of it (E226). What it makes itself is released when it answers.
* **Every way through it answers** (E245). `return` answers from the middle, and `break` and `continue` need a loop of their own (E248), also where `listen` stands in a loop.
* **A block cannot listen** (E245).
* **The state is in memory and in one process.** It is lost when the server ends. Workers are processes, so a server with a block cannot set `workers` (E245).
* **Requests are served one at a time**, each to its end, so a block needs no lock.
* A route with a block cannot be a streaming one.
