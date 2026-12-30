# The checks beyond the registered suites of one build, which tooling/affected.cmake
# selects for a change and exhaustive.yml runs. Run from the root.
#
#   cmake -Dpart=PART -Dwork=DIR [-Djobs=N] [-Dshard=N -Dshards=M] [-Dsystem=ON]
#     [-Dfiles=FILE;...] [-Donly=NUMBER;...] -P tooling/exhaustive.cmake
#
# campaigns   every program of the four campaigns through the C backend as well, on Linux x86_64
# mutation    longer mutation, model and differential runs with other counts, on Linux x86_64
# sanitizers  every suite of a build with ASan and UBSan, on this host
# defects     tests/defects.cmake, or shard N of M of it. With system=ON only the defects that need
#             the system of this host, which is how macOS runs it. With files or only, those in
#             these sources or with these numbers
#
# DIR must not exist.
cmake_minimum_required(VERSION 4.5)
if(NOT work OR EXISTS "${work}")
  message(FATAL_ERROR "work must name a directory that does not exist")
endif()
get_filename_component(work "${work}" ABSOLUTE)
if(NOT DEFINED jobs)
  set(jobs 2)
endif()
function(step seconds)
  execute_process(COMMAND ${ARGN} TIMEOUT ${seconds} COMMAND_ERROR_IS_FATAL ANY)
endfunction()
if(part STREQUAL "defects")
  if(NOT DEFINED shards)
    set(shard 0)
    set(shards 1)
  endif()
  # Not by step, which would take a list apart.
  execute_process(COMMAND "${CMAKE_COMMAND}" "-Dwork=${work}" -Dpart=${shard} -Dparts=${shards}
    "-Dsystem=${system}" "-Dfiles=${files}" "-Donly=${only}" -P tests/defects.cmake
    TIMEOUT 36000 COMMAND_ERROR_IS_FATAL ANY)
  return()
endif()
if(NOT part MATCHES "^(campaigns|mutation|sanitizers)$")
  message(FATAL_ERROR "part is campaigns, mutation, sanitizers or defects")
endif()
set(build "${work}/build")
set(options -DEXHAUSTIVE=ON)
if(part STREQUAL "sanitizers")
  set(options -DSANITIZE=ON)
  # The code that GCC makes for ASan on Linux arm64 finds the use of a local
  # after its function returned so slowly that suites run out of time. Clang
  # makes the same check at the usual cost, so no check is turned off here.
  cmake_host_system_information(RESULT processor QUERY OS_PLATFORM)
  if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND processor STREQUAL "aarch64")
    list(APPEND options -DCMAKE_C_COMPILER=clang)
  endif()
endif()
step(180 "${CMAKE_COMMAND}" -S . -B "${build}" -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release ${options})
step(900 "${CMAKE_COMMAND}" --build "${build}" --parallel ${jobs})
if(part STREQUAL "sanitizers")
  step(3600 "${CMAKE_CTEST_COMMAND}" --test-dir "${build}" --parallel ${jobs}
    --no-tests=error --output-on-failure)
  return()
endif()
if(part STREQUAL "campaigns")
  step(14400 "${CMAKE_CTEST_COMMAND}" --test-dir "${build}" -R "^campaign_" --parallel ${jobs}
    --no-tests=error --output-on-failure)
  return()
endif()
file(MAKE_DIRECTORY "${work}/mutants")
step(3600 "${build}/mutant_test" "${build}/erydan" "${work}/mutants" 10 1)
step(3600 "${build}/flow_test" 2000000 2)
step(3600 "${build}/context_test" 200000)
step(3600 "${build}/separate_test" 1000000)
step(3600 "${build}/streams_generated" 1000000 4)
step(3600 "${build}/access_generated" 1000000 4)
message(STATUS "exhaustive mutation runs passed")
