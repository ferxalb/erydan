# Programs with std::netx: that every engine does as the others, and on
# x86_64-linux what native ones have in place of a C library and what the linker
# makes of them.
if(TARGET ery_netx_linux)
  add_executable(netx_linux_test tests/conformance/netx_linux.c)
  target_include_directories(netx_linux_test PRIVATE include)
  add_test(NAME netx_linux COMMAND netx_linux_test)
  set_tests_properties(netx_linux PROPERTIES TIMEOUT 60)
  add_executable(elf_netx_test tests/conformance/elf_netx.c)
  target_link_libraries(elf_netx_test PRIVATE ery)
  target_include_directories(elf_netx_test PRIVATE compiler)
  set(elf_netx_tool $<TARGET_FILE:elf_netx_test>)
endif()
add_test(NAME netx_engines COMMAND ${CMAKE_COMMAND} -Dcli=$<TARGET_FILE:erydan>
  -Dtarget=${host_target} -Droot=${PROJECT_SOURCE_DIR} -Dcompiles=${native} -Ddirect=${links}
  -Dtool=${elf_netx_tool} -P ${PROJECT_SOURCE_DIR}/tests/differential/netx_engines.cmake)
set_tests_properties(netx_engines PROPERTIES TIMEOUT 120)
# The server of the edition as C, for where it is machine code without a backend
# named. serve and serve_conc hold the other to the same answers.
if(TARGET ery_netx_linux AND TARGET serve_test)
  add_test(NAME serve_c COMMAND serve_test $<TARGET_FILE:erydan>
    ${PROJECT_SOURCE_DIR}/examples/edition/api.ery c)
  add_test(NAME serve_conc_c COMMAND serve_conc_test $<TARGET_FILE:erydan>
    ${PROJECT_SOURCE_DIR}/examples/edition/concurrent_api.ery c)
  set_tests_properties(serve_c serve_conc_c PROPERTIES TIMEOUT 120
    RESOURCE_LOCK running_program)
endif()
