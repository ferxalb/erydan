# tooling/build over a small product of its own: what it runs, what it leaves
# alone, and what it refuses. `builder` is ery-build and `stage` makes the parts.
cmake_minimum_required(VERSION 4.5)
set(work "${CMAKE_CURRENT_BINARY_DIR}/builder")
file(REMOVE_RECURSE "${work}")
set(root "${work}/root")
set(out "${work}/out")
file(MAKE_DIRECTORY "${root}/tooling/erydan" "${root}/src")
set(product "${out}/program")

file(WRITE "${root}/tooling/erydan/unit.ery" "pub fn value() -> u64 { 40u64 }\nfn main() { 0 }\n")
file(WRITE "${root}/src/deep.h" "#define TWO 2\n")
file(WRITE "${root}/src/shallow.h" "#include \"deep.h\"\n")
file(WRITE "${root}/src/other.c" "int other(void);\nint other(void) { return 0; }\n")
file(WRITE "${root}/src/main.c" [=[#include "shallow.h"
#include "unit_part.h"
int other(void);
int main(void) {
  uint64_t v = 0;
  return ery_value(&v).code ? 1 : (int)v + TWO + other();
}
]=])
set(recipe_head "cflags -std=c17 -O1\nsource app src/main.c\nsource app src/other.c\npart src/main.c unit\n")
set(recipe_tail "program program app\ngoal program\n")
file(WRITE "${root}/recipe.txt" "${recipe_head}${recipe_tail}")

# The program that makes parts, as a script, so that another one with other
# bytes can stand in for it.
function(write_maker name before)
  file(WRITE "${work}/${name}" "#!/bin/sh\n${before}exec \"${stage}\" \"$@\"\n")
  file(CHMOD "${work}/${name}" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
endfunction()
write_maker(maker "")

function(build expected)
  cmake_parse_arguments(PARSE_ARGV 1 with "" "MAKER;OUT" "")
  set(maker "${work}/maker")
  if(with_MAKER)
    set(maker "${work}/${with_MAKER}")
  endif()
  set(to "${out}")
  if(with_OUT)
    set(to "${with_OUT}")
  endif()
  execute_process(COMMAND "${builder}" --root "${root}" --out "${to}" --recipe recipe.txt
    --maker "${maker}" --explain ${with_UNPARSED_ARGUMENTS}
    TIMEOUT 60 RESULT_VARIABLE status OUTPUT_VARIABLE said ERROR_VARIABLE errors)
  if(NOT status STREQUAL "${expected}")
    message(FATAL_ERROR "expected ${expected}, got ${status}: ${said}${errors}")
  endif()
  set(said "${said}" PARENT_SCOPE)
  set(errors "${errors}" PARENT_SCOPE)
endfunction()
function(said_that pattern)
  if(NOT "${said}${errors}" MATCHES "${pattern}")
    message(FATAL_ERROR "not said: ${pattern}\n${said}${errors}")
  endif()
endfunction()
function(said_not pattern)
  if("${said}${errors}" MATCHES "${pattern}")
    message(FATAL_ERROR "said: ${pattern}\n${said}${errors}")
  endif()
endfunction()
function(gives value)
  execute_process(COMMAND "${product}" TIMEOUT 10 RESULT_VARIABLE status)
  if(NOT status STREQUAL "${value}")
    message(FATAL_ERROR "the program gives ${status}, not ${value}")
  endif()
endfunction()
function(stamps result)
  file(GLOB_RECURSE files "${out}/*")
  list(SORT files)
  set(all "")
  foreach(file IN LISTS files)
    file(TIMESTAMP "${file}" at "%s")
    file(SHA256 "${file}" digest)
    string(APPEND all "${file} ${at} ${digest}\n")
  endforeach()
  set(${result} "${all}" PARENT_SCOPE)
endfunction()

# From nothing.
build(0)
said_that("4 built, 0 up to date")
gives(42)

# Nothing changed: no process, and no file is written.
stamps(before)
execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 1.1)
build(0)
said_that("0 built, 4 up to date, 0 processes")
stamps(after)
if(NOT before STREQUAL after)
  message(FATAL_ERROR "a build without changes wrote a file")
endif()

# A header that another includes: what reads it, and what follows from that.
file(WRITE "${root}/src/deep.h" "#define TWO 3\n")
build(0 --plan)
said_that("run obj/src/main.c.o: input changed")
said_that("may run program")
said_not("run obj/src/other.c.o")
gives(42)
build(0)
said_that("2 built, 2 up to date")
gives(43)

# A change that does not change the object goes no further.
file(APPEND "${root}/src/other.c" "\n")
build(0)
said_that("run obj/src/other.c.o")
said_that("1 built, 3 up to date")

# Another maker of parts: the part is made again, and the same products stop it
# there.
write_maker(changed "# another\n")
build(0 MAKER changed)
said_that("run made/unit_part.o")
said_that("1 built, 3 up to date")
build(0)

