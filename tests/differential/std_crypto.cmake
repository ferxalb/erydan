# Differential tests for std::crypto against FIPS 180-4, RFC 4231, RFC 5869
# and RFC 2898 / RFC 6070 mathematical definitions.
cmake_minimum_required(VERSION 4.5)
include("${CMAKE_CURRENT_LIST_DIR}/common.cmake")
set(work "${CMAKE_CURRENT_BINARY_DIR}/std-crypto")
file(REMOVE_RECURSE "${work}")
file(MAKE_DIRECTORY "${work}")

file(WRITE "${work}/crypto.ery" [=[
import std::crypto
import std::encoding
import std::io
import std::text

fn eq_hex(bytes: u8[], want_hex: u8[]) -> bool {
    let mut got = own(u8, 256)
    let r = encoding::hex_encode(bytes, got)
    r.status == encoding::Status::Ok && text::equals(got[..r.count], want_hex)
}

fn fill_bytes(out: mut u8[], v: u8) {
    let mut i = 0
    while i < len(out) {
        out[i] = v
        i = i + 1
    }
}

fn test_sha256() -> u64 {
    let mut d32 = own(u8, 32)
    if crypto::sha256(b"", d32[..31]) != crypto::Status::Small { return 1 }
    if crypto::sha256(b"", d32) != crypto::Status::Ok { return 2 }
    if !eq_hex(d32, b"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") { return 3 }
    if crypto::sha256(b"abc", d32) != crypto::Status::Ok { return 4 }
    if !eq_hex(d32, b"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") { return 5 }
    if crypto::sha256(b"abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", d32) != crypto::Status::Ok { return 6 }
    if !eq_hex(d32, b"248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1") { return 7 }
    let mut st = crypto::sha256_new()
    st = crypto::sha256_update(move(st), b"abcdbcdecdefdefgefgh")
    st = crypto::sha256_update(move(st), b"fghighijhijkijkljklmklmnlmnomnopnopq")
    if crypto::sha256_final(move(st), d32) != crypto::Status::Ok { return 8 }
    if !eq_hex(d32, b"248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1") { return 9 }
    0
}

fn test_sha512() -> u64 {
    let mut d64 = own(u8, 64)
    if crypto::sha512(b"", d64[..63]) != crypto::Status::Small { return 10 }
    if crypto::sha512(b"", d64) != crypto::Status::Ok { return 11 }
    if !eq_hex(d64, b"cf83e1357eefb8bdf1542850d66d8007d620e4050b5715dc83f4a921d36ce9ce47d0d13c5d85f2b0ff8318d2877eec2f63b931bd47417a81a538327af927da3e") { return 12 }
    if crypto::sha512(b"abc", d64) != crypto::Status::Ok { return 13 }
    if !eq_hex(d64, b"ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f") { return 14 }
    0
}

fn test_hmac() -> u64 {
    let mut d32 = own(u8, 32)
    let mut d64 = own(u8, 64)
    if crypto::hmac_sha256(b"Jefe", b"what do ya want for nothing?", d32) != crypto::Status::Ok { return 15 }
    if !eq_hex(d32, b"5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843") { return 16 }
    if crypto::hmac_sha512(b"Jefe", b"what do ya want for nothing?", d64) != crypto::Status::Ok { return 17 }
    if !eq_hex(d64, b"164b7a7bfcf819e2e395fbe73b56e0a387bd64222e831fd610270cd7ea2505549758bf75c05a994a6d034f65f8f0e6fdcaeab1a34d4a6b4b636e070a38bce737") { return 18 }
    let mut big_key = own(u8, 131)
    fill_bytes(big_key, 0xaau8)
    if crypto::hmac_sha256(big_key, b"Test Using Larger Than Block-Size Key - Hash Key First", d32) != crypto::Status::Ok { return 19 }
    if !eq_hex(d32, b"60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54") { return 20 }
    if crypto::hmac_sha512(big_key, b"Test Using Larger Than Block-Size Key - Hash Key First", d64) != crypto::Status::Ok { return 21 }
    if !eq_hex(d64, b"80b24263c7c1a3ebb71493c1dd7be8b49b46d1f41b4aeec1121b013783f8f3526b56d037e05f2598bd0fd2215d6a1e5295e64f73f63f0aec8b915a985d786598") { return 22 }
    0
}

fn test_hkdf() -> u64 {
    let mut ikm = own(u8, 22)
    fill_bytes(ikm, 0x0bu8)
    let salt = [0x00u8, 0x01u8, 0x02u8, 0x03u8, 0x04u8, 0x05u8, 0x06u8, 0x07u8, 0x08u8, 0x09u8, 0x0au8, 0x0bu8, 0x0cu8]
    let info = [0xf0u8, 0xf1u8, 0xf2u8, 0xf3u8, 0xf4u8, 0xf5u8, 0xf6u8, 0xf7u8, 0xf8u8, 0xf9u8]
    let mut prk = own(u8, 32)
    let mut okm = own(u8, 42)
    if crypto::hkdf_sha256_extract(salt, ikm, prk) != crypto::Status::Ok { return 23 }
    if !eq_hex(prk, b"077709362c2e32df0ddc3f0dc47bba6390b6c73bb50f9c3122ec844ad7c2b3e5") { return 24 }
    if crypto::hkdf_sha256_expand(prk, info, okm) != crypto::Status::Ok { return 25 }
    if !eq_hex(okm, b"3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865") { return 26 }
    let mut tb = own(u8, 8161)
    if crypto::hkdf_sha256_expand(prk, info, tb) != crypto::Status::Invalid { return 27 }
    0
}

fn test_pbkdf2() -> u64 {
    let mut dk1 = own(u8, 32)
    let mut dk2 = own(u8, 32)
    let mut u1 = own(u8, 32)
    let mut u2 = own(u8, 32)
    let salt_ctr = [0x73u8, 0x61u8, 0x6cu8, 0x74u8, 0x00u8, 0x00u8, 0x00u8, 0x01u8]
    if crypto::pbkdf2_hmac_sha256(b"password", b"salt", 0, dk1) != crypto::Status::Invalid { return 28 }
    if crypto::pbkdf2_hmac_sha256(b"password", b"salt", 1, dk1[..0]) != crypto::Status::Invalid { return 29 }
    if crypto::pbkdf2_hmac_sha256(b"password", b"salt", 1, dk1) != crypto::Status::Ok { return 30 }
    if crypto::hmac_sha256(b"password", salt_ctr, u1) != crypto::Status::Ok { return 31 }
    if !encoding::ct_equal(dk1, u1) { return 32 }
    if crypto::pbkdf2_hmac_sha256(b"password", b"salt", 2, dk2) != crypto::Status::Ok { return 33 }
    if crypto::hmac_sha256(b"password", u1, u2) != crypto::Status::Ok { return 34 }
    let mut i = 0
    while i < 32 {
        if dk2[i] != (u1[i] ^ u2[i]) { return 35 }
        i = i + 1
    }
    0
}

fn test_state_api() -> u64 {
    let mut s = array(u32, 8)
    let mut k = array(u32, 64)
    let mut tail = array(u8, 64)
    let mut d32 = own(u8, 32)
    let mut hex64 = own(u8, 64)
    let mut s64 = array(u64, 8)
    let mut d64 = own(u8, 64)
    let mut bad63 = own(u8, 63)
    let mut bad127 = own(u8, 127)
    let mut bad128 = own(u8, 128)
    let msg = b"abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"
    let mut long256 = own(u8, 67)
    let mut i = 0
    while i < 67 {
        long256[i] = 97u8
        i = i + 1
    }
    if crypto::sha256_state_init(s[..7]) != crypto::Status::Small { return 36 }
    if crypto::sha256_state_k(k[..63]) != crypto::Status::Small { return 37 }
    if crypto::sha256_state_init(s) != crypto::Status::Ok { return 38 }
    if crypto::sha256_state_k(k) != crypto::Status::Ok { return 39 }
    if crypto::sha256_state_blocks(s[..7], b"", k) != crypto::Status::Small { return 40 }
    if crypto::sha256_state_blocks(s, b"", k[..63]) != crypto::Status::Small { return 41 }
    if crypto::sha256_state_blocks(s, bad63, k) != crypto::Status::Invalid { return 42 }
    if crypto::sha256_state_blocks(s, long256[..65], k) != crypto::Status::Invalid { return 43 }
    if crypto::sha256_state_blocks(s, b"", k) != crypto::Status::Ok { return 44 }
    if crypto::sha256_state_finish(s[..7], tail, 0, k, d32) != crypto::Status::Small { return 45 }
    if crypto::sha256_state_finish(s, tail[..63], 0, k, d32) != crypto::Status::Small { return 46 }
    if crypto::sha256_state_finish(s, tail, 0, k[..63], d32) != crypto::Status::Small { return 47 }
    if crypto::sha256_state_finish(s, tail, 0, k, d32[..31]) != crypto::Status::Small { return 48 }
    if crypto::sha256_state_finish(s, tail, 0, k, d32) != crypto::Status::Ok { return 49 }
    if !eq_hex(d32, b"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") { return 50 }
    if crypto::sha256_hex(s[..7], hex64) != crypto::Status::Small { return 51 }
    if crypto::sha256_hex(s, hex64[..63]) != crypto::Status::Small { return 52 }
    if crypto::sha256_hex(s, hex64) != crypto::Status::Ok { return 53 }
    if !text::equals(hex64, b"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") { return 54 }
    if crypto::sha256_state_init(s) != crypto::Status::Ok { return 55 }
    if crypto::sha256_state_blocks(s, long256[..64], k) != crypto::Status::Ok { return 56 }
    i = 0
    while i < 3 {
        tail[i] = long256[64 + i]
        i = i + 1
    }
    if crypto::sha256_state_finish(s, tail, 67, k, d32) != crypto::Status::Ok { return 57 }
    if crypto::sha256(long256, hex64[..32]) != crypto::Status::Ok { return 58 }
    if !encoding::ct_equal(d32, hex64[..32]) { return 59 }
    if crypto::sha512_state_init(s64[..7]) != crypto::Status::Small { return 60 }
    if crypto::sha512_state_init(s64) != crypto::Status::Ok { return 61 }
    if crypto::sha512_state_blocks(s64[..7], b"") != crypto::Status::Small { return 62 }
    if crypto::sha512_state_blocks(s64, bad127) != crypto::Status::Invalid { return 63 }
    let mut bad129 = own(u8, 129)
    if crypto::sha512_state_blocks(s64, bad129) != crypto::Status::Invalid { return 64 }
    if crypto::sha512_state_blocks(s64, b"") != crypto::Status::Ok { return 65 }
    if crypto::sha512_state_finish(s64[..7], b"", 0, d64) != crypto::Status::Small { return 66 }
    if crypto::sha512_state_finish(s64, b"", 0, d64[..63]) != crypto::Status::Small { return 67 }
    if crypto::sha512_state_finish(s64, bad128, 0, d64) != crypto::Status::Invalid { return 68 }
    if crypto::sha512_state_finish(s64, b"", 0, d64) != crypto::Status::Ok { return 69 }
    if !eq_hex(d64, b"cf83e1357eefb8bdf1542850d66d8007d620e4050b5715dc83f4a921d36ce9ce47d0d13c5d85f2b0ff8318d2877eec2f63b931bd47417a81a538327af927da3e") { return 70 }
    if crypto::sha512_state_init(s64) != crypto::Status::Ok { return 71 }
    let mut blk = own(u8, 131)
    fill_bytes(blk, 97u8)
    if crypto::sha512_state_blocks(s64, blk[..128]) != crypto::Status::Ok { return 72 }
    if crypto::sha512_state_finish(s64, blk[128..], 131, d64) != crypto::Status::Ok { return 73 }
    let mut want64 = own(u8, 64)
    if crypto::sha512(blk, want64) != crypto::Status::Ok { return 74 }
    if !encoding::ct_equal(d64, want64) { return 75 }
    if crypto::sha512_state_init(s64) != crypto::Status::Ok { return 76 }
    if crypto::sha512_state_finish(s64, msg, len(msg), d64) != crypto::Status::Ok { return 77 }
    if !eq_hex(d64, b"204a8fc6dda82f0a0ced7beb8e08a41657c16ef468b228a8279be331a703c33596fd15c13b1b07f9aa1d3bea57789ca031ad85c7a71dd70354ec631238ca3445") { return 78 }
    let msg112 = b"abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmnhijklmnoijklmnopjklmnopqklmnopqrlmnopqrsmnopqrstnopqrstu"
    if crypto::sha512_state_init(s64) != crypto::Status::Ok { return 79 }
    if crypto::sha512_state_finish(s64, msg112, len(msg112), d64) != crypto::Status::Ok { return 80 }
    if !eq_hex(d64, b"8e959b75dae313da8cf4f72814fc143f8f7779c6eb9f7fa17299aeadb6889018501d289e4900f7e4331b99dec4b5433ac7d329eeb6dd26545e96e55b874be909") { return 81 }
    0
}

fn main() -> u64 {
    let r1 = test_sha256()
    if r1 != 0 { return r1 }
    let r2 = test_sha512()
    if r2 != 0 { return r2 }
    let r3 = test_hmac()
    if r3 != 0 { return r3 }
    let r4 = test_hkdf()
    if r4 != 0 { return r4 }
    let r5 = test_pbkdf2()
    if r5 != 0 { return r5 }
    let r6 = test_state_api()
    if r6 != 0 { return r6 }
    if io::write_all(b"OK\n").status != io::Status::Ok { return 82 }
    0
}
]=])

set(ways run)
if(native)
  expect(0 "^$" build "${work}/crypto.ery" --backend c --app --out "${work}/crypto-c")
  list(APPEND ways c)
endif()
if(direct)
  expect(0 "^$" build "${work}/crypto.ery" ${direct_to} --app --out "${work}/crypto-made")
  list(APPEND ways made)
endif()
set(run "${cli}" run "${work}/crypto.ery" --app)
set(c "${work}/crypto-c")
set(made "${work}/crypto-made")
foreach(way IN LISTS ways)
  execute_process(COMMAND ${${way}} TIMEOUT 30 RESULT_VARIABLE rc OUTPUT_VARIABLE got ERROR_VARIABLE err)
  if(NOT rc STREQUAL "0" OR NOT got STREQUAL "OK\n" OR err)
    message(FATAL_ERROR "${way}: std_crypto failed (${rc}): ${got}${err}")
  endif()
endforeach()
