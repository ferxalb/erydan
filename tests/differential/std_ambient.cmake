# std::random, std::time and std::config (ADR 039) in the interpreter and as
# native programs of this host: permissions, answers written out, the records
# and what of its environment a program that `ery run` starts can see.
cmake_minimum_required(VERSION 4.5)
include("${CMAKE_CURRENT_LIST_DIR}/common.cmake")
set(work "${CMAKE_CURRENT_BINARY_DIR}/std-ambient")
file(REMOVE_RECURSE "${work}")
file(MAKE_DIRECTORY "${work}")

# The calendar. Each pair of texts is of another tool.
file(WRITE "${work}/calendar.ery" [=[
import std::text
import std::time

fn both(at: u64, rfc: u8[], http: u8[]) -> bool {
    let mut out = own(u8, 32)
    let a = time::format_rfc3339(at, out)
    if !a.ok || a.count != 20 || !text::equals(out[..20], rfc) { return false }
    let b = time::format_http(at, out)
    if !b.ok || b.count != 29 || !text::equals(out[..29], http) { return false }
    let c = time::parse_rfc3339(rfc)
    let d = time::parse_http(http)
    c.ok && c.value == at && d.ok && d.value == at
}

fn reads(bytes: u8[], want: u64) -> bool {
    let got = time::parse_rfc3339(bytes)
    got.ok && got.value == want
}

fn refuses(bytes: u8[]) -> bool {
    let a = time::parse_rfc3339(bytes)
    let b = time::parse_http(bytes)
    !a.ok && !b.ok && a.value == 0 && b.value == 0
}

fn dates() -> u64 {
    if !both(0, b"1970-01-01T00:00:00Z", b"Thu, 01 Jan 1970 00:00:00 GMT") { return 1 }
    if !both(68169600, b"1972-02-29T00:00:00Z", b"Tue, 29 Feb 1972 00:00:00 GMT") { return 2 }
    if !both(784111777, b"1994-11-06T08:49:37Z", b"Sun, 06 Nov 1994 08:49:37 GMT") { return 3 }
    if !both(951782399, b"2000-02-28T23:59:59Z", b"Mon, 28 Feb 2000 23:59:59 GMT") { return 4 }
    if !both(951782400, b"2000-02-29T00:00:00Z", b"Tue, 29 Feb 2000 00:00:00 GMT") { return 5 }
    if !both(1230767999, b"2008-12-31T23:59:59Z", b"Wed, 31 Dec 2008 23:59:59 GMT") { return 6 }
    if !both(1767225600, b"2026-01-01T00:00:00Z", b"Thu, 01 Jan 2026 00:00:00 GMT") { return 7 }
    if !both(4107542399, b"2100-02-28T23:59:59Z", b"Sun, 28 Feb 2100 23:59:59 GMT") { return 8 }
    if !both(4107542400, b"2100-03-01T00:00:00Z", b"Mon, 01 Mar 2100 00:00:00 GMT") { return 9 }
    if !both(253402300799, b"9999-12-31T23:59:59Z", b"Fri, 31 Dec 9999 23:59:59 GMT") { return 10 }
    0
}

fn edges() -> u64 {
    let mut out = own(u8, 32)
    let late = time::format_rfc3339(253402300800, out)
    let later = time::format_http(253402300800, out)
    if late.ok || late.count != 0 || later.ok || later.count != 0 { return 20 }
    let short = time::format_rfc3339(0, out[..19])
    let shorter = time::format_http(0, out[..28])
    if short.ok || short.count != 20 || shorter.ok || shorter.count != 29 { return 21 }
    let mut i = 0
    while i < 32 {
        if out[i] != 0 { return 22 }
        i = i + 1
    }
    if !reads(b"1994-11-06T10:49:37+02:00", 784111777) { return 23 }
    if !reads(b"1994-11-06T03:19:37-05:30", 784111777) { return 24 }
    if !reads(b"1994-11-06t08:49:37z", 784111777) { return 25 }
    if !reads(b"1994-11-06T08:49:37.123456789Z", 784111777) { return 26 }
    if !reads(b"1970-01-01T01:00:00+01:00", 0) { return 27 }
    if !refuses(b"1970-01-01T00:59:59+01:00") { return 28 }
    if !refuses(b"1969-12-31T23:59:59Z") || !refuses(b"2026-02-29T00:00:00Z") { return 29 }
    if !refuses(b"2100-02-29T00:00:00Z") || !refuses(b"2026-13-01T00:00:00Z") { return 30 }
    if !refuses(b"2026-00-01T00:00:00Z") || !refuses(b"2026-01-00T00:00:00Z") { return 31 }
    if !refuses(b"2026-04-31T00:00:00Z") || !refuses(b"2026-01-32T00:00:00Z") { return 32 }
    if !refuses(b"2026-01-01T24:00:00Z") || !refuses(b"2026-01-01T00:60:00Z") { return 33 }
    if !refuses(b"2026-01-01T00:00:60Z") || !refuses(b"2026-01-01T00:00:00") { return 34 }
    if !refuses(b"2026-01-01T00:00:00Zx") || !refuses(b"2026-01-01T00:00:00.Z") { return 35 }
    if !refuses(b"2026-01-01 00:00:00Z") || !refuses(b"2026-01-01T00:00:00+0100") { return 36 }
    if !refuses(b"2026-01-01T00:00:00+24:00") || !refuses(b"2026-01-01T00:00:00+01:60") { return 37 }
    if !refuses(b"2026-01-0xT00:00:00Z") || !refuses(b"") || !refuses(b"2026-01-01") { return 38 }
    if !refuses(b"Mon, 06 Nov 1994 08:49:37 GMT") || !refuses(b"Sun, 06 nov 1994 08:49:37 GMT") { return 39 }
    if !refuses(b"Sunday, 06-Nov-94 08:49:37 GMT") || !refuses(b"Sun Nov  6 08:49:37 1994") { return 40 }
    if !refuses(b"Sun, 06 Nov 1994 08:49:37 UTC") || !refuses(b"Sun, 06 Nov 1994 08:49:37 GMT ") { return 41 }
    if time::days_in(2000, 2) != 29 || time::days_in(1900, 2) != 28 || time::days_in(2026, 13) != 0 { return 42 }
    0
}

fn main() -> u64 {
    let a = dates()
    if a != 0 { return a }
    edges()
}
]=])

