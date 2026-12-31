# examples/ewc through the shipped driver: as the interpreter runs it, as C and
# as native code. What each input has was counted by hand or follows from how it
# is made here, and lies around the 65,536 bytes that the program reads at once
# and the 1,048,576 of the largest file. Inputs: cli, root, native (there is a C
# compiler) and direct (the driver links native code).
cmake_minimum_required(VERSION 4.5)
include("${CMAKE_CURRENT_LIST_DIR}/common.cmake")
set(work "${CMAKE_CURRENT_BINARY_DIR}/ewc-cases")
file(REMOVE_RECURSE "${work}")
file(MAKE_DIRECTORY "${work}/in/directory")
set(source "${root}/examples/ewc/ewc.ery")
file(WRITE "${work}/run" "#!/bin/sh\nexec '${cli}' run '${source}' --app --allow-files -- \"$@\"\n")
file(CHMOD "${work}/run" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
set(ways run)
if(native)
  expect(0 "^$" build "${source}" --backend c --app --allow-files --out "${work}/c")
  list(APPEND ways c)
endif()
if(direct)
  expect(0 "^$" build "${source}" ${direct_to} --app --allow-files --out "${work}/direct")
  list(APPEND ways direct)
endif()
# A line of the shell by every way, with the program for `ewc`: its status, all
# of its output and all of its errors.
function(does status output error line)
  foreach(way IN LISTS ways)
    string(REGEX REPLACE "(^|[|] *)ewc" "\\1'${work}/${way}'" command "${line}")
    execute_process(COMMAND sh -c "${command}" WORKING_DIRECTORY "${work}/in" TIMEOUT 60
      RESULT_VARIABLE rc OUTPUT_VARIABLE got ERROR_VARIABLE err)
    if(NOT rc STREQUAL "${status}" OR NOT got STREQUAL "${output}" OR NOT err STREQUAL "${error}")
      message(FATAL_ERROR "${way}: ${line}: status ${rc}, not ${status}, with\n${got}${err}\nand not\n${output}${error}")
    endif()
  endforeach()
endfunction()

file(WRITE "${work}/in/a" "one two\n\tthree  four\nno end")
file(WRITE "${work}/in/b" "áéí ñ\n日本語 x\n")
file(WRITE "${work}/in/empty" "")
file(WRITE "${work}/in/-l" "a file\n")
file(CREATE_LINK a "${work}/in/link" SYMBOLIC)
# The word, the line and the character over the end of what is read at once.
string(REPEAT "x" 65534 most)
file(WRITE "${work}/in/across" "${most}é\nab cd\n")
file(WRITE "${work}/in/between" "${most} é ab\n")
string(REPEAT "12345 7\n" 131072 whole)
file(WRITE "${work}/in/whole" "${whole}")
file(WRITE "${work}/in/more" "${whole}.")

does(0 "2 6 27 a\n" "" "ewc a")
does(0 "2 4 22 b\n" "" "ewc b")
does(0 "0 0 0 empty\n" "" "ewc empty")
does(0 "2 6 27 a\n2 4 22 b\n0 0 0 empty\n4 10 49 total\n" "" "ewc a b empty")
does(0 "2 4 12 22 5 b\n" "" "ewc -lwmcL b")
does(0 "2 4 12 22 5 b\n" "" "ewc b -L --bytes -m --words --lines")
does(0 "2 a\n" "" "ewc --lines a")
does(0 "6 a\n" "" "ewc -w a")
does(0 "12 b\n" "" "ewc -m b")
does(0 "27 a\n" "" "ewc --chars a")
does(0 "12 a\n" "" "ewc --max-line-length a")
does(0 "12 a\n5 b\n12 total\n" "" "ewc -L a b")
# The first byte of a character that no text has, and one that goes on.
does(0 "1\n" "" "printf '\\300\\200' | ewc -m")
# The input, by itself and among names.
does(0 "2 6 27\n" "" "ewc <a")
does(0 "0 0 0\n" "" "ewc <empty")
does(0 "2 6 27 -\n" "" "ewc - <a")
does(0 "2 b\n2 -\n4 total\n" "" "ewc -l b - <a")
does(0 "1 -l\n" "" "ewc -l -- -l")
does(0 "2 3 65542 65543 65535\n" "" "cat across | ewc -lwmcL")
does(0 "1 3 65540 65541 65539\n" "" "cat between | ewc -lwmcL")
does(0 "2 3 65542 65543 65535 across\n" "" "ewc -lwmcL across")
# The largest file, and one byte more, which only the input may have.
does(0 "131072 262144 1048576 whole\n" "" "ewc whole")
# The interpreter's budget is less than so many characters one by one take.
set(every ${ways})
list(REMOVE_ITEM ways run)
does(0 "131072 262144 1048576 1048576 7 whole\n" "" "ewc -lwmcL whole")
set(ways ${every})
does(1 "" "ewc: more: more than 1048576 bytes, which only the input may have: ewc < NAME\n" "ewc more")
does(0 "131072 262145 1048577\n" "" "ewc <more")
# What cannot be read is said, and the others are counted all the same.
does(1 "2 a\n2 total\n"
  "ewc: nothing: no such file\newc: directory: not a regular file\newc: link: not a regular file\newc: ../a: not a name in this directory\n"
  "ewc -l nothing directory link ../a a")
# Options that are none.
does(2 "" "ewc: -lq: no such option. ewc --help lists them\n" "ewc a -lq")
does(2 "" "ewc: --line: no such option. ewc --help lists them\n" "ewc --line a")
string(REPEAT "n" 255 longest)
does(1 "" "ewc: ${longest}: no such file\n" "ewc ${longest}")
does(2 "" "ewc: an argument has more than 255 bytes\n" "ewc ${longest}n")
foreach(way IN LISTS ways)
  execute_process(COMMAND "${work}/${way}" --help TIMEOUT 60
    RESULT_VARIABLE rc OUTPUT_VARIABLE got ERROR_VARIABLE err)
  string(REGEX REPLACE "\n.*" "" first "${got}")
  if(NOT rc STREQUAL "0" OR NOT err STREQUAL "" OR NOT first STREQUAL "ewc [-lwmcL] [NAME]...")
    message(FATAL_ERROR "${way}: --help: status ${rc}, with\n${got}${err}")
  endif()
endforeach()
if(EXISTS /dev/full)
  does(3 "" "" "ewc a >/dev/full")
endif()
