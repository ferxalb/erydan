# ADR 042 · Accepted

[Arrays of structs](../language/memory.md#arrays-of-structs-lists-and-maps) are a struct that owns one buffer for each field. They are part of the [2027 edition](041-edition-2027.md).

## Context

A backend keeps rows. Elements of EryIR are integers and `bool`. Elements that are structs would need offsets and strides in the validator, in the interpreter, in three backends and in the witness.

## Decision

* **Columns, not elements of a new kind.** The frontend makes a struct with `len` and a buffer for each field. Everything after it sees a struct that owns buffers, so EryIR stays at its version and the trusted parts do not change.
* **A row is a value.** `t[i]` makes a struct from the columns, and `t[i] = v` stores its fields. An index is checked by each buffer, and no buffer can be replaced, so all have the length that `len` says.
* **Zeroed memory is a row.** Fields are integers, `bool`, Text or an enum with a variant 0.

## Consequences

* A column is a buffer: it is summed or lent as any other, without copying.
* A table is passed by `move`, as every struct with buffers. A function cannot borrow a whole table.
* A row has no buffer or struct, and at most 14 columns. Each counts its elements against the memory of the program.
* Rows that lie together in memory, slices of rows and Text without a bound need elements that are structs in EryIR. That is a new version of EryIR and an ADR of its own.

## Lists, maps, Text and state

* **A table has a count.** `len` is a buffer that holds how many rows there are, how many fit and the state of the index. So `list` and `map` are the same table with no rows, and there is one structure to learn and to verify.
* **Keys are found by `std::core`,** in Erydan: an index of open addresses that a search brings up to date. A write of a key or a removal marks it stale.
* **Text is 128 bytes of the row.** Rows keep one size, and nothing is allocated by storing one.
* **State is shared by scope, not by reference.** A handler block is compiled into the loop of the server, in the function that holds the state. EryIR has no reference to a struct, and needs none for this. Shared memory between workers is not given.
