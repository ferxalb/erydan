---
name: erydan-backend
description: Build HTTP and JSON backends in Erydan with `use web`, from a new project to routes, validation, snapshot storage, tests and a native server binary. Use when asked for an API, a web server or a backend in Erydan.
---

# Backends in Erydan

## Start from a project

```sh
ery new shop --template api    # JSON API with validation and a snapshot store
ery new site --template web    # routes only
cd shop
ery test
mkdir -m 700 ../shop-data       # outside the project
ERYDAN_STORE_DIR="$PWD/../shop-data" ery run   # listens on 127.0.0.1:8080
```

In the `api` project, `src/main.ery` has the routes, `src/notes.ery` the
handlers and validation, `src/store.ery` the snapshot store. Rename them to the
domain.

## A server

```erydan
use web

struct User
    ok: Bool
    name: Text
    age: Byte
end

def health(req)
    web.json(status: "ok")
end

def create(req)
    user = req.json(User)
    if not user.ok
        return web.error(422, "not a user")
    end
    web.json(201, name: user.name, age: user.age)
end

def main()
    app = web.server()
    app.workers(2)
    app.get("/health", health)
    app.post("/users", create)
    app.listen(8080)
end
```

* Routes are read when the program is compiled: at most 48, and `:name` stands
  for one part of a path, read with `req.param("name")`.
* `req.query`, `req.header`, `req.body`, `req.json(Model)`. A model is a struct
  with `ok: Bool`. Check `ok` and then your own limits.
* `web.text`, `web.html`, `web.json`, `web.status`, `web.error`, `web.redirect`.
  `res.header` adds a field.
* `app.before(f)` gives `web.next()` to go on or a response to stop there.
  `app.missing(f)` also takes the place of the 405 for a wrong method.
* The server itself answers 404, 405, 413, 431 and sends `nosniff`.

## Test without a network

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

## State and storage

* Variables of `main` do not reach handlers. Each worker is a process of its
  own: nothing in memory is shared, and a restart loses it.
* `std.store` keeps one bounded snapshot in `ERYDAN_STORE_DIR`, which all workers
  share. `src/store.ery` has records with create, read, update and delete on it.
  Keep its rules: an id is never given twice, a wrong revision is 409, and a
  store that is busy after a few tries is 503. Never repeat an `UnknownCommit`.
  Every commit writes the whole snapshot, so it suits few and small records.
  **There is no database, query or transaction over more than one snapshot.**
* `fs` only reads files and creates new ones, in one directory. It has no update
  or delete. A name made from request data must be checked first. Build it from a
  number that you parsed.

## Before others reach it

`web.server()` listens on this host only. `web.public_server()` listens on every
interface, and the project has no authentication unless you write it. Erydan is
experimental: do not offer it for production.

```sh
ery build --release
```
