# The files of the projects that `ery new` makes, held by the driver as bytes.
# tooling/sources.txt names them in `starter` lines, which CMakeLists.txt reads.
foreach(name IN LISTS starter_names)
  set(starter_source ${PROJECT_SOURCE_DIR}/${starter_file_${name}})
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${starter_source})
  file(READ ${starter_source} ${name}_BYTES HEX)
  string(REGEX REPLACE "(..)" "0x\\1," ${name}_BYTES "${${name}_BYTES}")
endforeach()
configure_file(driver/starter.c.in ${CMAKE_CURRENT_BINARY_DIR}/starter.c @ONLY)
target_sources(erydan PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/starter.c)
