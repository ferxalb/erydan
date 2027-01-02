# ADR 031 · Accepted

Parts of Erydan are written in Erydan, beginning with two of the driver: SHA-256 and the archive of a library. What is written in which language: [architecture](../architecture.md#what-is-written-in-erydan). Extends [ADR 011](011-foundation.md), whose requirement stays: a build starts from a C17 compiler and CMake, and from nothing else. On macOS [ADR 035](035-build-engine.md) no longer needs CMake.

## Context

The standard library was the only part of the product in Erydan. A part of the compiler or the driver in Erydan has to become machine code before there is an Erydan to make it. A stored binary or stored generated C would be a second form of the source that somebody has to trust and keep in step.

## Decision

* **The build makes it, in one pass.** The compiler is a C library without the driver. `stage` (tooling/stage.c) links with it, reads the Erydan source and writes C into the build directory, and the driver is compiled with that. No generated file is in the repository.
* **By way of C, for every host.** The native backend had no libraries for ARM64 then, and the C backend covers all hosts. Since 0.16.1 a host with macOS on ARM64 makes its parts as machine code, like x86-64, and `-DERYDAN_C_PARTS=ON` stays the way by C.
* **`emit_c_part` in place of a `main`.** It writes the public functions of the root module as `erydan_NAME`, for unsigned integers and slices of them, and only what they need. It refuses a program that uses the host. Every part keeps to these types, on every host, or the hosts that make their parts by way of C cannot be built. A choice such as the machine of an object is a `u8` that is 0 or 1, and the part refuses any other value.
* **A trap ends the process.** This differs from a [library](../language/library.md), where it is a value. So only code that is shown by tests to have no trap may be used so.
* **One copy.** The C implementation is gone. tooling/erydan/sha256.ery serves the driver and the tool `digest`. What stays in C beside such a part is the call and the memory for its result.

## Extension in 0.15.0: machine code

On x86_64 Linux and macOS `stage` makes of each part an object with `emit_library`, which the witness accepts or the build fails, and a header. No C of the part is written or compiled. `-DERYDAN_C_PARTS=ON` and every other host keep the C.

* The entries are those of a [library](../language/library.md), so they are named `ery_` and not `erydan_`, and a trap is a value. The driver ends the process on one, so both builds behave alike (tooling/erydan/part.h).
* An entry takes at most 1,048,576 elements of a slice. So SHA-256 is fed in pieces, and the archiver sees the first and last piece of an object, which hold all that it reads, while C copies the object.
* `stage` links the compiler alone and never a part, so nothing depends on itself.

## Extension in 0.16.0

The meaning of a command line (command.ery) is a part too, and the [WebAssembly backend](032-portable-modules.md) is the first of the compiler, as a library that `stage` does not link. The C that command.ery took the place of is the reference of its suite, and nowhere else.

## Extension in 0.0.1: parts of the native backend

The encoder of x86-64 instructions and the ELF64 relocatable object and static executable writers are the first parts of what `stage` itself is linked with. Each exists twice:

* x86-64 encoder: `native/x64/form.c`, and `tooling/erydan/x64_form.ery` behind `native/x64/form_part.c`.
* ELF64 static executable (`--no-linker`): `native/image.c`, and `tooling/erydan/elf_image.ery` behind `native/image_part.c`.
* ELF64 relocatable object: `native/elf.c`, and `tooling/erydan/elf_object.ery` behind `native/elf_part.c`.

Rules:

* The library `ery` has the C references, and `stage` links it. `stage` builds the Erydan parts, and the library `ery_self`, which only the driver links, links those parts in place of the C references. All other sources are shared object files, so the graph has no cycle and starts from a C compiler.
* Which implementation a program links is decided at link time. Nothing chooses at run time, and there is no fallback to C if an Erydan part refuses: the build fails.
* The C files remain as references. `form` compares `x64_form.ery` with `form.c` for every operation, register and addressing form, and has the decoder of the witness read them back. `elf_parts` compares `elf_image.ery` and `elf_object.ery` byte-for-byte with `image.c` and `elf.c`, including page boundaries, multi-batch relocations/symbols, exported symbols and text larger than `HEAP_CELLS`. It checks separately that the Erydan writers refuse a buffer that is too small. The witness checks what either wrote, as before.
* Jumps, links and the fixed sequences of many instructions stay in C, in `native/x64/encode.c`. ARM64 encoding stays in C.

The bootstrap checks each part against the bytes of the selected `stage` and
its declared sources, the command and the target. A changed input or a missing
product invokes `stage` for that part. Products are made beside their final
paths and atomically replaced only when their bytes differ. The record of a
successful generation is published after all products, and consumers wait for
that step. The record belongs to the build tree and assumes that tree is
controlled by the builder.

## Extension: Mach-O objects and the source manifest

The Mach-O relocatable object writer is the fourth part of the native backend that exists twice: `native/macho.c`, and `tooling/erydan/macho_object.ery` behind `native/macho_part.c`. The part has the sizes and offsets, the header and load commands, the relocations, the symbol records and the calls within the text, and refuses what no file can hold. The order of the symbols and the bytes of their names are C. `macho_parts` compares both byte for byte, on texts and on the object of a library that the driver writes. The witness is unchanged and has no knowledge of either writer.

The sources and parts are listed in tooling/sources.txt, which CMakeLists.txt reads and which the [build engine](035-build-engine.md) reads too.

The record of a part now covers its products as well as its inputs, so a product that was changed where it lies is made again. This shows a change and authenticates nothing.

## Extension: SHA-512 and BLAKE2b

The two hashes behind `ery update` are a part, digest64.ery with the modules sha512 and blake2b, one for each hash. The C of both is gone, and driver/digest64.c has the calls alone. Bytes go in as whole blocks, at most 1,048,576 of them at a time, and the end takes what is left. `minisign` holds the results against another tool around the ends of a block and of such a piece. At that point the curve verifier was still C.

## Extension: Ed25519 verification

`tooling/erydan/ed25519_core.ery` verifies Ed25519 signatures and imports `sha512.ery`. `tooling/erydan/ed25519.ery` exports that function for the driver part. `driver/ed25519.c` keeps the driver interface and calls the part. The input limit, strict scalar check, point decoding and signature result are the same as before. The public part returns `u32` with 0 or 1 so the generated C part can use the unsigned-only part interface on hosts without native libraries. On x86_64 Linux and macOS the entry is native code accepted by the validator and witness.

The C implementation is kept only as `tests/conformance/ed25519_reference.c`. `minisign` compares it with the Erydan part over the RFC 8032 vectors, bit changes, malformed scalars, a null pointer for an empty message and messages at and above the 1,088-byte limit. `ed25519_engines` checks the same Erydan core in the interpreter and native output against invalid scalar and point encodings. The RFC vectors and the test signer provide independent expected signatures.

## Extension: multipliers, and parts that make themselves

The multiplier that divides by a constant is the fifth part of the native backend that exists twice: `native/reciprocal.c`, and `tooling/erydan/multiplier.ery` behind `native/reciprocal_part.c`. It is the first that decides which instructions there are and not how they are written down. `reciprocal` asks both for every divisor that it tries and requires the same answer. The witness finds the divisor again from the multiplier and knows neither.

The scan that gives registers to values is the sixth: `native/scan.c`, and `tooling/erydan/registers.ery` behind `native/scan_part.c`. The wrapper hands over the values that need a place in the order in which they start, at most 256 at a time, each as six numbers, and the part keeps what each register holds between two calls in a table of the caller. It gets the numbers of the registers that are lent and nothing of the target. `scan` asks both about 40,000 random sets of intervals, requires the same places, and holds them to rules of its own: two values that live at one time never share a register, and none that a call may change holds a value across one. A table that no function has is refused, and the build ends with E505.

`self_made` links tooling/stage.c with `ery_self`, whose writers are the parts that `stage` made, and has both make every part, for each native target and as C. The bytes have to be the same, and those of the host have to be the ones that the driver is linked with. So the parts are a fixed point: a compiler that has them makes them again. This is a comparison of two makers that share the frontend, the validator, selection and the witness in C, and shows nothing about those.

## Extension: single SHA-256 and SHA-512 implementation

`tooling/erydan/sha256.ery` and `tooling/erydan/sha512.ery` are removed. `compiler/std/crypto.ery` now holds the one implementation of SHA-256 and SHA-512, exposing stack-only `sha256_state_*`, `sha256_hex` and `sha512_state_*` primitives that `revision.ery`, `digest.ery`, `digest64.ery`, `blake2b.ery` and `ed25519_core.ery` import through `std::crypto`. `stage` already compiles the standard library with every part, so no driver wrapper or C fallback changes.

## Consequences

* What `stage` is linked with cannot itself be in Erydan this way: the frontend, the validator and the C backend. For them another start is needed, and this decision makes none. The driver, and the native backend if it becomes a library of its own, can follow.
* A cross build has to run `stage` while it builds, by `CMAKE_CROSSCOMPILING_EMULATOR`. Without one it stops there.
* A mistake in the C backend can now change the driver. So each part has a suite with expectations of its own: `revision` has values of the standard and of another tool, `archive` puts the bytes together by itself, `command` has the same rules in C.
