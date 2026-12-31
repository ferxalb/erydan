# Generated scalar and campaign differential suites (included from CMakeLists.txt).
add_executable(scalar_generated tests/differential/scalar.c)
target_link_libraries(scalar_generated PRIVATE once ery)
# Sanitizers slow the generator, the C and the builds, so they get a part.
if(SANITIZE)
  set(scalar_programs 20000)
  set(scalar_hosted 50)
else()
  set(scalar_programs 100000)
  set(scalar_hosted 250)
endif()
foreach(shard RANGE 3)
  add_test(NAME scalar_native_${shard} COMMAND ${CMAKE_COMMAND}
    -Dcli=$<TARGET_FILE:erydan> -Dtool=$<TARGET_FILE:scalar_generated>
    -Dcc=${CMAKE_C_COMPILER} -Dstrict=${strict} -Ddirect=${links} -Dtarget=${host_target}
    -Dshard=${shard} -Dshards=4 -Dcount=${scalar_programs} -Dunits=8
    -Dhosted=${scalar_hosted} -Dlanes=${ERYDAN_LANES}
    -P ${PROJECT_SOURCE_DIR}/tests/differential/scalar.cmake)
  set_tests_properties(scalar_native_${shard} PROPERTIES TIMEOUT 170)
endforeach()
# Programs that hold storage and owners. Of the resource and compose seeds a
# part makes programs that are refused, which are checked but run nowhere. The
# C of all of them takes long: DEVELOPMENT.md says how to run that by hand.
if(SANITIZE)
  set(campaign_share 10)
else()
  set(campaign_share 1)
endif()
# suite:generator:programs:least. compose takes too long for one deadline on a
# slow host, so compose_rest runs the second half of its range.
foreach(campaign "memory:memory:26000:26000" "resource:resource:44000:25500"
    "compose:compose:17250:12750" "compose_rest:compose:17250:12750"
    "typed:typed:26000:26000")
  string(REPLACE ":" ";" campaign "${campaign}")
  list(GET campaign 0 name)
  list(GET campaign 1 generator)
  list(GET campaign 2 programs)
  list(GET campaign 3 least)
  math(EXPR programs "${programs} / ${campaign_share}")
  set(first 100000)
  set(compiled 800)
  set(hosted 40)
  if(name STREQUAL "compose_rest") # the first half has done these
    math(EXPR first "100000 + ${programs}")
    set(compiled 0)
    set(hosted 0)
  endif()
  set(units 8)
  set(limit 170)
  if(EXHAUSTIVE) # the C of all of them, about 1,000 to a file
    set(compiled ${programs})
    math(EXPR units "(${programs} + 999) / 1000")
    set(limit 3600)
  endif()
  if(SANITIZE) # a part of a small number varies more
    math(EXPR least "${least} * 9 / 100")
  endif()
  add_test(NAME campaign_${name} COMMAND ${CMAKE_COMMAND}
    -Dcli=$<TARGET_FILE:erydan> -Dtool=$<TARGET_FILE:${generator}_generated>
    -Dname=${name} -Dcc=${CMAKE_C_COMPILER} -Dstrict=${strict}
    -Ddirect=${links} -Dtarget=${host_target} -Dfirst=${first} -Dcount=${programs} -Dcompiled=${compiled}
    -Dunits=${units} -Dhosted=${hosted} -Dleast=${least} -Dlanes=${ERYDAN_LANES}
    -P ${PROJECT_SOURCE_DIR}/tests/differential/campaign.cmake)
  set_tests_properties(campaign_${name} PROPERTIES TIMEOUT ${limit})
endforeach()
