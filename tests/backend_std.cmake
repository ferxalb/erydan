# The modules of the library for the other side of a server, each with answers
# written out, in the interpreter, as C and as machine code for this host.
if(UNIX AND NOT CMAKE_CROSSCOMPILING)
  foreach(suite std_encoding std_crypto std_client)
    add_test(NAME ${suite} COMMAND ${CMAKE_COMMAND}
      -Dcli=$<TARGET_FILE:erydan> -Droot=${PROJECT_SOURCE_DIR}
      -Dnative=${native} -Ddirect=${links_all} -Dtarget=${host_target}
      -P ${PROJECT_SOURCE_DIR}/tests/differential/${suite}.cmake)
  endforeach()
endif()