# Products that somebody changed are made again.
foreach(victim "${product}" "${out}/obj/src/main.c.o" "${out}/made/unit_part.o"
    "${out}/made/unit_part.h")
  file(WRITE "${victim}" "planted")
  build(0)
  said_that("run [^\n]+ \\(4\\)")
  gives(43)
endforeach()
file(REMOVE "${product}")
build(0)
gives(43)

# A record that was damaged says nothing, and everything is made again.
file(APPEND "${out}/state" "planted\n")
build(0)
said_that("4 built, 0 up to date")

# A source that does not compile, and one that is not there: what was built
# stays as it was.
file(SHA256 "${product}" good)
file(RENAME "${root}/src/other.c" "${work}/other.c")
build(1)
said_that("missing: src/other.c|src/other.c: a file that the build needs is missing")
file(WRITE "${root}/src/other.c" "int other(void) { return ;\n")
build(1)
file(SHA256 "${product}" kept)
if(NOT good STREQUAL kept)
  message(FATAL_ERROR "a failed build changed the program")
endif()
file(RENAME "${work}/other.c" "${root}/src/other.c")
build(0)
gives(43)

# Stopped while a tool runs: nothing half made is left, and the next run ends it.
write_maker(stops "kill -TERM $PPID\nsleep 5\n")
build(130 MAKER stops)
file(SHA256 "${product}" kept)
if(NOT good STREQUAL kept)
  message(FATAL_ERROR "an interrupted build changed the program")
endif()
build(0)
gives(43)
file(GLOB left "${out}/.work-*")
if(left)
  message(FATAL_ERROR "scratch was left: ${left}")
endif()

# A tool that fails without a word: how it ended is said.
write_maker(ends "exit 7\n")
build(1 MAKER ends)
said_that("/ends: ended with status 7\n.*unit_part.o: was not built")
write_maker(dies "kill -KILL $$\n")
build(1 MAKER dies)
said_that("/dies: was ended by signal 9\n.*unit_part.o: was not built")
build(0)
gives(43)

# What the recipe no longer has is removed.
file(WRITE "${root}/src/main.c" [=[#include "unit_part.h"
int main(void) {
  uint64_t v = 0;
  return ery_value(&v).code ? 1 : (int)v;
}
]=])
file(WRITE "${root}/recipe.txt"
  "cflags -std=c17 -O1\nsource app src/main.c\npart src/main.c unit\n${recipe_tail}")
build(0)
gives(40)
if(EXISTS "${out}/obj/src/other.c.o")
  message(FATAL_ERROR "a product of an action that is gone was kept")
endif()

# A program that would make the parts that it is made of.
file(WRITE "${root}/recipe.txt" "${recipe_head}maker program\n${recipe_tail}")
execute_process(COMMAND "${builder}" --root "${root}" --out "${out}" --recipe recipe.txt
  TIMEOUT 60 RESULT_VARIABLE status ERROR_VARIABLE errors)
if(NOT status STREQUAL "1" OR NOT errors MATCHES "needs itself")
  message(FATAL_ERROR "a cycle: ${status} ${errors}")
endif()
file(WRITE "${root}/recipe.txt" "${recipe_head}${recipe_tail}")

