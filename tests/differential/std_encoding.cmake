# Differential tests for std::encoding across interpreter, C and native backends.
cmake_minimum_required(VERSION 4.5)
include("${CMAKE_CURRENT_LIST_DIR}/common.cmake")
set(work "${CMAKE_CURRENT_BINARY_DIR}/std-encoding")
file(REMOVE_RECURSE "${work}")
file(MAKE_DIRECTORY "${work}")

file(WRITE "${work}/enc.ery" [=[
import std::encoding
import std::io
import std::text

fn eq(a: u8[], b: u8[]) -> bool {
    text::equals(a, b)
}

fn check_b64(src: u8[], want: u8[]) -> bool {
    let mut out = own(u8, 64)
    let r = encoding::base64_encode(src, out)
    if r.status != encoding::Status::Ok || !eq(out[..r.count], want) { return false }
    let mut dec = own(u8, 64)
    let d = encoding::base64_decode(want, dec)
    if d.status != encoding::Status::Ok || !eq(dec[..d.count], src) { return false }
    if r.count > 0 {
        let short = encoding::base64_encode(src, out[..r.count - 1])
        if short.status != encoding::Status::Small || short.count != r.count { return false }
    }
    true
}

fn main() -> u64 {
    let mut out = own(u8, 128)
    let mut dec = own(u8, 128)
    let u_ok = [0xc3u8, 0xa9u8]
    let u_ov = [0xc0u8, 0xafu8]
    let u_sr = [0xedu8, 0xa0u8, 0x80u8]
    let u_hi = [0xf4u8, 0x90u8, 0x80u8, 0x80u8]
    let u_tr = [0xc3u8]
    let hx_in = [0x00u8, 0x0fu8, 0xa5u8, 0xffu8]
    let hx_sm = [0xabu8, 0xcdu8]
    if !encoding::is_utf8(b"") { return 1 }
    if !encoding::is_utf8(b"hello") { return 2 }
    if !encoding::is_utf8(u_ok) { return 3 }
    if encoding::is_utf8(u_ov) { return 4 }
    if encoding::is_utf8(u_sr) { return 5 }
    if encoding::is_utf8(u_hi) { return 6 }
    if encoding::is_utf8(u_tr) { return 7 }
    if !encoding::ct_equal(b"secret", b"secret") { return 8 }
    if encoding::ct_equal(b"secret", b"secrex") { return 9 }
    if encoding::ct_equal(b"secret", b"secre") { return 10 }
    if !encoding::ct_equal(b"", b"") { return 11 }
    let hr = encoding::hex_encode(hx_in, out)
    if hr.status != encoding::Status::Ok || !eq(out[..hr.count], b"000fa5ff") { return 12 }
    let hs = encoding::hex_encode(hx_sm, out[..3])
    if hs.status != encoding::Status::Small || hs.count != 4 { return 13 }
    let hd = encoding::hex_decode(b"000Fa5fF", dec)
    if hd.status != encoding::Status::Ok || !eq(dec[..hd.count], hx_in) { return 14 }
    if encoding::hex_decode(b"abc", dec).status != encoding::Status::Invalid { return 15 }
    if encoding::hex_decode(b"zz", dec).status != encoding::Status::Invalid { return 16 }
    if encoding::hex_decode(b"abcd", dec[..1]).status != encoding::Status::Small { return 17 }
    if !check_b64(b"", b"") { return 20 }
    if !check_b64(b"f", b"Zg==") { return 21 }
    if !check_b64(b"fo", b"Zm8=") { return 22 }
    if !check_b64(b"foo", b"Zm9v") { return 23 }
    if !check_b64(b"foob", b"Zm9vYg==") { return 24 }
    if !check_b64(b"fooba", b"Zm9vYmE=") { return 25 }
    if !check_b64(b"foobar", b"Zm9vYmFy") { return 26 }
    let mut b64s = [0xfbu8, 0xffu8, 0xfeu8]
    let u1 = encoding::base64url_encode(b64s, false, out)
    if u1.status != encoding::Status::Ok || !eq(out[..u1.count], b"-__-") { return 27 }
    let ud1 = encoding::base64url_decode(b"-__-", dec)
    if ud1.status != encoding::Status::Ok || !eq(dec[..ud1.count], b64s) { return 28 }
    let u2 = encoding::base64url_encode(b64s[..2], false, out)
    if u2.status != encoding::Status::Ok || !eq(out[..u2.count], b"-_8") { return 29 }
    let ud2 = encoding::base64url_decode(b"-_8", dec)
    if ud2.status != encoding::Status::Ok || !eq(dec[..ud2.count], b64s[..2]) { return 30 }
    let u3 = encoding::base64url_encode(b64s[..2], true, out)
    if u3.status != encoding::Status::Ok || !eq(out[..u3.count], b"-_8=") { return 31 }
    let ud3 = encoding::base64url_decode(b"-_8=", dec)
    if ud3.status != encoding::Status::Ok || !eq(dec[..ud3.count], b64s[..2]) { return 32 }
    if encoding::base64_decode(b"Zm9vYh==", dec).status != encoding::Status::Invalid { return 33 }
    if encoding::base64_decode(b"Zm9vYmF=", dec).status != encoding::Status::Invalid { return 34 }
    if encoding::base64_decode(b"Zm9", dec).status != encoding::Status::Invalid { return 35 }
    if encoding::base64_decode(b"-__-", dec).status != encoding::Status::Invalid { return 36 }
    if encoding::base64url_decode(b"+//+", dec).status != encoding::Status::Invalid { return 37 }
    if encoding::base64url_decode(b"a", dec).status != encoding::Status::Invalid { return 38 }
    if encoding::base64url_decode(b"Zg=", dec).status != encoding::Status::Invalid { return 39 }
    if encoding::base64url_decode(b"Zg==", dec).status != encoding::Status::Ok { return 40 }
    let pe = encoding::percent_encode(b"aZ0-._~ /?=&%", out)
    if pe.status != encoding::Status::Ok || !eq(out[..pe.count], b"aZ0-._~%20%2F%3F%3D%26%25") { return 41 }
    let pd = encoding::percent_decode(b"hello+world%21%2f", true, dec)
    if pd.status != encoding::Status::Ok || !eq(dec[..pd.count], b"hello world!/") { return 42 }
    let pd2 = encoding::percent_decode(b"a+b%20c", false, dec)
    if pd2.status != encoding::Status::Ok || !eq(dec[..pd2.count], b"a+b c") { return 43 }
    if encoding::percent_decode(b"abc%2", false, dec).status != encoding::Status::Invalid { return 44 }
    if encoding::percent_decode(b"%2G", false, dec).status != encoding::Status::Invalid { return 45 }
    let pds = encoding::percent_decode(b"ab%20cd", false, dec[..4])
    if pds.status != encoding::Status::Small || pds.count != 5 { return 46 }
    let hsrc = [0x3cu8, 0x61u8, 0x20u8, 0x26u8, 0x20u8, 0x22u8, 0x27u8, 0x3eu8]
    let he = encoding::html_escape(hsrc, out)
    if he.status != encoding::Status::Ok || !eq(out[..he.count], b"&lt;a &amp; &quot;&#39;&gt;") { return 47 }
    let hes = encoding::html_escape(b"<b>", out[..8])
    if hes.status != encoding::Status::Small || hes.count != 9 { return 48 }
    if io::write_all(b"OK\n").status != io::Status::Ok { return 49 }
    0
}
]=])

