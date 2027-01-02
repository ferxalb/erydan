# End-to-end differential, permission, fault-injection and two-process race
# tests for ADR 038 (std::store) across interpreter, C backend and the native
# executables of the host.
cmake_minimum_required(VERSION 4.5)
include("${CMAKE_CURRENT_LIST_DIR}/common.cmake")
set(work "${CMAKE_CURRENT_BINARY_DIR}/std-store")
file(REMOVE_RECURSE "${work}")
file(MAKE_DIRECTORY "${work}")

file(WRITE "${work}/app.ery" [=[
import std::args
import std::io
import std::store
import std::text

fn write_u64(out: mut u8[], at: u64, v: u64) {
    let mut i = 0
    while i < 8 {
        out[at + i] = cast(u8, (v >> (i * 8)) & 255)
        i = i + 1
    }
}

fn fill_snap(out: mut u8[], gen: u64, mark: u8) {
    let mut i = 0
    while i < 56 {
        out[i] = 0u8
        i = i + 1
    }
    write_u64(out, 0, 0x00023150414e5345)
    write_u64(out, 8, 1)
    write_u64(out, 16, 8)
    write_u64(out, 24, gen)
    out[32] = 1u8
    out[40] = 2u8
    out[48] = mark
}

fn report(r: store::Result) -> u64 {
    let st = cast(u64, cast(u8, r.status))
    if st != 0 { return st }
    0
}

fn main() -> u64 {
    let mut cmd = own(u8, 32)
    let mut tag = own(u8, 32)
    let a0 = args::get(0, cmd)
    if a0.status != args::Status::Ok { return 90 }
    let op = cmd[..a0.count]
    let mut buf = own(u8, 64)
    if text::equals(op, b"read") {
        let r = store::read(buf)
        if r.status != store::Status::Ok { return report(r) }
        if r.count != 56 { return 91 }
        if io::write_all(buf[..56]).status != io::Status::Ok { return 92 }
        return 0
    }
    if text::equals(op, b"read-small") {
        let r = store::read(buf[..10])
        if r.status == store::Status::Small && r.count == 10 { return 2 }
        return 93
    }
    if text::equals(op, b"bad") {
        let r = store::commit(0, buf[..56])
        return report(r)
    }
    if text::equals(op, b"init") {
        fill_snap(buf, 1, 65u8)
        let r = store::commit(0, buf[..56])
        if r.status == store::Status::Ok && r.count == 56 { return 0 }
        return report(r)
    }
    if text::equals(op, b"step2") {
        fill_snap(buf, 2, 66u8)
        let r = store::commit(1, buf[..56])
        if r.status == store::Status::Ok && r.count == 56 { return 0 }
        return report(r)
    }
    if text::equals(op, b"race") {
        let a1 = args::get(1, tag)
        if a1.status != args::Status::Ok || a1.count != 1 { return 94 }
        fill_snap(buf, 3, tag[0])
        let r = store::commit(2, buf[..56])
        if r.status == store::Status::Ok && r.count == 56 { return 0 }
        return report(r)
    }
    99
}
]=])

# Permission enforcement and inspect schema v9.
expect(2 "E029" build "${work}/app.ery" --host --app --out "${work}/denied")
expect(0 "store_commit.*store_read.*\"version\":9" inspect "${work}/app.ery" --json --schema 9)
expect(2 "E013" inspect "${work}/app.ery" --json --schema 8)
expect(0 "\"permissions\":\\[\"store\"\\].*\"version\":14" build "${work}/app.ery" --backend c --app --allow-store --out "${work}/app-c" --json)