# A line of another system is left out, and a group that is apart has objects of
# its own from a source that another group has too.
file(WRITE "${root}/src/host.c" [=[#if defined(ON_MACOS) != defined(__APPLE__) || defined(ON_LINUX) != defined(__linux__)
#error "a line of another system"
#endif
int one(void);
int two(void);
int main(void) { return 10 * one() + two(); }
]=])
file(WRITE "${root}/src/both.c" "int NAME(void);\nint NAME(void) { return VALUE; }\n")
file(WRITE "${root}/apart.txt" "cflags -std=c17 -O1
macos define src/host.c ON_MACOS
linux define src/host.c ON_LINUX
source app src/host.c
source app src/both.c
source second src/both.c
define app NAME=one
define app VALUE=3
define second NAME=two
define second VALUE=4
apart second
archive libsecond.a second
program host app @/libsecond.a
macos goal host
linux goal host
")
execute_process(COMMAND "${builder}" --root "${root}" --out "${work}/apart" --recipe apart.txt
  TIMEOUT 60 RESULT_VARIABLE status OUTPUT_VARIABLE said ERROR_VARIABLE errors)
if(NOT status STREQUAL "0" OR NOT said MATCHES "^5 built, 0 up to date")
  message(FATAL_ERROR "systems and apart: ${status} ${said}${errors}")
endif()
execute_process(COMMAND "${work}/apart/host" TIMEOUT 10 RESULT_VARIABLE status)
if(NOT status STREQUAL "34")
  message(FATAL_ERROR "a group that is apart gives ${status}, not 34")
endif()

# An output that others may write, or with files that are not of a build.
file(MAKE_DIRECTORY "${work}/open" "${work}/foreign")
file(CHMOD "${work}/open" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_WRITE)
build(1 OUT "${work}/open")
said_that("only its owner writes")
file(WRITE "${work}/foreign/mine" "keep")
file(CHMOD "${work}/foreign" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
build(1 OUT "${work}/foreign")
said_that("no directory of ery-build")
file(READ "${work}/foreign/mine" mine)
if(NOT mine STREQUAL "keep")
  message(FATAL_ERROR "a foreign directory was touched")
endif()

# A file called lock does not make a directory one of a build.
file(MAKE_DIRECTORY "${work}/locked")
file(CHMOD "${work}/locked" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
file(WRITE "${work}/locked/lock" "mine")
build(1 OUT "${work}/locked")
said_that("no directory of ery-build")

# A record with the right digest that names a file outside is dropped as a whole.
file(WRITE "${work}/victim" "keep")
string(REPEAT "0" 64 zeros)
set(record "erydan-build 1\nr ${zeros} @/gone\no ${zeros} @/../victim\n")
string(SHA256 digest "${record}")
file(WRITE "${out}/state" "${record}= ${digest}\n")
build(0)
said_that("4 built, 0 up to date")
if(NOT EXISTS "${work}/victim")
  message(FATAL_ERROR "a record removed a file outside the output")
endif()

# Two builds into one directory at once: one waits, and neither disturbs the
# other. The maker is slow enough that they meet.
write_maker(slow "sleep 1\n")
file(REMOVE_RECURSE "${out}")
execute_process(COMMAND /bin/sh -c
  "\"$1\" --root \"$2\" --out \"$3\" --recipe recipe.txt --maker \"$4\" > \"$5/a.out\" 2> \"$5/a.err\" & p1=$!; \"$1\" --root \"$2\" --out \"$3\" --recipe recipe.txt --maker \"$4\" > \"$5/b.out\" 2> \"$5/b.err\" & p2=$!; wait \"$p1\"; s1=$?; wait \"$p2\"; s2=$?; echo \"$s1;$s2\""
  sh "${builder}" "${root}" "${out}" "${work}/slow" "${work}"
  TIMEOUT 60 OUTPUT_VARIABLE statuses OUTPUT_STRIP_TRAILING_WHITESPACE)
file(READ "${work}/a.out" out_a)
file(READ "${work}/b.out" out_b)
file(READ "${work}/a.err" err_a)
file(READ "${work}/b.err" err_b)
set(combined "${out_a}${out_b}")
if(NOT statuses STREQUAL "0;0"
   OR NOT err_a STREQUAL "" OR NOT err_b STREQUAL ""
   OR NOT combined MATCHES "4 built, 0 up to date"
   OR NOT combined MATCHES "0 built, 4 up to date, 0 processes")
  message(FATAL_ERROR "two builds at once: ${statuses}\nA: ${out_a}${err_a}\nB: ${out_b}${err_b}")
endif()
gives(40)

# A kill that cannot be caught: the next run clears the scratch and ends it.
write_maker(killed "kill -KILL $PPID\nexit 1\n")
file(APPEND "${root}/tooling/erydan/unit.ery" "\n")
execute_process(COMMAND "${builder}" --root "${root}" --out "${out}" --recipe recipe.txt
  --maker "${work}/killed" TIMEOUT 60 RESULT_VARIABLE status OUTPUT_QUIET ERROR_QUIET)
if(status STREQUAL "0")
  message(FATAL_ERROR "a killed build succeeded")
endif()
file(GLOB left "${out}/.work-*")
if(NOT left)
  message(FATAL_ERROR "the kill left no scratch, so recovery was not tried")
endif()
build(0)
gives(40)
file(GLOB left "${out}/.work-*")
if(left)
  message(FATAL_ERROR "scratch was left: ${left}")
endif()

# The bootstrap runs what it compiles there, so it takes the same directories.
# It refuses these before it compiles anything.
foreach(bad open locked)
  execute_process(COMMAND /bin/sh "${CMAKE_CURRENT_LIST_DIR}/../../tooling/bootstrap.sh"
    "${work}/${bad}" TIMEOUT 30 RESULT_VARIABLE status ERROR_VARIABLE errors)
  if(NOT status STREQUAL "1" OR NOT errors MATCHES "only you write|no directory of ery-build")
    message(FATAL_ERROR "bootstrap took ${bad}: ${status} ${errors}")
  endif()
endforeach()

# A list that its table has no room for is refused, whether one line or more have it.
foreach(verb goal libraries frameworks)
  foreach(one "a b c d e f g h i j k l m n o p q" "a b c d e f g h i j k l m n o p\n${verb} q")
    file(WRITE "${root}/long.txt" "${recipe_head}program program app\n${verb} ${one}\n")
    execute_process(COMMAND "${builder}" --root "${root}" --out "${work}/long" --recipe long.txt
      TIMEOUT 30 RESULT_VARIABLE rc OUTPUT_VARIABLE log ERROR_VARIABLE err)
    if(rc EQUAL 0 OR NOT err MATCHES "a line that is not understood")
      message(FATAL_ERROR "a list of 17 after ${verb}: ${rc} ${log} ${err}")
    endif()
  endforeach()
endforeach()
