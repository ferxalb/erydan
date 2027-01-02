# The suites of tooling/build, which exist where its parts are machine code
# (included from CMakeLists.txt).
if(TARGET ery_build)
  add_executable(plan_test tests/conformance/plan.c)
  target_include_directories(plan_test PRIVATE ${made})
  target_link_libraries(plan_test PRIVATE ${plan_object})
  add_dependencies(plan_test made)
  add_test(NAME plan COMMAND plan_test)
  add_test(NAME builder COMMAND ${CMAKE_COMMAND} -Dbuilder=$<TARGET_FILE:ery_build>
    -Dstage=$<TARGET_FILE:stage> -P ${PROJECT_SOURCE_DIR}/tests/conformance/builder.cmake)
  set_tests_properties(builder PROPERTIES TIMEOUT 120)
  set(forkless)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(forkless tests/conformance/forkless.c)
    if(SANITIZE) # which start a process of their own to look for leaks
      target_compile_options(forkless PRIVATE -fno-sanitize=all)
      target_link_options(forkless PRIVATE -fno-sanitize=all)
    endif()
    set(forkless $<TARGET_FILE:forkless>)
  endif()
  add_test(NAME bootstrap COMMAND ${CMAKE_COMMAND} -Droot=${PROJECT_SOURCE_DIR}
    -Dtarget=${parts_target} -Dforkless=${forkless} -P ${PROJECT_SOURCE_DIR}/tests/conformance/bootstrap.cmake)
  set_tests_properties(bootstrap PROPERTIES TIMEOUT 600)
  add_test(NAME equivalence COMMAND ${CMAKE_COMMAND} -Droot=${PROJECT_SOURCE_DIR}
    -Dbuilder=$<TARGET_FILE:ery_build> -Dcc=${CMAKE_C_COMPILER}
    -P ${PROJECT_SOURCE_DIR}/tests/conformance/equivalence.cmake)
endif()
