# ADR 037 · Accepted

Makes the loops of native code for x86-64 shorter: a loop over bytes goes sixteen at a time, a loop keeps the element that its next turn reads, and a division by a constant takes one instruction less. Contract: [native backend](../internals/native.md#shorter-loops). Extends [ADR 022](022-checked-optimization.md). The language, EryIR, the public interface, the schemas, the diagnostics, emitted C and code for ARM64 do not change.

## Context

A loop that takes a byte of a slice, chooses what becomes of it and adds to a sum had a branch for each choice and one byte in each turn. What `std::text` has as [operations on many bytes](027-bulk-bytes.md) is fast, but each is one fixed sequence that the witness knows by heart. A program with a choice of its own gained nothing.

The witness follows terms, and a choice between two values has no short normal form among them. Rules for each way to write a choice would grow with every program.

## Decisions

**A turn that depends on one byte has 256 cases, and all of them are looked at.** The generator runs a turn for each byte and gets a table for the byte that is written and one for each sum. If a loop also carries one live `bool` slot whose next value depends only on the current byte (such as word counting in `words.ery`), the generator and the witness each evaluate all 512 `(prev, byte)` cases instead, keeping the byte writes independent of `prev`, the next state in `xmm11`, the 1-bit carry in `xmm12`, up to three sums in `xmm13..xmm15`, and up to seven constants in `xmm4..xmm10`. The witness runs the turn in EryIR by itself, runs the code for the same cases, and compares. There is no rule about comparisons, ranges or conversions in it, nothing to be incomplete, and no fixed sequence. That the sixteen lanes do not mix (and that the carry moves only one lane right via `pslldq`/`psrldq` and `por`) follows from the few operations that the code may use.

**The code is made from the tables and not from the program.** A table is the byte or 0, with up to eight ranges of bytes that hold a constant, the byte with something added, or a constant minus the byte (`k - c`). Constants use whichever `xmm` registers the sums leave free below `xmm15` (eight with four sums, up to twelve with none, or up to seven when a `bool` state uses `xmm11` and `xmm12`). For a stateful sum that equals `next_state` on either `prev == 0` or `prev == 1` and 0 otherwise, the generator computes it directly from `X_NEXT` and the shifted mask without re-encoding the table. So two ways to write one thing give the same code, and what cannot be said like that stays a loop of single bytes.

**The loop stays as it is.** The wide code stands before it, makes as many whole sixteens as there are and leaves the counter and the sums as those turns would have. The loop does the rest and has every trap. So the first trap, its code and its span cannot change, and a function that is refused is made again without the wide code as before.

**No trap is possible in the wide code, by one check at its beginning.** The counter, the length and every sum are below 2^55, or nothing is wide. A turn adds at most 255, so no sum reaches 2^64. A variable that is neither, but that a turn adds to for a value of its own, could be of any size, so a loop with one is not wide, whatever the byte. A turn that could trap for any of the 256 bytes, such as one with `c + 1u8`, is not taken, even if the data never has that byte.

**What holds at the head of the loop is not shown again.** Whatever a claim says of the head holds whenever the program comes there, and the wide code ends in a state in which it does. The witness compares the way to the head with the registers as they were before that code, and lets nobody count on the one general register that it uses. A claim about a place that the turns would have to keep up, as a [division that is already done](022-checked-optimization.md) or a kept element, excludes wide code.

**Only what every x86-64 processor has.** The operations are those of SSE2. Nothing asks what the processor is, and there is one version of the code.

**An element is kept by a claim of its own.** A fact on an edge can say that a register has an element, but not make the first turn have it. So a claim names the block before the loop, which reads the element once more than the program does. The witness lets that read through only if the storage exists there and the index is below its length, and shows on every way into the loop that the register has the element.

**A divisor with a multiplier of 65 bits is one of 64 for `x + 1`.** Where rounding up is too much, rounding down is enough for the next number. `x * m + m` needs an addition and a carry where the longer multiplier needs a subtraction, a shift and an addition. The witness finds the divisor from the multiplier with a bound of its own.

## Consequences

The witness grew by a small interpreter of turns and the meaning of fourteen operations on vectors (including `por`, `pslldq` by 1 and `psrldq` by 15 for a 1-bit `bool` state). What it trusts did not grow: it takes both from the text of EryIR and the code.

The two interpreters of a turn, that of the generator and that of the witness, are two implementations as the rules of the repository ask, and have to be kept so.

Loops whose state depends on the previous state (such as parity toggles), loops that remember more than one bit or depend on the byte before directly as a byte value, elements of more than a byte, and loops that end early are not covered. Two-slice loops that read `src[i]` and unconditionally write `dst[i]` (with optional `u64` sums) are handled separately by `native/x64/wide_two.c` and independently checked by `check/wide_two.c`, guarded by `dst <= src || dst - src >= 16` and both slice lengths. For word counting over `std::text`, `text::count_words` remains available as a dedicated bulk operation alongside widened simple `bool`-state loops.
