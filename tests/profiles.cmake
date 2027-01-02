# The one list of the registered suites: which profile runs each, where it is
# registered, and how CTest has to schedule it. Include after the last add_test.
#
# A configure fails unless the suites that were registered are exactly those
# that this table expects on the host. A new suite has to be listed here, and one
# that is lost or renamed is missed.
#
# Profiles, as CTest labels. FULL is every suite, so it takes no label.
#   local host-relevant suites for local development (Release, 1 suite at a time;
#         excludes arm64, Linux-only, cross-target, campaigns, large generators and
#         the build of the product from nothing, `bootstrap`)
#   fast  quick checks while working: ctest -L '^fast$'
# A pull request runs FULL. `local` does not change what CI covers.
# tooling/exhaustive.cmake goes beyond FULL.
#
# Each line is name, tier, cost, need. The tier is fast or full. The cost is
# roughly the seconds of a Release run, by which CTest starts long suites first.
# It changes no result and no limit.
set(suites
  core:fast:1:all
  protocol:fast:1:all
  edition:full:4:all
  edition_web:full:5:all
  format:fast:2:native
  project:full:10:native
  serve:full:20:native
  state:fast:5:native
  serve_conc:full:25:native
  serve_burst:full:8:native
  serve_watch:full:20:native
  shortener:full:6:native
  stream_web:full:20:native
  json_models:full:10:native
  serve_tls:full:6:tls
  minisign:fast:3:native
  ed25519_engines:fast:3:native
  release:fast:1:native
  release_notes:fast:1:native
  publish:fast:1:native
  get:fast:2:native
  affected:fast:1:native
  update:full:25:native
  installer:full:15:native
  control:fast:1:all
  memory:fast:1:all
  resource:fast:1:all
  compose:fast:1:all
  hostile:fast:1:all
  separate:fast:1:all
  native_code:fast:2:all
  reciprocal:fast:2:all
  scan:fast:2:all
  facts:fast:1:all
  turned:fast:3:all
  witness:full:3:all
  witness_1:full:3:all
  witness_2:full:3:all
  bulk:fast:3:all
  bulk_read:fast:3:all
  form:fast:1:all
  elf_parts:fast:1:all
  macho_parts:fast:1:all
  macho_parts_driver:fast:1:native
  plan:fast:1:builder
  builder:fast:8:builder
  bootstrap:full:80:builder
  equivalence:fast:6:builder
  straight:fast:1:all
  lasting:fast:1:all
  wide:fast:1:all
  wide_two:fast:1:all
  arm64:fast:2:all
  image:fast:1:all
  macho:fast:1:all
  darwin:fast:1:all
  macho_programs:fast:3:macos
  macho_netx:fast:3:macos
  spared:fast:1:all
  inline:fast:1:all
  forged:fast:1:all
  forged_memory:fast:1:all
  forged_claims:fast:1:all
  forged_streams:fast:1:all
  streams:fast:1:all
  forged_access:fast:1:all
  access:fast:1:all
  forged_network:fast:1:all
  network:fast:1:all
  http:fast:5:all
  backend_core:fast:2:all
  netx:fast:2:all
  netx_linux:fast:1:direct
  netx_names:fast:2:direct
  netx_engines:fast:3:native
  netx_servers:fast:3:native
  serve_c:full:20:direct
  serve_conc_c:full:25:direct
  serve_burst_c:full:10:direct
  sockets:full:6:all
  sockets_1:full:6:all
  reach:fast:1:all
  heap:fast:1:all
  runtime_0:full:13:all
  runtime_1:full:13:all
  runtime_2:full:13:all
  runtime_3:full:13:all
  runtime_4:full:13:all
  runtime_5:full:13:all
  runtime_6:full:13:all
  runtime_7:full:13:all
  library:fast:1:all
  revision:fast:1:all
  archive:fast:1:all
  wasm:fast:2:all
  wasm_modules:fast:5:engine
  wasm_host:fast:3:engine
  inspect:fast:1:all
  command:fast:3:all
  built_parts:fast:2:host
  self_made:fast:3:host
  abi:fast:1:all
  guard:fast:1:all
  oom:fast:1:linux
  infer:fast:1:all
  context:fast:3:all
  whole:fast:1:all
  types:fast:1:all
  mutate:full:6:all
  modules:fast:1:all
  flow:fast:3:all
  mutants_files:fast:4:direct
  mutants_types:fast:2:direct
  mutants_owners:fast:4:direct
  driver:fast:7:native
  native:fast:3:all
  native_random:full:4:all
  native_random_1:full:4:all
  modules_native:fast:1:all
  memory_native:full:3:all
  memory_random:full:5:all
  memory_random_1:full:5:all
  resource_native:full:5:all
  resource_random:full:7:all
  resource_random_1:full:7:all
  compose_native:full:8:all
  compose_random:full:6:all
  compose_random_1:full:6:all
  typed_native:full:4:all
  typed_native_1:full:5:all
  typed_random:full:4:all
  typed_random_1:full:4:all
  typed_programs:full:6:all
  direct:fast:1:all
  streams_generated:full:12:all
  streams_programs:fast:2:posix
  streams_random:fast:2:posix
  access_generated:full:7:all
  access_programs:fast:3:posix
  ewc:fast:1:posix
  std_edges:fast:3:posix
  std_encoding:fast:3:posix
  std_crypto:fast:5:posix
  std_client:fast:3:posix
  store:fast:2:all
  ambient:fast:4:all
  store_darwin:fast:1:macosx64
  std_store:fast:5:native
  std_ambient:fast:5:posix
  edition_2027:fast:5:posix
  network_generated:full:17:all
  network_programs:full:30:posix
  ready:fast:8:native
  library_programs:fast:3:posix
  tools:fast:2:posix
  scalar_native_0:full:29:all
  scalar_native_1:full:29:all
  scalar_native_2:full:29:all
  scalar_native_3:full:29:all
  campaign_memory:full:14:all
  campaign_resource:full:17:all
  campaign_compose:full:30:all
  campaign_compose_rest:full:30:all
  campaign_typed:full:21:all
  x64_selection:fast:1:all
  x64_native:fast:1:x64
  watch:full:9:posix
  streams_probe:fast:2:posix)

