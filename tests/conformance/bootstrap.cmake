# tooling/bootstrap.sh makes the product without CMake or make, which the sandbox
# of macOS keeps from being started, and the result is complete and up to date.
cmake_minimum_required(VERSION 4.5)
set(work "${CMAKE_CURRENT_BINARY_DIR}/bootstrap")
file(REMOVE_RECURSE "${work}")
file(MAKE_DIRECTORY "${work}")
set(out "${work}/out")
set(profile "(version 1)(allow default)(deny process-exec (regex #\"/(cmake|ctest|make|gmake|ninja)$\"))")
execute_process(COMMAND /usr/bin/sandbox-exec -p "${profile}" /usr/bin/env -i PATH=/usr/bin:/bin
  /bin/sh "${root}/tooling/bootstrap.sh" "${out}"
  TIMEOUT 500 RESULT_VARIABLE status OUTPUT_VARIABLE said ERROR_VARIABLE errors)
if(NOT status STREQUAL "0" OR NOT said MATCHES "built, 0 up to date")
  message(FATAL_ERROR "bootstrap: ${status}\n${said}${errors}")
endif()
# Nothing changed: nothing is started, which the kernel holds it to.
execute_process(COMMAND /usr/bin/sandbox-exec -p "(version 1)(allow default)(deny process-fork)"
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
