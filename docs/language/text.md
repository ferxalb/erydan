# Text

`import std::text` compares, searches and joins slices of bytes and turns numbers into decimal digits and back. The module is ordinary Erydan ([source](../../compiler/std/text.ery)), but for the operation behind `put`. It has no effect, needs no permission and brings no type for strings: text is `u8[]`, as from a byte literal. None of its functions can trap.

## Comparing and searching

| Function | Gives |
| --- | --- |
| `text::equals(a, b)` | whether both have the same bytes |
| `text::starts_with(bytes, prefix)` | whether the first bytes are these. An empty prefix is one of everything |
| `text::ends_with(bytes, suffix)` | the same of the last bytes |
| `text::equals_ascii_ci(a, b)`, `text::starts_with_ascii_ci(bytes, prefix)` | the same with `A` to `Z` equal to `a` to `z`. No other byte changes |
| `text::find_byte(bytes, byte, from)` | `Found { index: u64, ok: bool }`, the first such byte at `from` or after it |
| `text::count_byte(bytes, byte, from)` | the number of occurrences of `byte` at `from` or after it |
| `text::count_words(bytes, before, from)` | how many words begin at `from` or after it. A word is a run of bytes that are not 9 to 13 or space, and `before` is the byte that stands before `from`, so a text can be counted in pieces |
| `text::find_pair(bytes, first, second, from)` | `Found`, the first place at `from` or after it with these two bytes in a row |
| `text::find_bytes(bytes, part, from)` | the same for several bytes. No bytes at all are found at `from`, or at the end if that comes first |
| `text::contains(bytes, part)` | whether they are there |
| `text::split_once(bytes, byte)` | `find_byte` from 0. What stands before and after `index` is `bytes[..index]` and `bytes[index + 1..]` |
| `text::trim_ascii(bytes)` | `Range { start: u64, end: u64 }`, the bytes without space, tab, CR and LF at both ends |

Without a match `ok` is false and `index` is the length of the bytes. Results are positions and never slices, since a function returns no slice.
If a nonempty pattern cannot fit at or after `from`, `find_bytes` decides from the lengths before scanning for a match.

## Numbers

| Function | Gives |
| --- | --- |
| `text::parse_u64(digits)` | `Number { value: u64, status: Status }` |
| `text::parse_u16(digits)` | the same, with `Overflow` over 65535. `value` is still a `u64` |
| `text::parse_i64(digits)` | `SignedNumber { value: i64, status: Status }`, with one `-` in front allowed |
| `text::format_u64(value, buffer)`, `text::format_i64(value, buffer)` | `Digits { count: u64, status: Status }`, with the digits at the start of the buffer |

| Status | Means |
| --- | --- |
| `Ok` | `value` is the number, or `count` bytes were written |
| `Invalid` | parsing only: no digits at all, or a byte that is not `0` to `9`. `value` is 0 |
| `Overflow` | parsing only: all are digits and the number does not fit. `value` is 0 |
| `Small` | formatting only: the buffer is too short. It is as it was, and `count` is how many bytes there are |

Parsing takes the whole slice: no `+`, space, separator or other base. Zeros in front are allowed. A byte that is no digit makes it `Invalid` even after a number that is too large. Formatting writes no zeros in front and needs at most 20 bytes, sign included.

## Writing

| Function | Gives |
| --- | --- |
| `text::put(buffer, at, bytes)` | whether `bytes` fit into the buffer from `at` on. If so they are there, and if not the buffer is as it was |
| `text::append(buffer, at, bytes)` | the position after them, or `len(buffer) + 1` if they do not fit |
| `text::append_byte(buffer, at, byte)`, `text::append_u64(buffer, at, value)`, `text::append_i64(buffer, at, value)` | the same for one byte and for the digits of a number |

A position over the end does not fit, so a chain of appends needs one check at its end:

```erydan
import std::io
import std::text

fn main() {
    let mut line = array(u8, 32)
    let mut at = text::append(line, 0, b"answer=")
    at = text::append_u64(line, at, 42)
    at = text::append_byte(line, at, '\n')
    if at > len(line) { return 1 }
    let done = io::write_all(line[..at])
    if done.status != io::Status::Ok { return 2 }
    0
}
```

`put` takes every `at`: one past the end does not fit, and nothing fits at the end but no bytes. The buffer is exclusive, so `bytes` may come from the same storage only as a range [shown to be disjoint](memory.md#disjoint-ranges), as in `text::put(a[..n], 0, a[n..])`. It is the way to copy many bytes: native code moves 16 at a time where a loop moves one and checks two indexes. On x86_64, `equals`, `starts_with`, `find_byte` and `count_byte` likewise lower to verified SSE2 sequences. A search costs what it looks at and nothing for the bytes that are left behind its answer, so a large buffer can be searched line by line.

## Encoding and cryptography

Both modules are pure Erydan, need no permission and never trap.

`import std::encoding` ([source](../../compiler/std/encoding.ery), `use std.encoding` in the 2026 edition):

| Function | Does |
| --- | --- |
| `encoding::is_utf8(bytes)` | returns whether `bytes` is valid UTF-8 |
| `encoding::ct_equal(a, b)` | compares equal-length slices without stopping at the first differing byte |
| `hex_encode`, `hex_decode` | RFC 4648 base16; lowercase output, accepts upper and lower input, rejects odd lengths and invalid digits |
| `base64_encode`, `base64_decode` | standard RFC 4648 base64 with `=` padding; rejects whitespace, wrong alphabet and non-zero unused pad bits |
| `base64url_encode(src, pad, dst)`, `base64url_decode` | URL-safe `-_` alphabet; decode accepts canonical padding or unpadded input, rejects partial padding and non-zero unused pad bits |
| `percent_encode`, `percent_decode(src, plus_as_space, dst)` | RFC 3986 percent coding; strict decoding with optional `+` as space |
| `html_escape` | escapes `&`, `<`, `>`, `"` and `'` for HTML text and quoted attributes |

Encoding and decoding functions return `encoding::Result { count, status }` with `Status::Ok`, `Invalid` or `Small` (where `count` holds the required output size and `dst` is left untouched).

`import std::crypto` ([source](../../compiler/std/crypto.ery), `use std.crypto` in the 2026 edition):

| Function | Standard |
| --- | --- |
| `sha256`, `sha256_new` / `sha256_update` / `sha256_final` | FIPS 180-4 SHA-256 (32-byte digest) |
| `sha256_state_init`, `sha256_state_k`, `sha256_state_blocks`, `sha256_state_finish`, `sha256_hex` | stack-only SHA-256 state primitives (`len(data) % 64 == 0`, `len(tail) >= 64`, `len(out) >= 32` or `>= 64` for hex) |
| `sha512` | FIPS 180-4 SHA-512 (64-byte digest) |
| `sha512_state_init`, `sha512_state_blocks`, `sha512_state_finish` | stack-only SHA-512 state primitives (`len(data) % 128 == 0`, `len(tail) < 128`, `len(out) >= 64`) |
| `hmac_sha256`, `hmac_sha512` | RFC 2104 / RFC 4231 keyed MAC |
| `hkdf_sha256_extract`, `hkdf_sha256_expand` | RFC 5869 key derivation (up to `255 * 32` bytes) |
| `pbkdf2_hmac_sha256` | RFC 2898 / RFC 6070 password derivation (`iterations >= 1`, `len(dk_out) >= 1`) |

They return `crypto::Status` (`Ok`, `Invalid` or `Small`). The language provides no randomness source yet; callers must supply keys, salts and nonces explicitly.