# Nothing here fails by chance: each bound is more than six deviations away.
file(WRITE "${work}/random.ery" [=[
import std::random
import std::text

fn is_hex(c: u8) -> bool { c >= '0' && c <= '9' || c >= 'a' && c <= 'f' }

fn shape(id: u8[]) -> bool {
    let mut i = 0
    while i < 36 {
        if i == 8 || i == 13 || i == 18 || i == 23 {
            if id[i] != '-' { return false }
        } else {
            if !is_hex(id[i]) { return false }
        }
        i = i + 1
    }
    id[14] == '4' && (id[19] == '8' || id[19] == '9' || id[19] == 'a' || id[19] == 'b')
}

fn main() -> u64 {
    let mut a = own(u8, 1000)
    let mut b = own(u8, 1000)
    if !random::fill(a) || !random::fill(b) { return 1 }
    if text::equals(a, b) || text::equals(a[..16], a[16..32]) || text::equals(a[..16], a[984..]) { return 2 }
    if !random::fill(a[..0]) { return 3 }
    let mut drawn = own(u64, 6)
    let mut i = 0
    while i < 600 {
        let n = random::below(6)
        if !n.ok || n.value > 5 { return 4 }
        drawn[n.value] = drawn[n.value] + 1
        i = i + 1
    }
    i = 0
    while i < 6 {
        if drawn[i] < 40 || drawn[i] > 165 { return 5 }
        i = i + 1
    }
    let none = random::below(0)
    let one = random::below(1)
    if none.ok || !one.ok || one.value != 0 { return 6 }
    let mut id = own(u8, 37)
    let mut other = own(u8, 36)
    if random::uuid(id[..35]) || id[0] != 0 { return 7 }
    if !random::uuid(id) || !shape(id[..36]) || id[36] != 0 { return 8 }
    if !random::uuid(other) || text::equals(id[..36], other) { return 9 }
    let mut token = own(u8, 43)
    if !random::token(token) { return 10 }
    i = 0
    while i < 43 {
        let c = token[i]
        let letter = c >= 'a' && c <= 'z' || c >= 'A' && c <= 'Z'
        if !letter && !(c >= '0' && c <= '9') && c != '-' && c != '_' { return 11 }
        i = i + 1
    }
    0
}
]=])

file(WRITE "${work}/now.ery" [=[
import std::io
import std::text
import std::time

fn main() -> u64 {
    let mut out = own(u8, 32)
    let d = text::format_u64(time::seconds(), out)
    if io::write_all(out[..d.count]).status != io::Status::Ok { return 1 }
    0
}
]=])

# Prints the value, and ends with the status.
file(WRITE "${work}/config.ery" [=[
import std::args
import std::config
import std::io

fn main() -> u64 {
    let mut name = own(u8, 80)
    let mut value = own(u8, 8)
    let a = args::get(0, name)
    if a.status != args::Status::Ok { return 90 }
    if args::count() == 2 {
        let n = config::number(name[..a.count], 8080)
        if n.status != config::Status::Ok { return cast(u64, cast(u8, n.status)) }
        if n.value == 8080 { return 80 }
        if n.value == 9000 { return 91 }
        return 92
    }
    let got = config::get(name[..a.count], value)
    if got.status != config::Status::Ok { return cast(u64, cast(u8, got.status)) }
    if io::write_all(value[..got.count]).status != io::Status::Ok { return 93 }
    0
}
]=])

