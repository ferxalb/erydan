# Self-hosted Erydan parts built by `stage` before `ery_self`, `ery_wasm` and `erydan`.
# Nothing that `stage` links depends on what this file builds. On a host with native
# libraries `stage` emits a verified object and header; elsewhere it emits C. A cross
# build runs `stage` via CMAKE_CROSSCOMPILING_EMULATOR.
option(ERYDAN_C_PARTS "Build the parts in Erydan by way of C, for reference" OFF)
set(parts_target)
if(NOT ERYDAN_C_PARTS AND NOT CMAKE_CROSSCOMPILING AND CMAKE_SIZEOF_VOID_P EQUAL 8
   AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64|arm64)$")
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_SYSTEM_PROCESSOR STREQUAL "arm64")
    set(parts_target x86_64-linux)
  elseif(APPLE AND CMAKE_SYSTEM_PROCESSOR STREQUAL "arm64" AND
         (NOT CMAKE_OSX_ARCHITECTURES OR CMAKE_OSX_ARCHITECTURES STREQUAL "arm64"))
    set(parts_target aarch64-macos)
  elseif(APPLE AND CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64" AND
         (NOT CMAKE_OSX_ARCHITECTURES OR CMAKE_OSX_ARCHITECTURES STREQUAL "x86_64"))
    set(parts_target x86_64-macos)
  endif()
endif()
add_executable(stage tooling/stage.c)
target_link_libraries(stage PRIVATE ery)
# tests/harness.cmake plants defects in the compiler and still needs the parts, to
# run the suites that say so. It names a stage that was built without one.
set(ERYDAN_STAGE "" CACHE FILEPATH "Another build of stage that makes the parts, for tests")
set(maker stage)
set(stage_command "$<TARGET_FILE:stage>")
if(ERYDAN_STAGE)
  set(maker "${ERYDAN_STAGE}")
  set(stage_command "${ERYDAN_STAGE}")
elseif(CMAKE_CROSSCOMPILING)
  set(stage_command "${CMAKE_CROSSCOMPILING_EMULATOR};${stage_command}")
endif()
set(made ${CMAKE_CURRENT_BINARY_DIR}/made)
file(MAKE_DIRECTORY ${made})
# erydan_part(FILE.c ROOT [MODULE...]): FILE.c includes what is made of these
# files of tooling/erydan, and what links FILE.c links ${ROOT_object} too.
set(parts)
set(part_rules "")
function(erydan_part file root)
  set(target ${parts_target})
  if(file IN_LIST linux_wrappers)
    set(target x86_64-linux)
  endif()
  list(TRANSFORM ARGN PREPEND ${PROJECT_SOURCE_DIR}/tooling/erydan/)
  list(TRANSFORM ARGN APPEND .ery)
  set(sources ${PROJECT_SOURCE_DIR}/tooling/erydan/${root}.ery ${ARGN})
  if(target)
    set(out ${made}/${root}_part.o ${made}/${root}_part.h)
    set(included ${made}/${root}_part.h)
    set(${root}_object ${made}/${root}_part.o PARENT_SCOPE)
  else()
    set(out ${made}/${root}_part.c)
    set(included ${out})
  endif()
  string(APPEND part_rules "set(target \"${target}\")\n"
    "make_part(${root} [==[${sources}]==] [==[${out}]==])\n")
  set(part_rules "${part_rules}" PARENT_SCOPE)
  # The wrapper compiles against the declaration. The native object is a
  # separate link input, so changing it alone does not recompile the wrapper.
  set_source_files_properties(${file} PROPERTIES OBJECT_DEPENDS "${included}"
    INCLUDE_DIRECTORIES "${made};${PROJECT_SOURCE_DIR}/tooling/erydan")
  set(parts ${parts} ${out} PARENT_SCOPE)
endfunction()
# What is linked with programs for Linux has no C library, which C that is made of a
# part needs. So these parts are machine code in every build.
set(linux_wrappers)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING AND CMAKE_SIZEOF_VOID_P EQUAL 8
   AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$")
  foreach(line IN LISTS source_lines)
    if(line MATCHES "^linux part ([A-Za-z0-9_./-]+) ([a-z_0-9 ]+)$")
      list(APPEND linux_wrappers ${CMAKE_MATCH_1})
      separate_arguments(part_names UNIX_COMMAND "${CMAKE_MATCH_2}")
      erydan_part(${CMAKE_MATCH_1} ${part_names})
      list(GET part_names 0 root)
      list(APPEND linux_part_objects ${${root}_object})
    endif()
  endforeach()
endif()
set(wrappers)
foreach(line IN LISTS source_lines)
  if(line MATCHES "^part ([A-Za-z0-9_./-]+) ([a-z_0-9 ]+)$")
    list(APPEND wrappers ${CMAKE_MATCH_1})
    separate_arguments(part_names UNIX_COMMAND "${CMAKE_MATCH_2}")
    erydan_part(${CMAKE_MATCH_1} ${part_names})
  endif()
endforeach()
if(linux_wrappers)
  set_property(SOURCE ${linux_wrappers} APPEND PROPERTY
    COMPILE_DEFINITIONS ERYDAN_NATIVE_PARTS)
endif()
if(parts_target)
  set_property(SOURCE ${wrappers} APPEND PROPERTY
    COMPILE_DEFINITIONS ERYDAN_NATIVE_PARTS)
endif()
set(part_manifest "${CMAKE_CURRENT_BINARY_DIR}/parts-$<CONFIG>.cmake")
file(GENERATE OUTPUT "${part_manifest}" CONTENT "${part_rules}")
add_custom_target(made
  COMMAND "${CMAKE_COMMAND}" "-Dstage_command=${stage_command}"
    "-Dmade=${made}" "-Dmanifest=${part_manifest}"
    -P "${CMAKE_CURRENT_LIST_DIR}/make-parts.cmake"
  DEPENDS ${maker} BYPRODUCTS ${parts} VERBATIM)