# Where a suite exists, stated apart from the conditions that register it.
set(need_all TRUE)
set(need_host TRUE)
if(CMAKE_CROSSCOMPILING)
  set(need_host FALSE)
endif()
set(need_posix FALSE)
set(need_native FALSE)
set(need_linux FALSE)
set(need_direct FALSE)
set(need_x64 FALSE)
set(need_macos FALSE)
set(need_builder FALSE)
if(TARGET ery_build) # a host with parts in machine code
  set(need_builder TRUE)
endif()
set(need_engine FALSE)
set(need_tls FALSE)
if(tls_clients) # programs of the host that no build needs
  set(need_tls TRUE)
endif()
if(NODE AND native) # which no build needs, so only the host can say
  set(need_engine TRUE)
endif()
if(macos_target) # the linker and the SDK are there, which only the host can say
  set(need_macos TRUE)
endif()
set(need_macosx64 FALSE)
if(APPLE AND CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64" AND NOT CMAKE_CROSSCOMPILING)
  set(need_macosx64 TRUE)
endif()
if(UNIX)
  set(need_posix TRUE)
  if(NOT CMAKE_CROSSCOMPILING)
    set(need_native TRUE)
    if(CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64" AND
       CMAKE_SYSTEM_NAME MATCHES "^(Darwin|Linux)$")
      set(need_x64 TRUE)
    endif()
  endif()
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(need_linux TRUE)
  if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$" AND
     CMAKE_SIZEOF_VOID_P EQUAL 8 AND NOT CMAKE_CROSSCOMPILING)
    set(need_direct TRUE)
  endif()