# A project whose program goes through C says so where there is no C compiler,
# and a build that fails for another reason does not. The `api` template needs
# none where programs of the native backend can be linked.
file(MAKE_DIRECTORY "${work}/bare")
function(project_build driver want says)
  execute_process(COMMAND "${driver}" ${ARGN} WORKING_DIRECTORY "${work}/bare" TIMEOUT 60
    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(NOT rc STREQUAL want OR NOT "${out}${err}" MATCHES "${says}")
    message(FATAL_ERROR "${ARGN}: expected ${want} and ${says}, got ${rc}:\n${out}${err}")
  endif()
endfunction()
project_build("${bare}" 0 "" init --template api)
project_build("${bare}" 1 "E502.*no C compiler" build --backend c)
project_build("${cli}" 0 "backend=c" build --backend c)
if(direct)
  project_build("${bare}" 0 "backend=native" build)
else()
  project_build("${bare}" 1 "E502.*no C compiler" build)
endif()

set(modes interp c)
if(direct)
  expect(0 "\"permissions\":\\[\"store\"\\].*\"version\":14" build "${work}/app.ery" --host --app --allow-store --out "${work}/app-native" --json)
  list(APPEND modes native)
endif()

foreach(mode IN LISTS modes)
  set(dir "${work}/dir-${mode}")
  file(MAKE_DIRECTORY "${dir}")
  if(mode STREQUAL "interp")
    set(run_cmd "${cli}" run "${work}/app.ery" --app --allow-store --)
  elseif(mode STREQUAL "c")
    set(run_cmd "${work}/app-c")
  else()
    set(run_cmd "${work}/app-native")
  endif()

  # Unset env fails closed (6 = STORE_FAILED).
  unset(ENV{ERYDAN_STORE_DIR})
  execute_process(COMMAND ${run_cmd} read TIMEOUT 15 RESULT_VARIABLE rc)
  if(NOT rc STREQUAL "6")
    message(FATAL_ERROR "${mode}: unset env expected 6, got ${rc}")
  endif()

  # Symlink env fails closed (6 = STORE_FAILED).
  set(link "${work}/link-${mode}")
  execute_process(COMMAND ln -s "${dir}" "${link}")
  set(ENV{ERYDAN_STORE_DIR} "${link}")
  execute_process(COMMAND ${run_cmd} read TIMEOUT 15 RESULT_VARIABLE rc)
  if(NOT rc STREQUAL "6")
    message(FATAL_ERROR "${mode}: symlink env expected 6, got ${rc}")
  endif()

  # Real private dir lifecycle.
  set(ENV{ERYDAN_STORE_DIR} "${dir}")
  execute_process(COMMAND ${run_cmd} read TIMEOUT 15 RESULT_VARIABLE rc)
  if(NOT rc STREQUAL "1")
    message(FATAL_ERROR "${mode}: missing expected 1, got ${rc}")
  endif()
  execute_process(COMMAND ${run_cmd} bad TIMEOUT 15 RESULT_VARIABLE rc)
  if(NOT rc STREQUAL "5")
    message(FATAL_ERROR "${mode}: bad header expected 5, got ${rc}")
  endif()
  execute_process(COMMAND ${run_cmd} init TIMEOUT 15 RESULT_VARIABLE rc)
  if(NOT rc STREQUAL "0")
    message(FATAL_ERROR "${mode}: init expected 0, got ${rc}")
  endif()
  execute_process(COMMAND ${run_cmd} init TIMEOUT 15 RESULT_VARIABLE rc)
  if(NOT rc STREQUAL "4")
    message(FATAL_ERROR "${mode}: duplicate init expected 4 (Conflict), got ${rc}")
  endif()
  execute_process(COMMAND ${run_cmd} read TIMEOUT 15 RESULT_VARIABLE rc OUTPUT_VARIABLE out1)
  if(NOT rc STREQUAL "0")
    message(FATAL_ERROR "${mode}: read gen1 expected 0, got ${rc}")
  endif()
  execute_process(COMMAND ${run_cmd} read-small TIMEOUT 15 RESULT_VARIABLE rc)
  if(NOT rc STREQUAL "2")
    message(FATAL_ERROR "${mode}: read-small expected 2, got ${rc}")
  endif()

  # Stale temporary file recovered cleanly on step2.
  file(WRITE "${dir}/snapshot.tmp" "stale")
  execute_process(COMMAND ${run_cmd} step2 TIMEOUT 15 RESULT_VARIABLE rc)
  if(NOT rc STREQUAL "0")
    message(FATAL_ERROR "${mode}: step2 with stale tmp expected 0, got ${rc}")
  endif()
  if(EXISTS "${dir}/snapshot.tmp")
    message(FATAL_ERROR "${mode}: snapshot.tmp remained after step2")
  endif()

  # Pre-replacement failure: non-empty snapshot.tmp dir preserves live gen2.
  file(MAKE_DIRECTORY "${dir}/snapshot.tmp/inside")
  execute_process(COMMAND ${run_cmd} race A TIMEOUT 15 RESULT_VARIABLE rc)
  if(NOT rc STREQUAL "6")
    message(FATAL_ERROR "${mode}: blocked tmp expected 6 (Failed), got ${rc}")
  endif()
  file(REMOVE_RECURSE "${dir}/snapshot.tmp")
  file(READ "${dir}/snapshot.ery" gen2_hex HEX)
  string(SUBSTRING "${gen2_hex}" 96 2 mark2)
  if(NOT mark2 STREQUAL "42")
    message(FATAL_ERROR "${mode}: live snapshot changed after pre-replacement failure: ${mark2}")
  endif()

  # Two-process lock contention and concurrent race (compiled executables).
  if(NOT mode STREQUAL "interp")
    set(ready "${work}/ready-${mode}")
    set(rel "${work}/release-${mode}")
    file(REMOVE "${ready}" "${rel}")
    execute_process(COMMAND sh -c "\"$1\" lock \"$2\" \"$3\" \"$4\" >/dev/null 2>&1 &"
      _ "${race_tool}" "${dir}" "${ready}" "${rel}")
    set(waited 0)
    while(NOT EXISTS "${ready}" AND waited LESS 200)
      execute_process(COMMAND sleep 0.01)
      math(EXPR waited "${waited} + 1")
    endwhile()
    if(NOT EXISTS "${ready}")
      message(FATAL_ERROR "${mode}: lock holder failed to start")
    endif()
    execute_process(COMMAND ${run_cmd} race A TIMEOUT 15 RESULT_VARIABLE rc)
    file(WRITE "${rel}" "go")
    if(NOT rc STREQUAL "3")
      message(FATAL_ERROR "${mode}: contended commit expected 3 (Busy), got ${rc}")
    endif()
    execute_process(COMMAND sleep 0.05)

    execute_process(COMMAND "${race_tool}" race "${work}/app-${mode}" "${dir}" TIMEOUT 15 RESULT_VARIABLE rc OUTPUT_VARIABLE rout ERROR_VARIABLE rerr)
    if(NOT rc STREQUAL "0")
      message(FATAL_ERROR "${mode}: concurrent race failed (${rc}): ${rout}${rerr}")
    endif()
    file(READ "${dir}/snapshot.ery" gen3_hex HEX)
    string(SUBSTRING "${gen3_hex}" 48 2 gen3)
    string(SUBSTRING "${gen3_hex}" 96 2 mark3)
    if(NOT gen3 STREQUAL "03" OR (NOT mark3 STREQUAL "41" AND NOT mark3 STREQUAL "42"))
      message(FATAL_ERROR "${mode}: corrupt winning snapshot gen=${gen3} mark=${mark3}")
    endif()
  endif()

  # On macOS fsync leaves the bytes in the cache of the drive, so the file and
  # the directory are each flushed with F_FULLFSYNC. Only where a file system has
  # no such call (45 ENOTSUP, 25 ENOTTY, 22 EINVAL) does fsync take its place. An
  # error of the disk (5 EIO) is one of the commit, and fsync cannot hide it.
  if(sync_tool)
    # A creating open of the lock can say ENOENT (2) while another creates it,
    # so it is asked for up to 8 times. An error that stays, as in a directory
    # that is gone, fails the commit, and so does any other (5 EIO) at once.
    foreach(case "2 1 0" "2 7 0" "2 8 6" "2 always 6" "5 1 6")
      string(REPLACE " " ";" case "${case}")
      list(GET case 0 error)
      list(GET case 1 times)
      list(GET case 2 want)
      set(first "${work}/first-open-${mode}")
      file(REMOVE_RECURSE "${first}" "${first}.log")
      file(MAKE_DIRECTORY "${first}")
      set(often "STORE_LOCK_OPEN_TIMES=${times}")
      if(times STREQUAL "always")
        set(often --unset=STORE_LOCK_OPEN_TIMES)
      endif()
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${often}
        "DYLD_INSERT_LIBRARIES=${sync_tool}" "STORE_LOCK_OPEN_ERROR=${error}"
        "STORE_SYNC_LOG=${first}.log" "ERYDAN_STORE_DIR=${first}"
        ${run_cmd} init TIMEOUT 15 RESULT_VARIABLE rc)
      set(published FALSE)
      if(EXISTS "${first}/snapshot.ery")
        set(published TRUE)
      endif()
      if(NOT rc STREQUAL want OR EXISTS "${first}/snapshot.tmp" OR
         (want STREQUAL "0" AND NOT published) OR
         (NOT want STREQUAL "0" AND (published OR EXISTS "${first}.log")))
        message(FATAL_ERROR "${mode}: lock open error ${error}, ${times} times: expected ${want}, got ${rc}")
      endif()
    endforeach()
    foreach(case "none 0 FF" "45 0 FsFs" "25 0 FsFs" "22 0 FsFs" "5 6 F")
      string(REPLACE " " ";" case "${case}")
      list(GET case 0 error)
      list(GET case 1 want)
      list(GET case 2 calls)
      set(sync "${work}/sync-${mode}")
      file(REMOVE_RECURSE "${sync}" "${sync}.log")
      file(MAKE_DIRECTORY "${sync}")
      set(failing "STORE_SYNC_ERROR=${error}")
      if(error STREQUAL "none")
        set(failing --unset=STORE_SYNC_ERROR)
      endif()
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${failing}
        "DYLD_INSERT_LIBRARIES=${sync_tool}" "STORE_SYNC_LOG=${sync}.log"
        "ERYDAN_STORE_DIR=${sync}" ${run_cmd} init TIMEOUT 15 RESULT_VARIABLE rc)
      set(got "")
      if(EXISTS "${sync}.log")
        file(READ "${sync}.log" got)
      endif()
      if(NOT rc STREQUAL want OR NOT got STREQUAL calls)
        message(FATAL_ERROR "${mode}: F_FULLFSYNC error ${error} expected ${want} after ${calls}, got ${rc} after ${got}")
      endif()
    endforeach()
  endif()

  # Corrupt live snapshot aborts publication (5 = STORE_INVALID).
  file(WRITE "${dir}/snapshot.ery" "corrupt")
  execute_process(COMMAND ${run_cmd} init TIMEOUT 15 RESULT_VARIABLE rc)
  if(NOT rc STREQUAL "5")
    message(FATAL_ERROR "${mode}: corrupt live snapshot expected 5 (Invalid), got ${rc}")
  endif()
endforeach()
unset(ENV{ERYDAN_STORE_DIR})
