# What a server of the edition does when a socket cannot be watched as it asks.
# First tests/conformance/serve_watch.c, whose clients are real and whose system
# refuses. Then tests/differential/serve_watch.ery, which puts a handle that
# names no socket in place of one of the server, in the interpreter, as C and as
# machine code, each against the answers that the program states. It is given
# the number of its case, and ends with 42 or with the number of what is wrong.
# Inputs: cli, target, root, tool, compiles and direct.
include("${CMAKE_CURRENT_LIST_DIR}/common.cmake")
execute_process(COMMAND "${tool}" TIMEOUT 60 COMMAND_ERROR_IS_FATAL ANY)
set(work "${CMAKE_CURRENT_BINARY_DIR}/serve-watch-cases")
file(REMOVE_RECURSE "${work}")
file(MAKE_DIRECTORY "${work}")
set(source "${root}/tests/differential/serve_watch.ery")
function(answers name)
  foreach(case RANGE 7)
    set(said "^$")
    if(case GREATER 5) # the listener, and with it the server, is given up
      set(said "^server event registration failed\n$")
    endif()
    execute_process(COMMAND ${ARGN} ${case} TIMEOUT 25 RESULT_VARIABLE rc
      OUTPUT_VARIABLE output ERROR_VARIABLE err)
    if(NOT rc EQUAL 42 OR NOT err MATCHES "${said}"
       OR NOT output MATCHES "^listening on [^ \n]+\n$")
      message(FATAL_ERROR "${name}, case ${case}: ${rc} ${output} ${err}")
    endif()
  endforeach()
endfunction()
answers(interpreter "${cli}" run "${source}" --app --allow-net --)
if(compiles)
  expect(0 "^$" build "${source}" --backend c --app --allow-net --out "${work}/c")
  answers(c "${work}/c")
endif()
if(direct)
  expect(0 "^$" build "${source}" ${direct_to} --app --allow-net --out "${work}/native")
  answers(native "${work}/native")
endif()
