# tooling/bootstrap.sh makes the product without CMake or make, and the result is
# complete and up to date. On macOS its sandbox keeps those from being started. On
# Linux the script gets a directory with the programs that it names and no other,
# and `forkless` is what runs a program that can start no process.
cmake_minimum_required(VERSION 4.5)
set(work "${CMAKE_CURRENT_BINARY_DIR}/bootstrap")
file(REMOVE_RECURSE "${work}")
file(MAKE_DIRECTORY "${work}")
set(out "${work}/out")
if(forkless)
  set(tools "${work}/tools")
  file(MAKE_DIRECTORY "${tools}")
  # `as` and `ld` are for the C compiler, which looks for them by this path too.
  foreach(name as awk cat cp dirname head id ld ls mkdir mktemp od rm sh tr uname)
    find_program(at_${name} ${name} PATHS /usr/bin /bin NO_DEFAULT_PATH REQUIRED)
    file(CREATE_LINK "${at_${name}}" "${tools}/${name}" SYMBOLIC)
  endforeach()
  set(without_make /usr/bin/env -i "PATH=${tools}")
  set(without_fork "${forkless}")
  execute_process(COMMAND "${forkless}" TIMEOUT 10 COMMAND_ERROR_IS_FATAL ANY)
else()
  set(profile "(version 1)(allow default)(deny process-exec (regex #\"/(cmake|ctest|make|gmake|ninja)$\"))")
  set(without_make /usr/bin/sandbox-exec -p "${profile}" /usr/bin/env -i PATH=/usr/bin:/bin)
  set(without_fork /usr/bin/sandbox-exec -p "(version 1)(allow default)(deny process-fork)")
endif()
execute_process(COMMAND ${without_make}
  /bin/sh "${root}/tooling/bootstrap.sh" "${out}"
  TIMEOUT 500 RESULT_VARIABLE status OUTPUT_VARIABLE said ERROR_VARIABLE errors)
if(NOT status STREQUAL "0" OR NOT said MATCHES "built, 0 up to date")
  message(FATAL_ERROR "bootstrap: ${status}\n${said}${errors}")
endif()
# Nothing changed: nothing is started, which the kernel holds it to.
execute_process(COMMAND ${without_fork}
  "${out}/ery-build" --root "${root}" --out "${out}"
  TIMEOUT 30 RESULT_VARIABLE status OUTPUT_VARIABLE said ERROR_VARIABLE errors)
if(NOT status STREQUAL "0" OR NOT said MATCHES "^0 built, [0-9]+ up to date, 0 processes")
  message(FATAL_ERROR "no-op: ${status}\n${said}${errors}")
endif()
execute_process(COMMAND "${out}/erydan" build "${root}/examples/calculate.ery" --backend native
  --target ${target} --out "${work}/calculate" TIMEOUT 60 COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${work}/calculate" TIMEOUT 10 RESULT_VARIABLE status OUTPUT_VARIABLE said)
if(NOT status STREQUAL "0" OR NOT said MATCHES "^42")
  message(FATAL_ERROR "the native program: ${status} ${said}")
endif()
file(REMOVE_RECURSE "${work}")