# What each asks for, its refusal without permission, and its records.
set(calendar_needs --allow-time)
set(calendar_code E031)
set(calendar_effect wall_clock)
set(calendar_says "\"time\"")
set(now_needs --allow-time)
set(now_code E031)
set(now_effect wall_clock)
set(now_says "\"time\"")
set(random_needs --allow-random)
set(random_code E030)
set(random_effect entropy)
set(random_says "\"random\"")
set(config_needs --allow-setting PORT --allow-setting EMPTY --allow-setting GONE --allow-setting WORD)
set(config_code E032)
set(config_effect setting)
set(config_says "\"settings\"")
# A refusal of the interpreter comes before the program, as of a built one.
function(refused code)
  execute_process(COMMAND "${cli}" ${ARGN} TIMEOUT 35 RESULT_VARIABLE rc
    OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(NOT rc STREQUAL "2" OR NOT "${out}" MATCHES "\"code\":\"${code}\"")
    message(FATAL_ERROR "${ARGN}: expected ${code}, got ${rc}: ${out}${err}")
  endif()
endfunction()
foreach(name calendar now random config)
  set(source "${work}/${name}.ery")
  set(all "")
  foreach(permission --allow-time --allow-random --allow-files --allow-net --allow-store)
    if(NOT permission IN_LIST ${name}_needs)
      list(APPEND all ${permission})
    endif()
  endforeach()
  refused(${${name}_code} run "${source}" --app ${all})
  refused(${${name}_code} build "${source}" --host --app ${all} --out "${work}/denied")
  refused(${${name}_code} build "${source}" --backend c --app --out "${work}/denied")
  if(name STREQUAL "calendar") # which reaches only what needs no host
    expect(0 "\"effects\":\\[\\].*\"version\":10" inspect "${source}" --json --schema 10)
  else()
    expect(0 "\"effects\":\\[[^]]*\"${${name}_effect}\".*\"version\":10" inspect "${source}" --json --schema 10)
  endif()
  refused(E013 inspect "${source}" --json --schema 9)
  # The C backend has none of it, with permission or without, and says so.
  expect(1 "E504" build "${source}" --backend c --app ${${name}_needs} --out "${work}/denied")
  expect(1 "E50[79]" build "${source}" --backend wasm --target wasm32-core --out "${work}/denied")
  if(EXISTS "${work}/denied")
    message(FATAL_ERROR "${name}: a refused build left a file")
  endif()
  if(direct)
    expect(0 "\"permissions\":\\[${${name}_says}\\].*\"version\":15" build "${source}"
      --host --app ${${name}_needs} --out "${work}/${name}-native" --json)
  endif()
endforeach()
if(direct)
  expect(0 "\"permissions\":\\[\"files\",\"network\",\"random\",\"settings\",\"store\",\"time\"\\].*\"version\":15"
    build "${work}/now.ery" --host --app --allow-time --allow-store --allow-setting A --allow-random
    --allow-net --allow-files --out "${work}/everything" --json)
endif()
if(target STREQUAL "x86_64-linux" AND direct)
  expect(0 "\"image\".*\"permissions\":\\[\"time\"\\].*\"version\":15" build "${work}/now.ery"
    --host --app --allow-time --out "${work}/alone" --no-linker --json)
  execute_process(COMMAND "${work}/alone" TIMEOUT 5 RESULT_VARIABLE rc OUTPUT_QUIET)
  if(NOT rc STREQUAL "0")
    message(FATAL_ERROR "the program without a linker: ${rc}")
  endif()
endif()

set(modes interpreter)
if(direct)
  list(APPEND modes native started)
endif()
# Runs a program in one of the ways. `started` is `ery run`.
macro(goes mode name)
  if("${mode}" STREQUAL "interpreter")
    set(command "${cli}" run "${work}/${name}.ery" --app ${${name}_needs} -- ${ARGN})
  elseif("${mode}" STREQUAL "native")
    set(command "${work}/${name}-native" ${ARGN})
  else()
    set(command "${cli}" run "${work}/${name}.ery" --edition classic ${${name}_needs} -- ${ARGN})
  endif()
  # CMake itself cannot give a variable without a value.
  execute_process(COMMAND env EMPTY= ${command} TIMEOUT 60 RESULT_VARIABLE rc
    OUTPUT_VARIABLE out ERROR_VARIABLE err)
endmacro()
set(ENV{PORT} "8080")
set(ENV{WORD} "12345678") # all the room there is
set(ENV{OTHER} "secret")
unset(ENV{GONE})
foreach(mode IN LISTS modes)
  foreach(name calendar random)
    goes(${mode} ${name})
    if(NOT rc STREQUAL "0" OR NOT "${out}${err}" STREQUAL "")
      message(FATAL_ERROR "${mode} ${name}: ${rc} ${out}${err}")
    endif()
  endforeach()
  string(TIMESTAMP before "%s" UTC)
  goes(${mode} now)
  string(TIMESTAMP after "%s" UTC)
  if(NOT rc STREQUAL "0" OR NOT out MATCHES "^[0-9]+$" OR out LESS before OR out GREATER after)
    message(FATAL_ERROR "${mode} now: ${rc} ${out}${err}, between ${before} and ${after}")
  endif()
  # Name, status and value, written here.
  foreach(case "PORT 0 8080" "EMPTY 0 " "WORD 0 12345678" "GONE 1 " "lower 4 " "ERYDAN_STORE_DIR 4 ")
    string(REGEX MATCH "^([^ ]+) ([0-9]+) (.*)$" case "${case}")
    set(name ${CMAKE_MATCH_1})
    set(status ${CMAKE_MATCH_2})
    set(value "${CMAKE_MATCH_3}")
    goes(${mode} config ${name})
    if(NOT rc STREQUAL status OR NOT out STREQUAL "${value}" OR err)
      message(FATAL_ERROR "${mode} ${name}: expected ${status} and ${value}, got ${rc} ${out}${err}")
    endif()
  endforeach()
  set(ENV{WORD} "123456789") # one byte more
  goes(${mode} config WORD)
  if(NOT rc STREQUAL "2" OR out)
    message(FATAL_ERROR "${mode}: a value without room: ${rc} ${out}")
  endif()
  set(ENV{WORD} "9000")
  foreach(case "PORT 80" "WORD 91" "GONE 80" "EMPTY 4")
    separate_arguments(case)
    list(GET case 0 name)
    list(GET case 1 status)
    goes(${mode} config ${name} number)
    if(NOT rc STREQUAL status)
      message(FATAL_ERROR "${mode}: the number ${name}: expected ${status}, got ${rc}")
    endif()
  endforeach()
  set(ENV{WORD} "12345678")
  # One that nobody named. Who starts a built program chooses its environment,
  # so that alone has it.
  goes(${mode} config OTHER)
  if(mode STREQUAL "native")
    if(NOT rc STREQUAL "0" OR NOT out STREQUAL "secret")
      message(FATAL_ERROR "native OTHER: ${rc} ${out}")
    endif()
  elseif(NOT rc STREQUAL "1" OR out)
    message(FATAL_ERROR "${mode}: a setting that was not named is read: ${rc} ${out}")
  endif()
endforeach()

# The names of a project are in its manifest, and a test has them too.
file(MAKE_DIRECTORY "${work}/project/src" "${work}/project/tests")
file(WRITE "${work}/project/src/main.ery" "def main()\n    print(\"ok\")\nend\n")
set(head "name = \"x\"\nedition = \"2026\"\nentry = \"src/main.ery\"\n")
function(manifest status)
  file(WRITE "${work}/project/ery.toml" "${head}${ARGN}")
  execute_process(COMMAND "${cli}" check WORKING_DIRECTORY "${work}/project" TIMEOUT 35
    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(NOT rc STREQUAL status OR (status AND NOT "${out}${err}" MATCHES "E018"))
    message(FATAL_ERROR "ery.toml with ${ARGN}: ${rc} ${out}${err}")
  endif()
endfunction()
manifest(0 "[permissions]\nrandom = true\ntime = false\n[settings]\nnames = [\"PORT\", \"_A9\"]\n")
manifest(0 "[settings]\nnames = []\n")
set(many "\"N1\"")
foreach(k RANGE 2 32)
  string(APPEND many ", \"N${k}\"")
endforeach()
manifest(0 "[settings]\nnames = [${many}]\n")
manifest(2 "[settings]\nnames = [${many}, \"N33\"]\n")
manifest(2 "[settings]\nnames = [\"PORT\", \"PORT\"]\n")
manifest(2 "[settings]\nnames = [\"port\"]\n")
manifest(2 "[settings]\nnames = [\"\"]\n")
manifest(2 "[settings]\nnames = [\"9A\"]\n")
manifest(2 "[settings]\nnames = [\"ERYDAN_STORE_DIR\"]\n")
manifest(2 "[settings]\nnames = \"PORT\"\n")
manifest(2 "[settings]\nclassic = [\"PORT\"]\n")
manifest(2 "[settings]\nnames = []\nnames = []\n")
manifest(2 "[permissions]\nrandom = 1\n")
manifest(2 "[permissions]\ntime = true\ntime = true\n")
string(REPEAT "N" 64 longest)
manifest(0 "[settings]\nnames = [\"${longest}\"]\n")
manifest(2 "[settings]\nnames = [\"${longest}N\"]\n")
