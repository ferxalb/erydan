# tests/differential/netx_loop.ery in the interpreter, as C and as machine code,
# each against the answers that the program states: 200 connections at once, a
# stream that comes in parts, ends and breaks, mistakes, and as many sockets as
# there can be. Then what a native program of x86_64-linux does without, and what
# is chosen for a program that needs it.
# Inputs: cli, target, root, compiles, direct and tool (the check of ELF files).
# Then archive (the runtime of native programs), plain (the same without
# optimization), cli64 (the driver of a system with lib64) and build.
include("${CMAKE_CURRENT_LIST_DIR}/common.cmake")
set(work "${CMAKE_CURRENT_BINARY_DIR}/netx-engines-cases")
file(REMOVE_RECURSE "${work}")
file(MAKE_DIRECTORY "${work}")
set(source "${root}/tests/differential/netx_loop.ery")
# 41 is a host that gives a process fewer files than the program needs.
function(answers name)
  execute_process(COMMAND sh -c "ulimit -n 5000 2>/dev/null; exec \"$@\"" sh ${ARGN}
    TIMEOUT 60 RESULT_VARIABLE rc OUTPUT_VARIABLE output ERROR_VARIABLE err)
  if(NOT rc EQUAL 42 OR NOT "${output}${err}" STREQUAL "")
    message(FATAL_ERROR "${name}: ${rc} ${output} ${err}")
  endif()
endfunction()
# A wait for one socket ends at its time also while another one stays ready.
set(until "${root}/tests/differential/netx_until.ery")
answers(interpreter "${cli}" run "${source}" --app --allow-net)
answers("interpreter, until" "${cli}" run "${until}" --app --allow-net)
if(compiles)
  expect(0 "^$" build "${source}" --backend c --app --allow-net --out "${work}/c")
  answers(c "${work}/c")
  expect(0 "^$" build "${until}" --backend c --app --allow-net --out "${work}/until-c")
  answers("c, until" "${work}/until-c")
endif()
if(NOT direct)
  return()
endif()
expect(0 "^$" build "${until}" ${direct_to} --app --allow-net --out "${work}/until")
answers("native, until" "${work}/until")
expect(0 "^$" build "${source}" ${direct_to} --app --allow-net --out "${work}/native")
answers(native "${work}/native")
if(NOT target STREQUAL "x86_64-linux")
  return()
endif()
execute_process(COMMAND "${tool}" "${source}" "${work}/native" TIMEOUT 60
  COMMAND_ERROR_IS_FATAL ANY)

# The runtime links without a C library however it was compiled, and the driver
# finds it where it was installed, also with a directory of another name. The
# answers of the programs are those of above.
function(laid name driver at runtime)
  get_filename_component(file "${driver}" NAME)
  file(COPY "${driver}" DESTINATION "${work}/${name}/bin")
  file(COPY "${runtime}" DESTINATION "${work}/${name}/${at}")
  set(cli "${work}/${name}/bin/${file}")
  expect(0 "^$" build "${source}" --native --app --allow-net --out "${work}/${name}/out")
  answers(${name} "${work}/${name}/out")
  # That one was used: there is no other.
  file(REMOVE_RECURSE "${work}/${name}/${at}")
  if(NOT at STREQUAL "bin")
    execute_process(COMMAND "${cli}" build "${source}" --native --app --allow-net
      --out "${work}/${name}/none" TIMEOUT 35 RESULT_VARIABLE rc OUTPUT_QUIET ERROR_QUIET)
    if(NOT rc EQUAL 1 OR EXISTS "${work}/${name}/none")
      message(FATAL_ERROR "${name}: linked without its runtime")
    endif()
  endif()
endfunction()
laid(unoptimized "${cli}" bin "${plain}")
laid(lib64 "${cli64}" lib64/erydan "${archive}")
execute_process(COMMAND "${CMAKE_COMMAND}" --install "${build}" --prefix "${work}/installed"
  TIMEOUT 60 OUTPUT_QUIET COMMAND_ERROR_IS_FATAL ANY)
file(GLOB put "${work}/installed/bin/erydan" "${work}/installed/*/bin/erydan")
execute_process(COMMAND "${put}" build "${source}" --native --app --allow-net
  --out "${work}/from-installed" TIMEOUT 35 COMMAND_ERROR_IS_FATAL ANY)
answers("from an installed driver" "${work}/from-installed")

