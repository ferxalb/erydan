# Focused tests for runtime reliability, streaming, and typed JSON models.
if(UNIX AND NOT CMAKE_CROSSCOMPILING)
  add_executable(serve_conc_test tests/differential/serve_conc.c)
  add_test(NAME serve_conc COMMAND serve_conc_test $<TARGET_FILE:erydan>
    ${PROJECT_SOURCE_DIR}/examples/edition/concurrent_api.ery)
  set_tests_properties(serve_conc PROPERTIES TIMEOUT 120 RESOURCE_LOCK running_program)

  # More than the server takes at once: requests, bodies and clients.
  add_executable(serve_burst_test tests/differential/serve_burst.c)
  add_test(NAME serve_burst COMMAND serve_burst_test $<TARGET_FILE:erydan>)
  set_tests_properties(serve_burst PROPERTIES TIMEOUT 120 RESOURCE_LOCK running_program)

  # A system that refuses to watch a socket for the server.
  add_executable(serve_watch_test tests/conformance/serve_watch.c)
  target_link_libraries(serve_watch_test PRIVATE ery ery_netx)
  add_test(NAME serve_watch COMMAND ${CMAKE_COMMAND} -Dcli=$<TARGET_FILE:erydan>
    -Dtool=$<TARGET_FILE:serve_watch_test> -Dtarget=${host_target} -Droot=${PROJECT_SOURCE_DIR}
    -Dcompiles=${native} -Ddirect=${links}
    -P ${PROJECT_SOURCE_DIR}/tests/differential/serve_watch.cmake)
  set_tests_properties(serve_watch PROPERTIES TIMEOUT 120 RESOURCE_LOCK running_program)

  # The examples that are servers and clients of their own, used as such.
  add_executable(shortener_test tests/differential/shortener.c)
  add_test(NAME shortener COMMAND shortener_test $<TARGET_FILE:erydan>
    ${PROJECT_SOURCE_DIR}/examples/edition/shortener.ery
    ${PROJECT_SOURCE_DIR}/examples/edition/load.ery)
  set_tests_properties(shortener PROPERTIES TIMEOUT 120 RESOURCE_LOCK running_program)

  add_executable(stream_web_test tests/differential/stream_web.c)
  add_test(NAME stream_web COMMAND stream_web_test $<TARGET_FILE:erydan>
    ${PROJECT_SOURCE_DIR}/examples/edition/storage.ery)
  set_tests_properties(stream_web PROPERTIES TIMEOUT 120 RESOURCE_LOCK running_program)

  add_executable(json_models_test tests/conformance/json_models.c)
  target_link_libraries(json_models_test PRIVATE ery)
  add_test(NAME json_models COMMAND ${CMAKE_COMMAND}
    -Dcli=$<TARGET_FILE:erydan>
    -Dtool=$<TARGET_FILE:json_models_test>
    -Ddirect=${links} -Dsource=${PROJECT_SOURCE_DIR}/examples/edition/json_models.ery
    -P ${PROJECT_SOURCE_DIR}/tests/differential/json_models.cmake)
  set_tests_properties(json_models PROPERTIES TIMEOUT 120 RESOURCE_LOCK running_program)
endif()
