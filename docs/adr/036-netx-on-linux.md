# ADR 036 · Accepted

Native programs for `x86_64-linux` have `std::netx`, by an archive of their own that needs no C library. They have no TLS. [ADR 043](043-names-on-linux.md) later gave them names of hosts. Extends [ADR 030](030-darwin-native-core.md), which did the same for macOS with libSystem. How it is built and checked: [native backend](../internals/native.md#stdnetx-on-linux).

## Context

A native program for Linux is a static file whose entry is Erydan's own. No C library is initialized, no loader runs, and the file has no writable memory. The runtime of `std::netx` in runtime/netx needs a C library for `errno`, memory, text, names of hosts and TLS. Linked statically with one it is 6.5 MB and still loads shared libraries to look a name up. Linked dynamically it needs a loader, writable tables of addresses and the libraries of the host. Either gives up what the [security model](../security-model.md#native-code) says of native code on Linux.

## Decision

* **The same runtime, compiled a second time.** The table of sockets, the events, the limits and the supervisor of workers are the files that macOS and the interpreter use. One new file, runtime/netx/netx_linux.c, has the functions that they take from the system, over calls of the kernel. There is no second implementation of what `std::netx` means.
* **No names of hosts and no TLS.** Both would be a resolver and a library for TLS of our own, or somebody else's in the file. What `main` can reach of them is E504. A host that turns out to be a name as the program runs is `Failed`, as TLS already is wherever there is none. A name given to a listener or a connection is not known before, and to refuse every connection for it would refuse clients that use addresses.
* **An explicit backend is final, and the choice without one keeps what programs do.** `--backend native` never becomes C. Without a backend named, a program is native if it can only need addresses that its source states, and C with a note if not. So no program that worked by looking a name up stops doing so.
* **`open` and `open_tls` of a server are apart**, so that one without TLS does not reach the settings of TLS.
* **The witness shows more of the linked file and trusts one more thing.** A file with the runtime has code besides that of the object and memory that is written. What is required of it is a list of its own, and a program without `std::netx` is held to the old one, unchanged. The code of the archive is trusted as the compiler that made it is.

## Consequences

* A server without TLS needs no C compiler on Linux, and its file runs without anything of the host but the kernel.
* The boundary of trust is wider by the archive, as it is on macOS.
* A name that the runtime takes from the C library for the first time does not link until netx_linux.c has it, so the omission is noticed when a program is built.
* A native program asks the kernel for the time where a C library reads it from memory that the kernel shares. That costs about 0.1 µs each time. The code that would avoid it is not in the file, so the witness could not account for it.

## Not chosen

* **A C library in the file**, static or not, for the reasons above.
* **C for these programs, named or not.** That is what there was. It needs a compiler where programs are built, and has no witness.
* **A resolver of our own.** It reads files of the host and speaks another protocol to servers that those name. That is a decision for itself.
