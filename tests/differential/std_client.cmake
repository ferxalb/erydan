# Differential tests for std::client and std::http multi-value/cookie/reason helpers.
cmake_minimum_required(VERSION 4.5)
include("${CMAKE_CURRENT_LIST_DIR}/common.cmake")
set(work "${CMAKE_CURRENT_BINARY_DIR}/std-client")
file(REMOVE_RECURSE "${work}")
file(MAKE_DIRECTORY "${work}")

file(WRITE "${work}/client.ery" [=[
import std::client
import std::http
import std::io
import std::text

fn eq(a: u8[], b: u8[]) -> bool {
    text::equals(a, b)
}

fn step_all(raw: u8[]) -> client::Response {
    let mut p = client::response_parser_new()
    let mut n = 0
    while n < len(raw) {
        n = n + 1
        p = client::parse_response_step(p, raw[..n])
        if p.status != client::Status::Partial {
            return client::response_of(p)
        }
    }
    client::response_of(p)
}

fn extra_is(out: mut u8[], extra: u8[], want: http::Status) -> bool {
    let w = client::write_request(out, b"POST", b"/", b"a", extra, b"hi")
    w.status == want && (want == http::Status::Ok || w.count == 0)
}

fn test_extra(out: mut u8[]) -> u64 {
    let ok = http::Status::Ok
    let bad = http::Status::Invalid
    if !extra_is(out, b"A: 1\r\nB:\r\nC:\tx \xff\r\nConnection: close\r\n", ok) { return 31 }
    if !extra_is(out, b"Hosts: a\r\nX-Content-Length: 9\r\n", ok) { return 32 }
    if !extra_is(out, b"X-Name: a\r\n\r\nGET /admin HTTP/1.1\r\nHost: internal\r\n", bad) { return 33 }
    if !extra_is(out, b"\r\n", bad) || !extra_is(out, b"A: 1\r\n\r\n", bad) { return 34 }
    if !extra_is(out, b"Accept: */*", bad) || !extra_is(out, b"A: 1\r", bad) { return 35 }
    if !extra_is(out, b"A: 1\r\nB", bad) || !extra_is(out, b"A", bad) { return 36 }
    if !extra_is(out, b"A: 1\nB: 2\r\n", bad) || !extra_is(out, b"A: 1\rB: 2\r\n", bad) { return 37 }
    if !extra_is(out, b"A: 1\n\nB: 2\r\n", bad) || !extra_is(out, b"A: 1\r\rB: 2\r\n", bad) { return 51 }
    if !extra_is(out, b"A: 1\n\rB: 2\r\n", bad) || !extra_is(out, b"A: \x00\nB: 2\r\n", bad) { return 52 }
    if !extra_is(out, b"A: \x00\r\n", bad) || !extra_is(out, b"A: \x7f\r\n", bad) { return 38 }
    if !extra_is(out, b": 1\r\n", bad) || !extra_is(out, b"A : 1\r\n", bad) { return 39 }
    if !extra_is(out, b"A: 1\r\n folded\r\n", bad) { return 40 }
    if !extra_is(out, b"A: 1\r\nhOST: b\r\n", bad) { return 41 }
    if !extra_is(out, b"content-LENGTH: 0\r\n", bad) { return 42 }
    if !extra_is(out, b"Transfer-Encoding: chunked\r\n", bad) { return 43 }
    0
}

fn test_requests() -> u64 {
    let mut out = own(u8, 256)
    let w1 = client::write_request(out, b"GET", b"/items?a=1", b"example.com", b"Accept: */*\r\n", b"")
    if w1.status != http::Status::Ok { return 1 }
    if !eq(out[..w1.count], b"GET /items?a=1 HTTP/1.1\r\nHost: example.com\r\nAccept: */*\r\n\r\n") { return 2 }
    let w2 = client::write_request(out, b"POST", b"/items", b"example.com", b"", b"hi")
    if w2.status != http::Status::Ok { return 3 }
    if !eq(out[..w2.count], b"POST /items HTTP/1.1\r\nHost: example.com\r\nContent-Length: 2\r\n\r\nhi") { return 4 }
    if client::write_request(out, b"GET", b"/bad\r\n", b"example.com", b"", b"").status != http::Status::Invalid { return 5 }
    if client::write_request(out, b"GET", b"/", b"bad host", b"", b"").status != http::Status::Invalid { return 6 }
    if client::write_request(out, b"G T", b"/", b"a", b"", b"").status != http::Status::Invalid { return 7 }
    if client::write_request(out[..10], b"GET", b"/", b"example.com", b"", b"").status != http::Status::Large { return 8 }
    test_extra(out)
}

fn test_responses() -> u64 {
    let ok_raw = b"HTTP/1.1 200 OK\r\nContent-Length: 5\r\nSet-Cookie: a=1\r\nSet-Cookie: b=2\r\n\r\nhello"
    let r1 = client::parse_response(ok_raw)
    if r1.status != client::Status::Ok || r1.code != 200 || r1.minor != 1u8 || r1.close || r1.chunked || !r1.has_length || r1.body != 5 { return 9 }
    let r1s = step_all(ok_raw)
    if r1s.status != client::Status::Ok || r1s.head != r1.head || r1s.body != r1.body { return 10 }
    let sc1 = http::find_header_after(ok_raw, r1.head, b"set-cookie", 0)
    if !sc1.ok || !eq(ok_raw[sc1.start..sc1.end], b"a=1") { return 11 }
    let sc2 = http::find_header_after(ok_raw, r1.head, b"set-cookie", sc1.end + 2)
    if !sc2.ok || !eq(ok_raw[sc2.start..sc2.end], b"b=2") { return 12 }
    if http::find_header_after(ok_raw, r1.head, b"set-cookie", sc2.end + 2).ok { return 13 }
    let ch_raw = b"HTTP/1.1 200\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n0\r\n\r\n"
    let rc = client::parse_response(ch_raw)
    if rc.status != client::Status::Ok || rc.code != 200 || !rc.chunked || rc.has_length || rc.close { return 14 }
    let nc_raw = b"HTTP/1.1 204 No Content\r\nContent-Length: 99\r\n\r\n"
    let rn = client::parse_response(nc_raw)
    if rn.status != client::Status::Ok || rn.code != 204 || rn.body != 0 || rn.has_length { return 15 }
    let old_raw = b"HTTP/1.0 301 Moved\r\nLocation: /\r\n\r\n"
    let ro = client::parse_response(old_raw)
    if ro.status != client::Status::Ok || ro.code != 301 || !ro.close { return 16 }
    if client::parse_response(b"HTTP/1.2 200 OK\r\n\r\n").status != client::Status::Version { return 17 }
    if client::parse_response(b"HTTP/1.1 200 OK\r\nTransfer-Encoding: gzip\r\n\r\n").status != client::Status::Coding { return 18 }
    if client::parse_response(b"HTTP/1.1 200 OK\r\nContent-Length: 1\r\nTransfer-Encoding: chunked\r\n\r\n").status != client::Status::Invalid { return 19 }
    if client::parse_response(b"HTTP/1.1 200 OK\r\nContent-Length: 1\r\nContent-Length: 2\r\n\r\n").status != client::Status::Invalid { return 20 }
    if client::parse_response(b"HTTP/1.1 200 OK\r\n").status != client::Status::Partial { return 21 }
    let open = client::parse_response(b"HTTP/1.1 200 OK\r\n\r\nhello")
    if open.status != client::Status::Ok || !open.close || open.has_length || open.chunked || open.body != 0 { return 44 }
    let stays = b"HTTP/1.0 200 OK\r\nConnection: keep-alive\r\n"
    let mut old = own(u8, 128)
    let plain = text::put(old, 0, stays) && text::put(old, len(stays), b"\r\n")
    if !plain || !client::parse_response(old[..len(stays) + 2]).close { return 45 }
    let sized = text::put(old, len(stays), b"Content-Length: 0\r\n\r\n")
    if !sized || client::parse_response(old[..len(stays) + 21]).close { return 46 }
    if client::parse_response(b"HTTP/1.1 304 Not Modified\r\n\r\n").close { return 47 }
    if client::parse_response(b"HTTP/1.1 204\r\n\r\n").close { return 48 }
    if client::parse_response(b"HTTP/1.1 100 Continue\r\n\r\n").close { return 49 }
    if !client::parse_response(b"HTTP/1.1 205 Reset Content\r\n\r\n").close { return 50 }
    0
}

fn test_headers() -> u64 {
    let mut rbuf = own(u8, 128)
    let r303 = http::respond(rbuf, 303, b"Location: /x\r\n", b"", false, false)
    if r303.status != http::Status::Ok { return 22 }
    if !eq(rbuf[..r303.count], b"HTTP/1.1 303 See Other\r\nLocation: /x\r\nContent-Length: 0\r\n\r\n") { return 23 }
    let req_raw = b"GET /?tag=a&other=1&tag=b HTTP/1.1\r\nHost: a\r\nCookie: sid=xyz; theme=dark\r\nCookie: role=admin\r\n\r\n"
    let parsed = http::parse(req_raw)
    let q = http::query_of(parsed, req_raw)
    let t1 = http::query_param_after(req_raw, q, b"tag", 0)
    if !t1.ok || !eq(req_raw[t1.start..t1.end], b"a") { return 24 }
    let t2 = http::query_param_after(req_raw, q, b"tag", t1.end + 1)
    if !t2.ok || !eq(req_raw[t2.start..t2.end], b"b") { return 25 }
    if http::query_param_after(req_raw, q, b"tag", t2.end + 1).ok { return 26 }
    let ck1 = http::find_cookie(req_raw, parsed.head, b"theme")
    if !ck1.ok || !eq(req_raw[ck1.start..ck1.end], b"dark") { return 27 }
    let ck2 = http::find_cookie(req_raw, parsed.head, b"role")
    if !ck2.ok || !eq(req_raw[ck2.start..ck2.end], b"admin") { return 28 }
    if http::find_cookie(req_raw, parsed.head, b"missing").ok { return 29 }
    0
}

fn main() -> u64 {
    let r1 = test_requests()
    if r1 != 0 { return r1 }
    let r2 = test_responses()
    if r2 != 0 { return r2 }
    let r3 = test_headers()
    if r3 != 0 { return r3 }
    if io::write_all(b"OK\n").status != io::Status::Ok { return 30 }
    0
}
]=])

set(ways run)
if(native)
  expect(0 "^$" build "${work}/client.ery" --backend c --app --out "${work}/client-c")
  list(APPEND ways c)
endif()
if(direct)
  expect(0 "^$" build "${work}/client.ery" ${direct_to} --app --out "${work}/client-made")
  list(APPEND ways made)
endif()
set(run "${cli}" run "${work}/client.ery" --app)
set(c "${work}/client-c")
set(made "${work}/client-made")
foreach(way IN LISTS ways)
  execute_process(COMMAND ${${way}} TIMEOUT 30 RESULT_VARIABLE rc OUTPUT_VARIABLE got ERROR_VARIABLE err)
  if(NOT rc STREQUAL "0" OR NOT got STREQUAL "OK\n" OR err)
    message(FATAL_ERROR "${way}: std_client failed (${rc}): ${got}${err}")
  endif()
endforeach()
