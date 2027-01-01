# Functions of std::text and std::fs where an answer changes: the comparisons that
# take upper and lower case as equal, at every relation of two lengths and beside
# the letters, and how many bytes of a file were moved, around 2^16 and above. The
# answers are written down here from docs/language/text.md and the lengths of the
# files, and each way to run a program has to give them. Inputs: cli, root, native
# (there is a C compiler) and direct (the driver links native code).
cmake_minimum_required(VERSION 4.5)
include("${CMAKE_CURRENT_LIST_DIR}/common.cmake")
set(work "${CMAKE_CURRENT_BINARY_DIR}/std-edges")
file(REMOVE_RECURSE "${work}")
file(MAKE_DIRECTORY "${work}")
# Runs a program in the directory of the files with its arguments, in every way.
function(gives name output)
  set(source "${work}/${name}.ery")
  set(run "${cli}" run "${source}" --app --allow-files --)
  set(ways run)
  if(native)
    list(APPEND ways c)
    if(NOT EXISTS "${work}/${name}-c")
      expect(0 "^$" build "${source}" --backend c --app --allow-files --out "${work}/${name}-c")
    endif()
    set(c "${work}/${name}-c")
  endif()
  if(direct)
    list(APPEND ways made)
    if(NOT EXISTS "${work}/${name}-made")
      expect(0 "^$" build "${source}" ${direct_to} --app --allow-files --out "${work}/${name}-made")
    endif()
    set(made "${work}/${name}-made")
  endif()
  foreach(way IN LISTS ways)
    file(REMOVE "${work}/copy")
    execute_process(COMMAND ${${way}} ${ARGN} WORKING_DIRECTORY "${work}" TIMEOUT 30
      RESULT_VARIABLE rc OUTPUT_VARIABLE got ERROR_VARIABLE err)
    if(NOT rc STREQUAL "0" OR NOT got STREQUAL "${output}" OR err)
      message(FATAL_ERROR "${way}: ${name} ${ARGN}: status ${rc} with\n${got}${err}\nand not\n${output}")
    endif()
  endforeach()
endfunction()

# Each line is a call and its answer.
set(calls "")
set(answers "")
function(says function a b answer)
  string(APPEND calls "    at = put(out, at, text::${function}(b\"${a}\", b\"${b}\"))\n")
  set(calls "${calls}" PARENT_SCOPE)
  set(answers "${answers}${answer}" PARENT_SCOPE)
endfunction()
says(equals_ascii_ci "" "" 1)
says(equals_ascii_ci "" "a" 0)
says(equals_ascii_ci "a" "" 0)
says(equals_ascii_ci "a" "A" 1)
says(equals_ascii_ci "AZ" "az" 1)
says(equals_ascii_ci "az" "AZ" 1)
says(equals_ascii_ci "Content-Length" "content-LENGTH" 1)
says(equals_ascii_ci "Content-Length" "Content-Lengths" 0) # one shorter,
says(equals_ascii_ci "Content-Lengths" "content-length" 0) # one longer
says(equals_ascii_ci "chunked, gzip" "chunked" 0)
says(equals_ascii_ci "close" "clash" 0)
says(equals_ascii_ci "@" "`" 0) # what lies next to the letters, 32 apart
says(equals_ascii_ci "[" "{" 0)
says(equals_ascii_ci "0" "P" 0)
says(starts_with_ascii_ci "" "" 1)
says(starts_with_ascii_ci "abc" "" 1)
says(starts_with_ascii_ci "" "a" 0)
says(starts_with_ascii_ci "Bearer x" "bearer " 1)
says(starts_with_ascii_ci "BEARER" "bearer" 1) # all of it
says(starts_with_ascii_ci "a" "A" 1)
says(starts_with_ascii_ci "beare" "bearer" 0) # one too few
says(starts_with_ascii_ci "bearer" "bearez" 0)
says(starts_with_ascii_ci "xbearer" "bearer" 0)
says(starts_with_ascii_ci "@a" "`A" 0)
string(LENGTH "${answers}" count)
file(WRITE "${work}/case.ery" "import std::io import std::text
fn put(out: mut u8[], at: u64, is: bool) -> u64 {
    out[at] = '0'
    if is { out[at] = '1' }
    at + 1
}
fn main() -> u64 {
    let mut out = array(u8, 64)
    let mut at = 0
${calls}    if io::write_all(out[..at]).count != ${count} { return 1 }
    0
}
")
gives(case "${answers}")

# The last possible start still matches, and later starts cannot fit. Repeated
# misses with a long pattern must finish within the interpreter's normal fuel.
file(WRITE "${work}/search.ery" [=[
import std::text
fn main() -> u64 {
    let haystack = own(u8, 65537)
    let needle = own(u8, 65536)
    let hit = text::find_bytes(haystack, needle, 1)
    if !hit.ok || hit.index != 1 { return 1 }
    let mut from = 2
    while from < 26 {
        let miss = text::find_bytes(haystack, needle, from)
        if miss.ok || miss.index != len(haystack) { return 2 }
        from = from + 1
    }
    let far = text::find_bytes(haystack, needle, 18446744073709551615u64)
    if far.ok || far.index != len(haystack) { return 3 }
    let empty = text::find_bytes(haystack, b"", 18446744073709551615u64)
    if !empty.ok || empty.index != len(haystack) { return 4 }
    0
}
]=])
gives(search "")

# Reads a file into room for 200,000 bytes and writes what it got to another. Then
# it says both counts and both statuses.
file(WRITE "${work}/copies.ery" "import std::args import std::fs import std::io import std::text
fn say(value: u64) -> u64 {
    let mut line = array(u8, 24)
    let n = text::format_u64(value, line).count
    line[n] = ' '
    io::write_all(line[..n + 1]).count
}
fn main() -> u64 {
    let mut name = array(u8, 100)
    let n = args::get(0, name).count
    let mut bytes = own(u8, 200000)
    let got = fs::read_file(name[..n], bytes)
    let mut said = say(got.count) + say(cast(u64, cast(u8, got.status)))
    let made = fs::create_file(b\"copy\", bytes[..got.count])
    said = said + say(made.count) + say(cast(u64, cast(u8, made.status)))
    if said < 8 { return 1 }
    0
}
")
foreach(size 0 1 255 256 65535 65536 65537 131072 199999 200000)
  string(REPEAT "x" ${size} bytes)
  file(WRITE "${work}/f${size}" "${bytes}")
  gives(copies "${size} 0 ${size} 0 " f${size})
  file(SIZE "${work}/copy" is)
  if(NOT is EQUAL size)
    message(FATAL_ERROR "the copy of ${size} bytes has ${is}")
  endif()
endforeach()
# One byte more than there is room for: what fits, and that it is not all.
string(REPEAT "x" 200001 bytes)
file(WRITE "${work}/f200001" "${bytes}")
gives(copies "200000 2 200000 0 " f200001)
