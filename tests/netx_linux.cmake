# Programs with std::netx: that every engine does as the others, and on
# x86_64-linux what native ones have in place of a C library and what the linker
# makes of them.
if(TARGET ery_netx_linux)
  add_executable(netx_linux_test tests/conformance/netx_linux.c)
  target_include_directories(netx_linux_test PRIVATE include)
  add_test(NAME netx_linux COMMAND netx_linux_test)
  set_tests_properties(netx_linux PROPERTIES TIMEOUT 60)
  # Names of hosts, with the runtime over the C library and a server of its own.
  add_executable(netx_names_test tests/conformance/netx_names.c ${linux_part_objects})
  add_dependencies(netx_names_test made)
  target_include_directories(netx_names_test PRIVATE include ${made})
  add_test(NAME netx_names COMMAND netx_names_test)
  set_tests_properties(netx_names PROPERTIES TIMEOUT 60)
  add_executable(elf_netx_test tests/conformance/elf_netx.c)
  target_link_libraries(elf_netx_test PRIVATE ery)
  target_include_directories(elf_netx_test PRIVATE compiler)
  # The runtime as a build without optimization has it, whatever this one is.
  add_library(ery_netx_unoptimized STATIC $<TARGET_PROPERTY:ery_netx_linux,SOURCES>)
  add_dependencies(ery_netx_unoptimized made)
  target_include_directories(ery_netx_unoptimized PRIVATE include runtime/netx)
  target_compile_options(ery_netx_unoptimized PRIVATE
    $<TARGET_PROPERTY:ery_netx_linux,COMPILE_OPTIONS> -O0)
  set_target_properties(ery_netx_unoptimized PROPERTIES OUTPUT_NAME ery_netx_linux
    ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/unoptimized)
  # The driver as a system with lib64 has it. One file of it knows the name.
  add_executable(erydan_lib64 driver/posix.c
    $<FILTER:$<TARGET_OBJECTS:erydan>,EXCLUDE,posix[.]c>)
  target_include_directories(erydan_lib64 PRIVATE $<TARGET_PROPERTY:erydan,INCLUDE_DIRECTORIES>)
  target_compile_options(erydan_lib64 PRIVATE $<TARGET_PROPERTY:erydan,COMPILE_OPTIONS>)
  target_compile_definitions(erydan_lib64 PRIVATE NETX_LIBDIR="../lib64/erydan"
    $<FILTER:$<TARGET_PROPERTY:erydan,COMPILE_DEFINITIONS>,EXCLUDE,^NETX_LIBDIR=>)
  target_link_libraries(erydan_lib64 PRIVATE $<TARGET_PROPERTY:erydan,LINK_LIBRARIES>)
  add_dependencies(erydan_lib64 erydan)
  set(linux_netx -Dtool=$<TARGET_FILE:elf_netx_test> -Darchive=$<TARGET_FILE:ery_netx_linux>
    -Dplain=$<TARGET_FILE:ery_netx_unoptimized> -Dcli64=$<TARGET_FILE:erydan_lib64>
    -Dbuild=${CMAKE_CURRENT_BINARY_DIR})
endif()
add_test(NAME netx_engines COMMAND ${CMAKE_COMMAND} -Dcli=$<TARGET_FILE:erydan>
  -Dtarget=${host_target} -Droot=${PROJECT_SOURCE_DIR} -Dcompiles=${native} -Ddirect=${links}
  ${linux_netx} -P ${PROJECT_SOURCE_DIR}/tests/differential/netx_engines.cmake)
set_tests_properties(netx_engines PROPERTIES TIMEOUT 120)
# Servers with a table of their own by the place in a handle.
if(native)
  add_executable(netx_servers_test tests/differential/netx_servers.c)
  if(links)
    set(also native)
  endif()
  add_test(NAME netx_servers COMMAND netx_servers_test $<TARGET_FILE:erydan>
    ${PROJECT_SOURCE_DIR}/examples/backend/api.ery
    ${PROJECT_SOURCE_DIR}/benchmarks/netx_server.ery ${also})
  set_tests_properties(netx_servers PROPERTIES TIMEOUT 120 RESOURCE_LOCK running_program)
endif()
# The server of the edition as C, for where it is machine code without a backend
# named. serve and serve_conc hold the other to the same answers.
if(TARGET ery_netx_linux AND TARGET serve_test)
  add_test(NAME serve_c COMMAND serve_test $<TARGET_FILE:erydan>
    ${PROJECT_SOURCE_DIR}/examples/edition/api.ery c)
  add_test(NAME serve_conc_c COMMAND serve_conc_test $<TARGET_FILE:erydan>
    ${PROJECT_SOURCE_DIR}/examples/edition/concurrent_api.ery c)
  add_test(NAME serve_burst_c COMMAND serve_burst_test $<TARGET_FILE:erydan> c)
  set_tests_properties(serve_c serve_conc_c serve_burst_c PROPERTIES TIMEOUT 120
    RESOURCE_LOCK running_program)
endif()