# A closed handle never names another socket, though its place is used more often
# than a handle can count. The interpreter has the runtime of the native program,
# and the C backend a text of its own. The program also wants that no generation is
# all ones: with the last place that would be the number of the runtime's own events.
set(reuse "${root}/tests/differential/netx_reuse.ery")
expect(0 "^$" build "${reuse}" --native --app --allow-net --out "${work}/reuse")
answers("native, places used again" "${work}/reuse")
if(compiles)
  expect(0 "^$" build "${reuse}" --backend c --app --allow-net --out "${work}/reuse-c")
  answers("c, places used again" "${work}/reuse-c")
endif()

# What the runtime does not have is refused before there is a file, where main
# can reach it, and nothing else is built in its place.
function(refuses name text message)
  file(WRITE "${work}/${name}.ery" "import std::netx\n${text}\n")
  expect(1 "\"code\":\"E504\".*\"message\":\"${message}\"" build
    "${work}/${name}.ery" --native --app --allow-net --out "${work}/${name}")
  if(EXISTS "${work}/${name}")
    message(FATAL_ERROR "a program was made: ${name}")
  endif()
endfunction()
refuses(resolve "fn main() { let mut out = array(u8, 64) netx::resolve(b\"localhost\", out).count }"
  "names of hosts are outside this native target")
refuses(identity "fn deep() { netx::tls_set_identity(b\"\", b\"\").count } fn main() { deep() }"
  "TLS is outside this native target")
refuses(trusted "fn main() { netx::tls_reset_ca().count }" "TLS is outside this native target")
# A file without a linker has no runtime in it.
expect(1 "\"code\":\"E504\"" build "${source}" --native --app --allow-net
  --out "${work}/alone" --no-linker)
# What is only known at run time is an answer: no names, no TLS.
file(WRITE "${work}/asks.ery" "import std::netx
fn status(r: netx::Result) { cast(u64, cast(u8, r.status)) }
fn main() {
    if status(netx::connect(b\"localhost\", 1u16, 0)) != 7 { return 1 }
    if status(netx::listen(b\"localhost\", 0u16, 0)) != 7 { return 2 }
    if status(netx::connect(b\"01.2.3.4\", 1u16, 0)) != 7 { return 3 }
    if status(netx::listen_tls(b\"127.0.0.1\", 0u16)) != 10 { return 4 }
    let l = netx::listen(b\"127.0.0.1\", 0u16, 0)
    let to = cast(u16, netx::port(l.count).count)
    if status(netx::connect_tls(b\"127.0.0.1\", to, true)) != 7 { return 5 }
    if netx::live_count() != 1 { return 6 }
    42
}
")
expect(0 "^$" build "${work}/asks.ery" --native --app --allow-net --out "${work}/asks")
answers(asks "${work}/asks")
# Without a backend named, addresses that the program states are native, and
# hosts that it does not state are C, which says so.
function(chosen name text backend)
  file(WRITE "${work}/${name}.ery" "import std::netx\n${text}\n")
  execute_process(COMMAND "${cli}" run "${work}/${name}.ery" --edition classic --allow-net
    TIMEOUT 35 RESULT_VARIABLE rc OUTPUT_VARIABLE output ERROR_VARIABLE err)
  set(note "^$")
  if(backend STREQUAL "c")
    set(note "^note: auto backend selected c .* native does not support this program on x86_64-linux\n$")
  endif()
  if(NOT rc EQUAL 0 OR NOT err MATCHES "${note}")
    message(FATAL_ERROR "${name}: ${rc} ${output} ${err}")
  endif()
endfunction()
set(opens "let l = netx::listen(b\"127.0.0.1\", 0u16, 0) l.count * 0")
chosen(stated "fn main() { ${opens} }" native)
chosen(every "fn main() { let l = netx::listen(b\"\", 0u16, 0) l.count * 0 }" native)
chosen(through "fn at(h: u8[]) { netx::listen(h, 0u16, 0).count * 0 } fn main() { at(b\"0.0.0.0\") }"
  native)
if(compiles)
  chosen(named "fn main() { netx::listen(b\"localhost\", 0u16, 0).count * 0 }" c)
  chosen(four "fn main() { netx::listen(b\"127.0.0.256\", 0u16, 0).count * 0 }" c)
  chosen(part "fn main() { netx::listen(b\"127.0.0\", 0u16, 0).count * 0 }" c)
  chosen(carried "fn at(h: u8[]) { netx::listen(h, 0u16, 0).count * 0 }
fn main() { at(b\"0.0.0.0\") + at(b\"example\") }" c)
  chosen(written "fn main() { let mut h = array(u8, 9) h[0] = 49u8 netx::listen(h, 0u16, 0).count * 0 }" c)
  chosen(calls "fn main() { netx::connect(b\"127.0.0.1\", 1u16, 0).count * 0 }" c)
  chosen(secret "fn main() { netx::tls_reset_ca().count * 0 }" c)
endif()