endif()

# Host-relevant local development profile (excludes arm64, Linux-only suites,
# cross-target checks, exhaustive campaigns and large generated workloads).
set(local_suites
  core edition edition_web format project serve serve_conc serve_burst serve_watch shortener stream_web json_models serve_tls minisign ed25519_engines release release_notes publish get affected update installer protocol control memory resource compose hostile separate
  native_code reciprocal scan facts bulk image macho darwin macho_programs macho_netx
  spared inline forged forged_memory forged_claims forged_streams streams forged_access
  access forged_network network http backend_core reach heap library revision archive wasm wasm_modules wasm_host inspect command abi netx
  netx_linux netx_names netx_engines netx_servers serve_c serve_conc_c serve_burst_c
  guard infer context whole types modules flow driver native modules_native built_parts self_made
  direct streams_programs access_programs ewc network_programs ready
  library_programs tools x64_selection x64_native streams_probe turned lasting wide wide_two bulk_read form elf_parts straight std_edges std_encoding std_crypto std_client store store_darwin std_store ambient std_ambient edition_2027 macho_parts macho_parts_driver plan builder equivalence)

get_property(registered DIRECTORY PROPERTY TESTS)
set(expected "")
foreach(suite IN LISTS suites)
  if(NOT suite MATCHES "^([a-z0-9_]+):(fast|full):([0-9]+):([a-z0-9]+)$")
    message(FATAL_ERROR "tests/profiles.cmake: not a line of the table: ${suite}")
  endif()
  set(name ${CMAKE_MATCH_1})
  set(tier ${CMAKE_MATCH_2})
  set(cost ${CMAKE_MATCH_3})
  if(NOT DEFINED need_${CMAKE_MATCH_4})
    message(FATAL_ERROR "tests/profiles.cmake: unknown need: ${suite}")
  endif()
  if(NOT need_${CMAKE_MATCH_4})
    continue()
  endif()
  if(name IN_LIST expected)
    message(FATAL_ERROR "tests/profiles.cmake: listed twice: ${name}")
  endif()
  list(APPEND expected ${name})
  if(NOT name IN_LIST registered)
    message(FATAL_ERROR "expected suite is not registered: ${name}")
  endif()

  set(labels "")
  if(tier STREQUAL "fast")
    set(labels fast)
  endif()
  if(name IN_LIST local_suites)
    list(APPEND labels local)
  endif()
  # A directory of its own, so that suites can run at the same time. One build
  # tree still takes one ctest at a time.
  set(work "${CMAKE_CURRENT_BINARY_DIR}/test-work/${name}")
  file(MAKE_DIRECTORY "${work}")
  set_tests_properties(${name} PROPERTIES LABELS "${labels}" COST ${cost}
    WORKING_DIRECTORY "${work}")
  get_test_property(${name} TIMEOUT limit)
  if(limit STREQUAL "NOTFOUND")
    set_tests_properties(${name} PROPERTIES TIMEOUT 120)
  endif()
endforeach()
foreach(name IN LISTS registered)
  if(NOT name IN_LIST expected)
    message(FATAL_ERROR "suite is not listed in tests/profiles.cmake: ${name}")
  endif()
endforeach()

# A suite takes a place for each compiler that it starts at once, so that CTest
# never runs more of them than it has places. CTest lets a suite that asks for
# more places than there are run alone.
foreach(name IN LISTS expected)
  if(name MATCHES "^(scalar_native|campaign)_")
    set_tests_properties(${name} PROPERTIES PROCESSORS ${ERYDAN_LANES})
  endif()
endforeach()
# It times its stand-in tools against one second, which a full host can exceed.
if("driver" IN_LIST expected)
  set_tests_properties(driver PROPERTIES RUN_SERIAL TRUE)
endif()
