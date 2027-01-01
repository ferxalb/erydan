# CHANGELOG

## Unreleased

- **Project templates.** `ery new NAME --template cli|web|api|tool|wasm`, and `ery init --template`. `ery templates` lists them. `api` is a JSON backend with validation, file storage, two workers and tests; it creates and reads records and cannot update or delete them. `--web` works as before. `ery init` names the files that it kept, and a kind with permissions prints them. See [templates](docs/projects.md#templates).
- **Skills for coding agents** in [`skills/`](skills/), for `npx skills add ferxalb/erydan`. See [skills](docs/projects.md#skills-for-coding-agents).
- The `README.md` of a new project names the skills.
- **Fixed: one request could end a server of `use web`.** A body longer than the buffer, for a route that does not exist or that `app.before` refuses, stopped the server with E401. One in chunks was read as the next request. Such a body now ends its connection after the response, and nobody else notices. v0.0.1 has this, so update servers that others can reach.
- **Fixed in servers of `use web`:** a full server used a whole processor while one more client waited, a client was cut off after a handler that took longer than the timeout, and a request behind the body of a streaming request got no answer and no end of the connection.
- **Fixed in servers of `use web`:** when the system refused to change what a socket is watched for, the server went on as if it had. A client then waited until the timeout, a full server never accepted again, or a whole processor was used. The connection is closed now, and a server whose listener cannot be watched ends with status 3 after a few attempts.
- **Fixed with TLS on Linux:** the mistake of one client could close the connection of another, and requests that came together could wait until the timeout.
- **Fixed in `std::netx` on Linux:** a program that waited to write to a slow reader used a whole processor. `pending_bytes` there is now what has not been sent yet.
- Servers of `use web` answer `Expect: 100-continue`. A client that asks before it sends a body, as `curl` does with large ones, no longer waits for its own time, often 1 s, and a body that is refused for its length or by `app.before` is not sent. `http::expects_continue` tells a program with a loop of its own. See [the server](docs/language/web.md#the-server).
- Requests that come together on one connection are answered with one write, about twice as many each second as before over HTTP and three times over HTTPS. See [results](benchmarks/results.md#servers-of-the-edition-on-linux).
- In the 2026 edition a variable or parameter named `bytes` can be indexed. `bytes[i]` was read as a literal of bytes there.
- On x86_64 programs that make many small buffers run faster: one of up to 512 bytes is made and released in about half the time. See [results](benchmarks/results.md#small-buffers-on-linux).
- On x86_64 loops over bytes run several times faster in native code where what a turn does follows from the byte alone, such as changing the case of a text or counting a kind of byte: they go sixteen bytes at a time. Loops that read what the turn before wrote are faster too, and so is `x / d` for some constants. No program has to change, and traps are the same. See [results](benchmarks/results.md#loops-over-bytes-on-linux).
- New example: [ewc](examples/ewc/ewc.ery), a command in Erydan that counts lines, words, characters and bytes of files or of its input.
- New examples: [a link shortener](examples/edition/shortener.ery) and [a load generator](examples/edition/load.ery).
- Archives for macOS are now built on macOS 26 and need it.
- Running `ery` or `erydan` by itself opens a getting-started screen. The [bootstrap installer](docs/installation.md#quick-install) shows download and verification progress, prints a PATH command when needed and gives the first commands to run.

## v0.0.1

First public release. The compiler uses [EryIR 14](docs/internals/ir.md).

- **Projects no longer keep builds for reuse.** `ery build`, `run` and `test` make the program again each time, so `ery build --json` reports `cache` as `miss`. The build cache of v0.0.1 had no size limit and could deliver a program that somebody else had put into `build/cache`. A build removes what it left. An output that already holds what was built is not rewritten. See [building again](docs/projects.md#building-again).
- **`erydan build`, `run`, `check` and `inspect` find the edition of a file themselves**, as `ery check FILE` did. A file of the 2026 edition no longer needs `--edition 2026` there and is not refused with E101 or E102. Classic programs and commands that name an edition give what they gave. See [editions](docs/language/edition.md#which-edition-a-file-has).
- `ery doctor` on Linux no longer reports the network runtime as `missing` where programs with `std::netx` can be built. It builds one to find out.
- **Programs with `std::netx` are native code on Linux x86_64**, servers of the 2026 edition with `app.listen` among them. They need no C compiler and no library of the host. Names of hosts and TLS stay with the C backend. `--backend native` refuses with E504 a program whose `main` can reach `netx::resolve` or a setting of TLS. A host that turns out to be a name as the program runs is `Failed`, and so is a connection with TLS. Without a backend named C is taken for all of these, with a note. See [native code on Linux](docs/language/network.md#native-code-on-linux).
- Fixed in `std::netx`, in every engine: a handle that was closed could name a later socket in the same place, which now never happens, however often the place is used, and `accept` read memory that was given back when the table of sockets grew. The place of a socket is now the low 12 bits of its handle and was the low 16, which a program with a table of its own by place has to follow. In the interpreter `accept` with nobody waiting said `Failed` and now says `Again`, as in built programs.
- Fixed in `std::netx`, in every engine: `recv_until`, `send_all_until`, `connect_until` and `handshake_until` did not end at their time while another watched socket was ready. In a server of `use web`, one upload that stopped so held its worker for as long as the client stayed, if anybody else was waiting. It is 408 at the timeout now. They no longer use the processor while others are ready, no longer end when another socket is cancelled, and leave SIGINT, SIGTERM and `cancel_all` to the next `wait`, so a server that is told to end while it reads an upload does end. On macOS `shutdown_requested()` now knows of a signal before a `wait` has given it, as on Linux.
- Classic and 2026 edition source, with type inference, modules, generics, checked integer arithmetic, owned buffers and exclusive loans.
- Reference interpreter, C and native backends, and import-free WebAssembly modules. Native artifacts pass an independent witness. See [host and target support](docs/internals/targets.md).
- Standard library for streams, files, TCP, HTTP and JSON. The web API includes typed JSON models, bounded streaming and supervised workers on supported backends.
- Fast searches and counts over bytes, with `text::count_words` and `text::find_pair` among them. See [text](docs/language/text.md).
- Self-hosted ELF64 relocatable object and static executable writers (`elf_object.ery`, `elf_image.ery`) alongside the self-hosted x86-64 encoder (`x64_form.ery`) in `ery_self`, verified byte-for-byte against their C references. See [ADR 031](docs/adr/031-erydan-in-erydan.md).
- C backend dead-variable/helper elimination (preserving all checks and first-trap order, with no variable that is only set), multi-predecessor fact-carry fix in the native backend, and strict `-Wconversion` / `-Wunused-but-set-variable` warning fixes.
- A source file may have 1,048,576 bytes, and the 64 functions and 2,048 names of one file are no longer limits of their own. See [limits](docs/language/grammar.md#limits).
- Benchmarks report peak memory in KiB and say `unmeasured` where the host gives no value, never 0.
- Project creation, formatting, tests, versioned JSON output and VS Code support. See [projects](docs/projects.md) and the [CLI reference](docs/cli.md).
- Relocatable release archives and signature-checked updates. See [installation](docs/installation.md) and the [security model](docs/security-model.md).

Erydan is experimental. Start with the [quickstarts](docs/quickstarts.md).
