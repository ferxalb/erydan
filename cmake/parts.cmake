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
  list(TRANSFORM ARGN PREPEND ${PROJECT_SOURCE_DIR}/tooling/erydan/)
  list(TRANSFORM ARGN APPEND .ery)
  set(sources ${PROJECT_SOURCE_DIR}/tooling/erydan/${root}.ery ${ARGN})
  if(parts_target)
    set(out ${made}/${root}_part.o ${made}/${root}_part.h)
    set(included ${made}/${root}_part.h)
    set(${root}_object ${made}/${root}_part.o PARENT_SCOPE)
  else()
    set(out ${made}/${root}_part.c)
    set(included ${out})
  endif()
  string(APPEND part_rules "make_part(${root} [==[${sources}]==] [==[${out}]==])\n")
  set(part_rules "${part_rules}" PARENT_SCOPE)
  # The wrapper compiles against the declaration. The native object is a
  # separate link input, so changing it alone does not recompile the wrapper.
  set_source_files_properties(${file} PROPERTIES OBJECT_DEPENDS "${included}"
    INCLUDE_DIRECTORIES "${made};${PROJECT_SOURCE_DIR}/tooling/erydan")
  set(parts ${parts} ${out} PARENT_SCOPE)
endfunction()
erydan_part(driver/sha256.c revision sha256)
erydan_part(driver/archive.c archive)
erydan_part(driver/inspect.c inspect)
erydan_part(driver/command.c command)
erydan_part(driver/project.c manifest)
erydan_part(driver/format.c format)
erydan_part(compiler/backend/native/x64/form_part.c x64_form)
erydan_part(compiler/backend/native/image_part.c elf_image)
erydan_part(compiler/backend/native/elf_part.c elf_object)
erydan_part(compiler/backend/wasm/emit.c wasm_module wasm_function wasm_code wasm_flow wasm_bytes)
erydan_part(compiler/backend/wasm/check.c wasm_check wasm_body wasm_read)
if(parts_target)
  set_property(SOURCE driver/sha256.c driver/archive.c driver/inspect.c driver/command.c
    driver/project.c driver/format.c
    compiler/backend/native/x64/form_part.c
    compiler/backend/native/image_part.c
    compiler/backend/native/elf_part.c
    compiler/backend/wasm/emit.c compiler/backend/wasm/check.c APPEND PROPERTY
    COMPILE_DEFINITIONS ERYDAN_NATIVE_PARTS)
endif()
set(part_manifest "${CMAKE_CURRENT_BINARY_DIR}/parts-$<CONFIG>.cmake")
file(GENERATE OUTPUT "${part_manifest}" CONTENT "${part_rules}")
add_custom_target(made
  COMMAND "${CMAKE_COMMAND}" "-Dstage_command=${stage_command}"
    "-Dtarget=${parts_target}" "-Dmade=${made}" "-Dmanifest=${part_manifest}"
    -P "${CMAKE_CURRENT_LIST_DIR}/make-parts.cmake"
  DEPENDS ${maker} BYPRODUCTS ${parts} VERBATIM)