set(ways run)
if(native)
  expect(0 "^$" build "${work}/enc.ery" --backend c --app --out "${work}/enc-c")
  list(APPEND ways c)
endif()
if(direct)
  expect(0 "^$" build "${work}/enc.ery" ${direct_to} --app --out "${work}/enc-made")
  list(APPEND ways made)
endif()
set(run "${cli}" run "${work}/enc.ery" --app)
set(c "${work}/enc-c")
set(made "${work}/enc-made")
foreach(way IN LISTS ways)
  execute_process(COMMAND ${${way}} TIMEOUT 30 RESULT_VARIABLE rc OUTPUT_VARIABLE got ERROR_VARIABLE err)
  if(NOT rc STREQUAL "0" OR NOT got STREQUAL "OK\n" OR err)
    message(FATAL_ERROR "${way}: std_encoding failed (${rc}): ${got}${err}")
  endif()
endforeach()

# Edition 2026 import smoke test.
file(WRITE "${work}/enc26.ery" [=[
use std.encoding
if encoding.is_utf8("ok")
    print("26")
end
]=])
execute_process(COMMAND "${cli}" run "${work}/enc26.ery" TIMEOUT 30 RESULT_VARIABLE rc OUTPUT_VARIABLE got ERROR_VARIABLE err)
if(NOT rc STREQUAL "0" OR NOT got STREQUAL "26\n" OR err)
  message(FATAL_ERROR "edition 2026 encoding failed (${rc}): ${got}${err}")
endif()
