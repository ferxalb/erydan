# The modules of the library for the other side of a server, each with answers
# written out, in the interpreter, as C and as machine code for this host.
add_executable(store_test tests/conformance/store.c tests/conformance/store_disk.c
  tests/conformance/store_followed.c tests/conformance/emulate.c)
target_include_directories(store_test PRIVATE include compiler)
target_link_libraries(store_test PRIVATE once ery)
add_test(NAME store COMMAND store_test)
add_executable(ambient_test tests/conformance/ambient.c
  tests/conformance/ambient_followed.c tests/conformance/emulate.c)
target_include_directories(ambient_test PRIVATE include compiler)
target_link_libraries(ambient_test PRIVATE once ery)
add_test(NAME ambient COMMAND ambient_test)
if(UNIX AND NOT CMAKE_CROSSCOMPILING)
  add_executable(store_race tests/conformance/store_race.c)
  if(APPLE AND CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64")
    add_executable(store_darwin_test tests/conformance/store_darwin.c)
    target_include_directories(store_darwin_test PRIVATE include compiler)
    target_link_libraries(store_darwin_test PRIVATE ery)
    add_test(NAME store_darwin COMMAND store_darwin_test)
  endif()
  set(store_sync "")
  if(APPLE)
    add_library(store_sync SHARED tests/conformance/store_sync.c)
    set(store_sync $<TARGET_FILE:store_sync>)
  endif()
  foreach(suite std_encoding std_crypto std_client std_ambient edition_2027)
    add_test(NAME ${suite} COMMAND ${CMAKE_COMMAND}
      -Dcli=$<TARGET_FILE:erydan> -Droot=${PROJECT_SOURCE_DIR}
      -Dnative=${native} -Ddirect=${links_all} -Dtarget=${host_target}
      -P ${PROJECT_SOURCE_DIR}/tests/differential/${suite}.cmake)
  endforeach()
  # The driver on a host without a C compiler.
  add_executable(bare_erydan driver/posix.c
    "$<FILTER:$<TARGET_OBJECTS:erydan>,EXCLUDE,/posix[.]c[.]>")
  add_dependencies(bare_erydan erydan)
  target_include_directories(bare_erydan PRIVATE $<TARGET_PROPERTY:erydan,INCLUDE_DIRECTORIES>)
  target_link_libraries(bare_erydan PRIVATE $<TARGET_PROPERTY:erydan,LINK_LIBRARIES>)
  target_compile_definitions(bare_erydan PRIVATE ERY_FIXED_TOOLS=1 HOST_CC="/none/cc"
    "$<FILTER:$<TARGET_PROPERTY:erydan,COMPILE_DEFINITIONS>,EXCLUDE,^HOST_CC=>")
  add_test(NAME std_store COMMAND ${CMAKE_COMMAND}
    -Dcli=$<TARGET_FILE:erydan> -Droot=${PROJECT_SOURCE_DIR}
    -Dnative=${native} -Ddirect=${links_all} -Dtarget=${host_target}
    -Drace_tool=$<TARGET_FILE:store_race> -Dsync_tool=${store_sync}
    -Dbare=$<TARGET_FILE:bare_erydan>
    -P ${PROJECT_SOURCE_DIR}/tests/differential/std_store.cmake)
endif()
