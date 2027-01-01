# The suites of `ery update` (included from CMakeLists.txt).
if(UNIX AND NOT CMAKE_CROSSCOMPILING)
  # The hashes, Ed25519 reference, signature format and signer for the suite below.
  add_executable(minisign_test tests/conformance/minisign.c tests/conformance/signer.c
    tests/conformance/ed25519_reference.c driver/minisign.c driver/ed25519.c
    driver/digest64.c)
  add_dependencies(minisign_test made)
  target_link_libraries(minisign_test PRIVATE ${digest64_object} ${ed25519_object})
  add_test(NAME minisign COMMAND minisign_test)
  set_tests_properties(minisign PROPERTIES TIMEOUT 60)
  add_test(NAME ed25519_engines COMMAND ${CMAKE_COMMAND}
    -Dcli=$<TARGET_FILE:erydan> -Droot=${PROJECT_SOURCE_DIR} -Dlinks=${links}
    -Dtarget=${host_target}
    -P ${PROJECT_SOURCE_DIR}/tests/differential/ed25519.cmake)
  set_tests_properties(ed25519_engines PROPERTIES TIMEOUT 120)
  add_executable(release_test tests/conformance/release.c driver/release.c)
  add_test(NAME release COMMAND release_test)
  set_tests_properties(release PROPERTIES TIMEOUT 60)
  # The notes and checksums of a release, from files made up by the suite.
  add_test(NAME release_notes COMMAND ${CMAKE_COMMAND} -Droot=${PROJECT_SOURCE_DIR}
    -P ${PROJECT_SOURCE_DIR}/tests/conformance/release_notes.cmake)
  set_tests_properties(release_notes PROPERTIES TIMEOUT 60)
  # The publication of a release, with a stand-in for the hosting.
  add_test(NAME publish COMMAND ${CMAKE_COMMAND} -Droot=${PROJECT_SOURCE_DIR}
    -P ${PROJECT_SOURCE_DIR}/tests/conformance/publish.cmake)
  set_tests_properties(publish PROPERTIES TIMEOUT 60)
  # The POSIX bootstrap installer, offline with synthetic archives.
  add_test(NAME get COMMAND ${CMAKE_COMMAND} -Droot=${PROJECT_SOURCE_DIR}
    -P ${PROJECT_SOURCE_DIR}/tests/conformance/get.cmake)
  set_tests_properties(get PROPERTIES TIMEOUT 60)
  # Which checks a change needs beyond those of a pull request.
  add_test(NAME affected COMMAND ${CMAKE_COMMAND} -Droot=${PROJECT_SOURCE_DIR}
    -P ${PROJECT_SOURCE_DIR}/tests/conformance/affected.cmake)
  set_tests_properties(affected PROPERTIES TIMEOUT 60)
  # The driver as it is, object for object, but of another version, with two keys
  # of the signer and with a program of the suite in the place of curl.
  add_executable(fetch_tool tests/differential/fetch.c)
  foreach(kind older newer)
    set(version_older 1.9.3)
    set(version_newer 1.10.0)
    add_executable(${kind}_erydan tests/conformance/identity.c
      "$<FILTER:$<TARGET_OBJECTS:erydan>,EXCLUDE,identity[.]c[.]>")
    add_dependencies(${kind}_erydan erydan)
    target_link_libraries(${kind}_erydan PRIVATE $<TARGET_PROPERTY:erydan,LINK_LIBRARIES>)
    target_compile_definitions(${kind}_erydan PRIVATE
      TEST_VERSION="${version_${kind}}" TEST_FETCHER="$<TARGET_FILE:fetch_tool>")
  endforeach()
  foreach(suite update installer)
    add_test(NAME ${suite} COMMAND ${CMAKE_COMMAND}
      -Dolder=$<TARGET_FILE:older_erydan> -Dnewer=$<TARGET_FILE:newer_erydan>
      -Dplain=$<TARGET_FILE:erydan> -Dsigner=$<TARGET_FILE:minisign_test>
      -Droot=${PROJECT_SOURCE_DIR} -Dtarget=${host_target}
      -P ${PROJECT_SOURCE_DIR}/tests/differential/${suite}.cmake)
    set_tests_properties(${suite} PROPERTIES TIMEOUT 120)
  endforeach()
endif()
