# Projects and single files through the driver, as a person uses them: every
# command, its exit status and its files. The programs run on each backend and
# have to print what is written here.
#
#   cmake -Dcli=... -Droot=... -Dlinks=... -P tests/differential/project.cmake

set(work ${CMAKE_CURRENT_BINARY_DIR}/project-work)
file(REMOVE_RECURSE ${work})
file(MAKE_DIRECTORY ${work})
set(at ${work})
# Runs the driver in ${at}. The result is in status, out and err.
macro(ery)
  execute_process(COMMAND ${cli} ${ARGN} WORKING_DIRECTORY ${at} TIMEOUT 60
    RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err)
endmacro()
function(expect want)
  if(NOT status STREQUAL want)
    message(FATAL_ERROR "status ${status}, not ${want}: ${ARGN}\n${out}\n${err}")
  endif()
endfunction()
function(says text)
  string(FIND "${out}${err}" "${text}" where)
  if(where EQUAL -1)
    message(FATAL_ERROR "missing \"${text}\" in\n${out}\n${err}")
  endif()
endfunction()
function(same a b)
  if(NOT a STREQUAL b)
    message(FATAL_ERROR "not equal:\n${a}\n---\n${b}")
  endif()
endfunction()

# A new project does everything at once.
ery(new hello)
expect(0 new)
foreach(file ery.toml src/main.ery src/greeting.ery tests/main_test.ery README.md .gitignore)
  if(NOT EXISTS ${work}/hello/${file})
    message(FATAL_ERROR "no ${file}")
  endif()
endforeach()
ery(new hello)
expect(1 "a second project of the name")
ery(new ../up)
expect(2 "a path is no name")
ery(new Hello)
expect(2 "nor are capital letters")
set(at ${work}/hello)
ery(check)
expect(0 check)
ery(fmt --check)
expect(0 "a new project is laid out")
same("${out}" "")
if(NOT compiles)
  return()
endif()
ery(run)
expect(0 run)
same("${out}" "Hello, Erydan!\nTotal: 60\n")
ery(test)
expect(0 test)
says("1 passed, 0 failed")

# Running and testing keep nothing in the project.
if(EXISTS ${at}/build)
  message(FATAL_ERROR "run or test wrote into the project")
endif()

# Builds of one project at the same time, the first ones too.
execute_process(COMMAND ${cli} build COMMAND ${cli} build COMMAND ${cli} build
  COMMAND ${cli} build WORKING_DIRECTORY ${at} TIMEOUT 120
  RESULTS_VARIABLE all OUTPUT_VARIABLE out ERROR_VARIABLE err)
# They form a pipeline here. One that is done may find that the next no longer
# reads its line, which is the only thing that a build writes when it succeeds.
foreach(one ${all})
  if(NOT one MATCHES "^(0|SIGPIPE)$")
    message(FATAL_ERROR "a build beside others: ${all}\n${err}")
  endif()
endforeach()
file(GLOB left RELATIVE ${at}/build ${at}/build/*)
same("${left}" ".erydan;debug")

# Every build is made again, and a file that holds it already is not written.
file(TIMESTAMP ${at}/build/debug/hello first "%s")
execute_process(COMMAND ${CMAKE_COMMAND} -E sleep 1.1)
ery(build)
expect(0 build)
says("unchanged: build/debug/hello")
says("cache=miss")
file(TIMESTAMP ${at}/build/debug/hello second "%s")
same("${first}" "${second}")
ery(build --release)
says("built: build/release/hello")
# Where no native code can be linked it is C, and that is said.
if(direct)
  says("backend=native")
else()
  says("backend=c")
  says("fallback=true")
endif()
says("profile=release")
ery(build --release)
says("unchanged: build/release/hello")
says("cache=miss")
if(NOT direct)
  ery(build --release --backend native)
  expect(1 "native code for no target")
  says("error[E503]")
  ery(build --release --backend c --json)
  expect(0 "C as it was asked for")
  string(JSON got GET "${out}" backend)
  same("${got}" c)
  string(JSON got GET "${out}" profile)
  same("${got}" release)
else()
  ery(build --release --backend native --json)
  expect(0 "build release native json")
  string(JSON got GET "${out}" version)
  same("${got}" 13)
  string(JSON got GET "${out}" kind)
  same("${got}" build)
  string(JSON got GET "${out}" backend)
  same("${got}" native)
  string(JSON got GET "${out}" profile)
  same("${got}" release)
  string(JSON got GET "${out}" fallback)
  same("${got}" OFF)
  string(JSON got GET "${out}" cache)
  same("${got}" miss)
  ery(build --release --backend c --json)
  expect(0 "build release c json")
  string(JSON got GET "${out}" backend)
  same("${got}" c)
  string(JSON got GET "${out}" profile)
  same("${got}" release)
  string(JSON got GET "${out}" cache)
  same("${got}" miss)
  ery(build --release --backend native --json)
  expect(0 "switch back to native")
  string(JSON got GET "${out}" backend)
  same("${got}" native)
  string(JSON got GET "${out}" cache)
  same("${got}" miss)
endif()
file(READ ${at}/src/greeting.ery module)
string(REPLACE "Hello" "Howdy" changed "${module}")
file(WRITE ${at}/src/greeting.ery "${changed}")
ery(run)
same("${out}" "Howdy, Erydan!\nTotal: 60\n")
ery(test)
expect(1 "the test sees the module")
says("FAIL  tests/main_test.ery \"greets by name\"")
says("error[E021]: assertion does not hold")
says("--> tests/main_test.ery:4:5")
says("0 passed, 1 failed")
file(WRITE ${at}/src/greeting.ery "${module}")
ery(build)
says("unchanged: build/debug/hello")
execute_process(COMMAND ${at}/build/debug/hello OUTPUT_VARIABLE out RESULT_VARIABLE status TIMEOUT 10)
same("${status}${out}" "0Hello, Erydan!\nTotal: 60\n")
# A file that is not what is built is replaced.
file(APPEND ${at}/build/debug/hello "x")
ery(build)
says("built: build/debug/hello")
execute_process(COMMAND ${at}/build/debug/hello OUTPUT_VARIABLE out RESULT_VARIABLE status TIMEOUT 10)
same("${status}${out}" "0Hello, Erydan!\nTotal: 60\n")
# So is one with the same bytes that cannot run.
file(CHMOD ${at}/build/debug/hello PERMISSIONS OWNER_READ OWNER_WRITE)
ery(build)
says("built: build/debug/hello")
# What a build that was stopped left, and what 0.0.1 kept, are removed.
string(REPEAT "a" 64 key)
file(WRITE ${at}/build/staging/program "x")
file(WRITE ${at}/build/staging/.ery-abc123/unit.o "x")
file(WRITE ${at}/build/cache/${key} "#!/bin/sh\nexit 9\n")
file(WRITE ${at}/build/cache/${key}.sum "x")
ery(build)
expect(0 "after a build that was stopped")
file(GLOB left RELATIVE ${at}/build ${at}/build/*)
same("${left}" ".erydan;debug;release")
# From a directory below too.
file(MAKE_DIRECTORY ${at}/src/deep)
set(at ${work}/hello/src/deep)
ery(check)
expect(0 "from below")
set(at ${work}/hello)

# clean removes what was made, and only that.
file(WRITE ${at}/build/mine.txt "mine")
file(WRITE ${at}/build/cache/notes.txt "mine too")
file(WRITE ${at}/build/staging/program "stopped")
ery(clean)
expect(0 clean)
file(GLOB_RECURSE left RELATIVE ${at}/build ${at}/build/*)
same("${left}" ".erydan;cache/notes.txt;mine.txt")
file(REMOVE_RECURSE ${at}/build)
ery(clean)
expect(0 "nothing to clean")
file(MAKE_DIRECTORY ${at}/build)
file(WRITE ${at}/build/theirs.txt "x")
ery(clean)
expect(1 "a build of someone else")
ery(build)
expect(1 "and nothing is written to it")
file(GLOB left RELATIVE ${at}/build ${at}/build/*)
same("${left}" "theirs.txt")
file(REMOVE_RECURSE ${at}/build)
# Nor is a link followed out of the project.
file(MAKE_DIRECTORY ${work}/outside)
file(WRITE ${work}/outside/kept.txt "x")
file(CREATE_LINK ${work}/outside ${at}/build SYMBOLIC)
ery(build)
expect(1 "build is a link")
ery(clean)
expect(1 "build is a link")
file(REMOVE ${at}/build)
if(NOT EXISTS ${work}/outside/kept.txt)
  message(FATAL_ERROR "clean left the project")
endif()

# Deadlines, traps and output of tests.
file(WRITE ${at}/tests/other_test.ery "test \"goes on\"\n    x = 0\n    while true\n        x = 1 - x\n    end\nend\n
test \"traps\"\n    a = [1]\n    i = 3\n    print(\"before\")\n    assert a[i] == 1\nend\n")
ery(test --timeout 1)
expect(1 "two bad tests")
says("test took too long")
says("test ended with a trap")
says("before")
says("1 passed, 2 failed")
ery(check tests/other_test.ery)
expect(0 "a file with tests alone")
ery(test tests/main_test.ery)
expect(0 "one file")
file(REMOVE ${at}/tests/other_test.ery)

# The manifest is data with one meaning.
file(READ ${at}/ery.toml manifest)
foreach(bad "name = \"x\"\nname = \"y\"" "nothing = 1" "[scripts]\nrun = \"rm\""
    "edition = \"2026\"" "edition = \"2028\"\nname = \"x\"\nentry = \"src/main.ery\""
    "name = \"x\"\nedition = \"2026\"\nentry = \"../main.ery\""
    "name = \"x\"\nedition = \"2026\"\nentry = \"/etc/main.ery\""
    "name = \"x\"\nedition = \"2026\"\nentry = \"src/main.ery\"\n[permissions]\nnetwork = 1"
    "name = \"x\"\nedition = \"2026\"\nentry = \"src/main.ery\"\n[permissions]\nstore = 1"
    "name = \"x\"\nedition = \"2026\"\nentry = \"src/main.ery\"\n[permissions]\nstore = true\nstore = false")
  file(WRITE ${at}/ery.toml "${bad}\n")
  ery(check)
  expect(2 "${bad}")
  says("E018")
endforeach()
file(WRITE ${at}/ery.toml "${manifest}")

# Diagnostics for people and for tools.
file(READ ${at}/src/main.ery main)
file(WRITE ${at}/src/main.ery "def main()\n    x: Byte = 300\nend\n")
ery(check)
expect(1 "a literal outside its type")
says("error[E203]: literal outside its type
 --> src/main.ery:2:15
  |
2 |     x: Byte = 300
  |               ^^^
")
ery(check --diagnostics json)
expect(1 "the same as JSON")
string(JSON got GET "${out}" version)
same("${got}" 4)
foreach(pair code:E203 line:2 column:15 start:25 end:28 file:src/main.ery kind:diagnostic)
  string(REPLACE ":" ";" pair ${pair})
  list(GET pair 0 key)
  list(GET pair 1 want)
  string(JSON got GET "${out}" ${key})
  same("${got}" "${want}")
endforeach()
file(WRITE ${at}/src/main.ery "${main}")

# Classic modules in a project of the 2026 edition.
file(WRITE ${at}/src/old.ery "pub fn twice(n: u64) { n + n }\n")
file(WRITE ${at}/src/main.ery "use old\n\ndef main()\n    print(\"{old.twice(21)}\")\nend\n")
ery(run)
expect(1 "the module is not of this edition")
file(WRITE ${at}/ery.toml "${manifest}\n[editions]\nclassic = [\"old\"]\n")
ery(run)
expect(0 "it is Classic")
same("${out}" "42\n")
ery(fmt)
expect(0 "both editions are laid out")
file(READ ${at}/src/old.ery old)
same("${old}" "pub fn twice(n: u64) { n + n }\n")

# init leaves what is there.
set(at ${work}/found)
file(WRITE ${at}/README.md "mine\n")
ery(init)
expect(0 init)
file(READ ${at}/README.md readme)
same("${readme}" "mine\n")
ery(init)
expect(1 "a project is there")
ery(run)
expect(0 "the project runs")

# Every kind of project is one: checked, laid out, tested and built.
set(at ${work})
ery(templates)
expect(0 templates)
string(REGEX MATCHALL "\n  [a-z]+ " kinds "\n${out}")
string(REGEX REPLACE "[\n ]" "" kinds "${kinds}")
same("${kinds}" "cli;web;api;tool;wasm")
file(GLOB there RELATIVE ${root}/templates ${root}/templates/*)
list(LENGTH there count)
same("${count}" 5)
foreach(kind ${kinds})
  set(at ${work})
  ery(new from-${kind} --template ${kind})
  expect(0 "a project of the kind ${kind}")
  set(at ${work}/from-${kind})
  # What the project got is what the repository shows.
  file(GLOB_RECURSE sources RELATIVE ${root}/templates/${kind} ${root}/templates/${kind}/*.ery)
  foreach(source ${sources})
    file(SHA256 ${root}/templates/${kind}/${source} want)
    file(SHA256 ${at}/${source} got)
    same("${got}" "${want}")
  endforeach()
  ery(check)
  expect(0 "${kind} is checked")
  ery(fmt --check)
  expect(0 "${kind} is laid out")
  ery(test)
  expect(0 "the tests of ${kind}")
  says(" 0 failed")
  ery(build)
  expect(0 "${kind} is built")
endforeach()
# --web is the short way to say one of them, and only one may be said.
set(at ${work})
ery(new short --web)
expect(0 "--web")
file(READ ${work}/short/src/routes.ery got)
file(READ ${root}/templates/web/src/routes.ery want)
same("${got}" "${want}")
foreach(bad "--template;nothing" "--web;--template;api" "--template")
  ery(new refused ${bad})
  expect(2 "${bad}")
  says("E012")
  if(EXISTS ${work}/refused)
    message(FATAL_ERROR "a refused project left a directory")
  endif()
endforeach()
ery(run --template cli)
expect(2 "a template is for a new project")
file(MAKE_DIRECTORY ${work}/init-api)
set(at ${work}/init-api)
ery(init --template api)
expect(0 "init of a kind")

# The API keeps, updates and deletes notes in a versioned snapshot store
# (ADR 038), refuses invalid inputs, and never recycles deleted IDs.
file(MAKE_DIRECTORY ${work}/api-store)
set(ENV{ERYDAN_STORE_DIR} "${work}/api-store")
string(REPEAT "a" 200 longest)
file(WRITE ${at}/tests/kept_test.ery "use web
use notes

test \"notes are created and read\"
    first = notes.create(web.request(\"POST\", \"/notes\", \"\\{\\\"title\\\":\\\"${longest}\\\"\\}\"))
    assert first.code == 201
    second = notes.create(web.request(\"POST\", \"/notes\", \"\\{\\\"title\\\":\\\"two\\\"\\}\"))
    assert second.content() == \"\\{\\\"id\\\":2,\\\"revision\\\":1,\\\"title\\\":\\\"two\\\"\\}\"
    req = web.request_for(\"/notes/:id\", \"GET\", \"/notes/2\", \"\")
    found = notes.show(move(req))
    assert found.content() == \"\\{\\\"id\\\":2,\\\"revision\\\":1,\\\"title\\\":\\\"two\\\"\\}\"
    counted = notes.index(web.request(\"GET\", \"/notes\", \"\"))
    assert counted.content() == \"\\{\\\"count\\\":2\\}\"
    long = notes.create(web.request(\"POST\", \"/notes\", \"\\{\\\"title\\\":\\\"${longest}a\\\"\\}\"))
    assert long.code == 422
end

test \"notes are updated, deleted and never recycled\"
    stale = web.request_for(\"/notes/:id\", \"PUT\", \"/notes/2\", \"\\{\\\"title\\\":\\\"bad\\\",\\\"revision\\\":9\\}\")
    stale_res = notes.update(move(stale))
    assert stale_res.code == 409
    edited = web.request_for(\"/notes/:id\", \"PUT\", \"/notes/2\", \"\\{\\\"title\\\":\\\"updated\\\",\\\"revision\\\":1\\}\")
    changed = notes.update(move(edited))
    assert changed.code == 200
    assert changed.content() == \"\\{\\\"id\\\":2,\\\"revision\\\":2,\\\"title\\\":\\\"updated\\\"\\}\"
    old_del = web.request_for(\"/notes/:id\", \"DELETE\", \"/notes/2?revision=1\", \"\")
    old_res = notes.remove(move(old_del))
    assert old_res.code == 409
    del = web.request_for(\"/notes/:id\", \"DELETE\", \"/notes/2?revision=2\", \"\")
    removed = notes.remove(move(del))
    assert removed.code == 200
    assert removed.content() == \"\\{\\\"id\\\":2,\\\"revision\\\":3,\\\"deleted\\\":true\\}\"
    gone = web.request_for(\"/notes/:id\", \"GET\", \"/notes/2\", \"\")
    gone_res = notes.show(move(gone))
    assert gone_res.code == 404
    revive = web.request_for(\"/notes/:id\", \"PUT\", \"/notes/2\", \"\\{\\\"title\\\":\\\"back\\\",\\\"revision\\\":2\\}\")
    revive_res = notes.update(move(revive))
    assert revive_res.code == 409
    again = web.request_for(\"/notes/:id\", \"DELETE\", \"/notes/2?revision=3\", \"\")
    again_res = notes.remove(move(again))
    assert again_res.code == 404
    left = notes.index(web.request(\"GET\", \"/notes\", \"\"))
    assert left.content() == \"\\{\\\"count\\\":1\\}\"
    third = notes.create(web.request(\"POST\", \"/notes\", \"\\{\\\"title\\\":\\\"three\\\"\\}\"))
    assert third.content() == \"\\{\\\"id\\\":3,\\\"revision\\\":1,\\\"title\\\":\\\"three\\\"\\}\"
end
")
ery(test tests/kept_test.ery)
expect(0 "notes")
if(NOT EXISTS ${work}/api-store/snapshot.ery)
  message(FATAL_ERROR "no snapshot was written to ERYDAN_STORE_DIR")
endif()
file(SIZE ${work}/api-store/snapshot.ery snap_size)
same("${snap_size}" "14368")
if(EXISTS ${at}/note-1 OR EXISTS ${at}/note-2)
  message(FATAL_ERROR "notes wrote legacy files into the project")
endif()

# A slot is used again after a removal, and an ID never is, not even the
# highest one. Only 64 notes at the same time are too many.
file(MAKE_DIRECTORY ${work}/full-store)
set(ENV{ERYDAN_STORE_DIR} "${work}/full-store")
file(WRITE ${at}/tests/full_test.ery "use store

test \"a removed note leaves room and keeps its id\"
    i = 0
    while i < 64
        added = store.add(\"note\")
        assert added.status == store.Status.Ok
        assert added.id == i + 1
        i = i + 1
    end
    over = store.add(\"one more\")
    assert over.status == store.Status.Full
    gone = store.remove(10, 1)
    assert gone.status == store.Status.Ok
    next = store.add(\"next\")
    assert next.status == store.Status.Ok
    assert next.id == 65
    last = store.remove(65, 1)
    assert last.status == store.Status.Ok
    after = store.add(\"after\")
    assert after.status == store.Status.Ok
    assert after.id == 66
    room = own(Byte, 200)
    old = store.read(10, room)
    assert old.status == store.Status.Missing
    newest = store.read(66, room)
    assert newest.status == store.Status.Ok
    assert Text(room[..newest.count]) == \"after\"
    replaced = store.update(10, 2, \"back\")
    assert replaced.status == store.Status.Conflict
    never = store.update(67, 1, \"none\")
    assert never.status == store.Status.Missing
    counted = store.count()
    assert counted.count == 64
end
")
ery(test tests/full_test.ery)
expect(0 "a full store")
# How many there are is one number of the project.
file(READ ${at}/src/store.ery kept)
string(REPLACE "const SLOTS = 64\n" "const SLOTS = 1000\n" larger "${kept}")
if(larger STREQUAL kept)
  message(FATAL_ERROR "the store of the template does not state its slots")
endif()
file(WRITE ${at}/src/store.ery "${larger}")
file(MAKE_DIRECTORY ${work}/large-store)
set(ENV{ERYDAN_STORE_DIR} "${work}/large-store")
file(WRITE ${at}/tests/full_test.ery "use store

test \"more notes than the template has\"
    i = 0
    while i < 70
        added = store.add(\"note\")
        assert added.status == store.Status.Ok
        assert added.id == i + 1
        i = i + 1
    end
    counted = store.count()
    assert counted.count == 70
end
")
ery(test tests/full_test.ery)
expect(0 "a larger store")
file(SIZE ${work}/large-store/snapshot.ery snap_size)
same("${snap_size}" "224032")
file(WRITE ${at}/src/store.ery "${kept}")
file(REMOVE ${at}/tests/full_test.ery)
unset(ENV{ERYDAN_STORE_DIR})

# A writer that loses to others every time is told to try again. Only a revision
# that is not the one of the note is a conflict. The store here always has the
# note 1 with the revision 1, and somebody else is always faster.
file(READ ${at}/src/store.ery kept)
string(REPLACE "use std.store" "use rival" rivalled "${kept}")
string(REPLACE "store." "rival." rivalled "${rivalled}")
file(WRITE ${at}/src/store.ery "${rivalled}")
file(WRITE ${at}/src/rival.ery "pub enum Status
    Ok
    Missing
    Small
    Busy
    Conflict
    Invalid
    Failed
    UnknownCommit
end

pub struct Result
    count: UInt
    status: Status
end

pub def read(buf: mut Bytes) -> Result
    i = 0
    while i < buf.len
        buf[i] = 0
        i = i + 1
    end
    buf[0] = 69
    buf[1] = 83
    buf[2] = 78
    buf[3] = 65
    buf[4] = 80
    buf[5] = 49
    buf[6] = 2
    buf[8] = 64
    buf[16] = 208
    buf[24] = 1
    buf[32] = 1
    buf[40] = 2
    buf[48] = 1
    buf[56] = 97
    Result(count: buf.len, status: Status.Ok)
end

pub def commit(expected: UInt, data: Bytes) -> Result
    if expected != 1 or data.len == 0
        return Result(count: 0, status: Status.Invalid)
    end
    Result(count: 0, status: Status.Conflict)
end
")
file(WRITE ${at}/tests/rival_test.ery "use web
use notes

def put(revision: UInt) -> UInt
    req = web.request_for(\"/notes/:id\", \"PUT\", \"/notes/1\", \"\\{\\\"title\\\":\\\"b\\\",\\\"revision\\\":{revision}\\}\")
    res = notes.update(move(req))
    res.code
end

test \"losing to other writers is busy, and a wrong revision is a conflict\"
    made = notes.create(web.request(\"POST\", \"/notes\", \"\\{\\\"title\\\":\\\"a\\\"\\}\"))
    assert made.code == 503
    assert put(1) == 503
    assert put(2) == 409
    del = web.request_for(\"/notes/:id\", \"DELETE\", \"/notes/1?revision=1\", \"\")
    gone = notes.remove(move(del))
    assert gone.code == 503
    old = web.request_for(\"/notes/:id\", \"DELETE\", \"/notes/1?revision=2\", \"\")
    stale = notes.remove(move(old))
    assert stale.code == 409
end
")
ery(test tests/rival_test.ery)
expect(0 "a store with a faster writer")
file(REMOVE ${at}/tests/rival_test.ery ${at}/src/rival.ery)
file(WRITE ${at}/src/store.ery "${kept}")

# A damaged note inside a valid snapshot is answered with 500, never a crash.
# A file cut short can end inside a character. The others are no UTF-8 either.
file(MAKE_DIRECTORY ${work}/damaged-store)
set(ENV{ERYDAN_STORE_DIR} "${work}/damaged-store")
file(WRITE ${at}/tests/seed_test.ery "use std.store

test \"seed damaged snapshot\"
    buf = own(Byte, 14368)
    buf[0] = 69
    buf[1] = 83
    buf[2] = 78
    buf[3] = 65
    buf[4] = 80
    buf[5] = 49
    buf[6] = 2
    buf[8] = 64
    buf[16] = 208
    buf[24] = 1
    buf[32] = 1
    buf[40] = 5
    buf[48] = 1
    buf[56] = 99
    buf[57] = 97
    buf[58] = 102
    buf[59] = 195
    res = store.commit(0, buf)
    assert res.status == store.Status.Ok
end
")
ery(test tests/seed_test.ery)
expect(0 "seed damaged snapshot")
file(REMOVE ${at}/tests/seed_test.ery)
file(WRITE ${at}/tests/damaged_test.ery "use web
use notes

test \"what is no UTF-8 is an error\"
    req = web.request_for(\"/notes/:id\", \"GET\", \"/notes/1\", \"\")
    res = notes.show(move(req))
    assert res.code == 500
end
")
ery(test tests/damaged_test.ery)
expect(0 "a note that is cut UTF-8")
file(REMOVE ${at}/tests/damaged_test.ery)
# So is one whose slots cannot be: an id that two have, one above the generation,
# and a revision without an id. The first of each is right.
foreach(slots "256 1;264 2;272 1" "48 3" "48 0")
  file(REMOVE ${work}/damaged-store/snapshot.ery)
  set(wrong "")
  foreach(pair ${slots})
    string(REPLACE " " "] = " pair "${pair}")
    string(APPEND wrong "    buf[${pair}\n")
  endforeach()
  foreach(damage "" "${wrong}")
    set(want 200)
    if(damage)
      set(want 500)
    endif()
    file(REMOVE ${work}/damaged-store/snapshot.ery)
    file(WRITE ${at}/tests/slots_test.ery "use std.store
use web
use notes

test \"slots that cannot be are an error\"
    buf = own(Byte, 14368)
    buf[0] = 69
    buf[1] = 83
    buf[2] = 78
    buf[3] = 65
    buf[4] = 80
    buf[5] = 49
    buf[6] = 2
    buf[8] = 64
    buf[16] = 208
    buf[24] = 1
    buf[32] = 1
    buf[40] = 2
    buf[48] = 1
    buf[56] = 97
${damage}    res = store.commit(0, buf)
    assert res.status == store.Status.Ok
    listed = notes.index(web.request(\"GET\", \"/notes\", \"\"))
    assert listed.code == ${want}
end
")
    ery(test tests/slots_test.ery)
    expect(0 "slots with [${damage}] are ${want}")
  endforeach()
endforeach()
file(REMOVE ${at}/tests/slots_test.ery)
# A snapshot whose format is damaged is answered with 500, never empty 200.
file(WRITE ${work}/damaged-store/snapshot.ery "short")
file(WRITE ${at}/tests/damaged_test.ery "use web
use notes

test \"a damaged snapshot is an error\"
    res = notes.index(web.request(\"GET\", \"/notes\", \"\"))
    assert res.code == 500
end
")
ery(test tests/damaged_test.ery)
expect(0 "a damaged snapshot")
file(REMOVE ${at}/tests/damaged_test.ery)
unset(ENV{ERYDAN_STORE_DIR})

# Without ERYDAN_STORE_DIR, with a symlink store dir, or with a truncated
# snapshot, lookup and create fail closed with 500.
file(MAKE_DIRECTORY ${work}/lookup/real-store)
set(at ${work}/lookup)
ery(init --template api)
expect(0 "a project whose store fails")
file(WRITE ${at}/src/main.ery "use web
use notes

def main()
    listed = notes.index(web.request(\"GET\", \"/notes\", \"\"))
    made = notes.create(web.request(\"POST\", \"/notes\", \"\\{\\\"title\\\":\\\"a\\\"\\}\"))
    print(\"{listed.code} {made.code}\")
    0
end
")
ery(build)
expect(0 "build")
execute_process(COMMAND ${at}/build/debug/lookup WORKING_DIRECTORY ${at} TIMEOUT 20
  RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err)
expect(0 "unset ERYDAN_STORE_DIR")
same("${out}" "500 500\n")
file(CREATE_LINK ${work}/lookup/real-store ${at}/link-store SYMBOLIC)
set(ENV{ERYDAN_STORE_DIR} "${at}/link-store")
execute_process(COMMAND ${at}/build/debug/lookup WORKING_DIRECTORY ${at} TIMEOUT 20
  RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err)
expect(0 "symlink ERYDAN_STORE_DIR")
same("${out}" "500 500\n")
file(WRITE ${work}/lookup/real-store/snapshot.ery "short")
set(ENV{ERYDAN_STORE_DIR} "${work}/lookup/real-store")
execute_process(COMMAND ${at}/build/debug/lookup WORKING_DIRECTORY ${at} TIMEOUT 20
  RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err)
expect(0 "damaged snapshot.ery")
same("${out}" "500 500\n")
unset(ENV{ERYDAN_STORE_DIR})

# Concurrent two-process writes through the api template store serialize via
# flock and preserve both notes with distinct IDs and monotonic generation.
file(MAKE_DIRECTORY ${work}/race-store)
file(WRITE ${at}/src/main.ery "use web
use notes

def main()
    made = notes.create(web.request(\"POST\", \"/notes\", \"\\{\\\"title\\\":\\\"from-worker\\\"\\}\"))
    print(\"{made.code}\")
    if made.code == 500
        print(Text(made.content()))
    end
    0
end
")
ery(build)
expect(0 "build race worker")
set(ENV{ERYDAN_STORE_DIR} "${work}/race-store")
execute_process(
  COMMAND /bin/sh -c "\"$1\" >\"$2\" & p=$!; \"$1\" >\"$3\"; rc2=$?; wait $p; rc1=$?; exit $((rc1 | rc2))"
    sh ${at}/build/debug/lookup ${work}/race-1.out ${work}/race-2.out
  WORKING_DIRECTORY ${at} TIMEOUT 20 RESULT_VARIABLE status OUTPUT_VARIABLE race_out ERROR_VARIABLE race_err)
unset(ENV{ERYDAN_STORE_DIR})
expect(0 "concurrent api workers")
file(READ ${work}/race-1.out r1)
file(READ ${work}/race-2.out r2)
string(STRIP "${r1}" r1)
string(STRIP "${r2}" r2)
set(created_count 0)
foreach(code "${r1}" "${r2}")
  if(code STREQUAL "201")
    math(EXPR created_count "${created_count} + 1")
  elseif(NOT code STREQUAL "503")
    message(FATAL_ERROR "unexpected concurrent api status: r1=${r1}, r2=${r2}")
  endif()
endforeach()
if(created_count EQUAL 0)
  message(FATAL_ERROR "no concurrent api worker succeeded: r1=${r1}, r2=${r2}")
endif()
set(second_check "")
if(created_count EQUAL 2)
  set(second_check "    n2 = web.request_for(\"/notes/:id\", \"GET\", \"/notes/2\", \"\")\n    r2 = notes.show(move(n2))\n    assert r2.code == 200\n")
endif()
file(WRITE ${at}/tests/check_race_test.ery "use web
use notes

test \"concurrent workers preserve committed notes\"
    listed = notes.index(web.request(\"GET\", \"/notes\", \"\"))
    assert listed.content() == \"\\{\\\"count\\\":${created_count}\\}\"
    n1 = web.request_for(\"/notes/:id\", \"GET\", \"/notes/1\", \"\")
    r1 = notes.show(move(n1))
    assert r1.code == 200
${second_check}end
")
set(ENV{ERYDAN_STORE_DIR} "${work}/race-store")
ery(test tests/check_race_test.ery)
unset(ENV{ERYDAN_STORE_DIR})
expect(0 "concurrent workers preserved ${created_count} note(s)")

# init over a program that is there says what it allows it and what it left.
file(MAKE_DIRECTORY ${work}/adopt/src)
set(at ${work}/adopt)
file(WRITE ${at}/src/main.ery "def main()\n    0\nend\n")
file(WRITE ${at}/.gitignore "mine\n")
ery(init --template api)
expect(0 "init over a program")
says("ery.toml allows the program: network, store\n")
says("kept src/main.ery, which was there\n")
says("kept .gitignore, which was there\n")
says("add these lines to .gitignore if they are missing:\n/build/\n")
file(READ ${at}/.gitignore got)
same("${got}" "mine\n")
# A kind without permissions in a new directory has nothing to say.
set(at ${work})
ery(new silent)
expect(0 "nothing to say")
same("${out}" "created silent\n  cd silent\n  ery run\n")

# The command of the template `tool` counts a file.
set(at ${work}/from-tool)
file(WRITE ${at}/words.txt "one two\nthree\n")
ery(run -- words.txt)
expect(0 "the tool")
same("${out}" "2 lines, 3 words, 14 bytes\n")
ery(run)
expect(2 "the tool without a file")
ery(run -- absent)
expect(1 "the tool with a file that is not there")

# One program on every backend, with one output.
set(at ${work})
configure_file(${root}/examples/edition/tour.ery ${work}/tour.ery COPYONLY)
file(READ ${root}/examples/edition/tour.txt want)
ery(run tour.ery)
expect(0 "tour")
same("${out}" "${want}")
ery(run tour.ery --release)
expect(0 "tour through C")
same("${out}" "${want}")
ery(run tour.ery --app --edition 2026)
expect(0 "tour in the interpreter")
same("${out}" "${want}")
foreach(place /tmp /var/tmp)
  file(GLOB left "${place}/ery-??????/program")
  if(left)
    message(FATAL_ERROR "a program was left behind")
  endif()
endforeach()
# Human commands (`ery run`, `ery FILE.ery`, `ery dev`) grant host permissions
# by default; ery.toml can opt out with false and the tool protocol stays strict.
file(WRITE ${at}/reads.ery "use fs\n\ndef main()\n    room = own(Byte, 8)\n    _ = fs.read_file(\"a\", room)\nend\n")
ery(run reads.ery)
expect(0 "reads without flag")
ery(reads.ery)
expect(0 "file shortcut for reads")
ery(run reads.ery --app)
expect(2 "tool protocol still requires permission for files")
says("E016")
file(WRITE ${at}/stores.ery "use std.store\n\ndef main()\n    room = own(Byte, 8)\n    _ = store.read(room)\nend\n")
ery(run stores.ery)
expect(0 "stores without flag")
ery(stores.ery)
expect(0 "file shortcut for stores")
ery(run stores.ery --app)
expect(2 "tool protocol still requires permission for store")
says("E029")
ery(tour.ery)
expect(0 "file shortcut for tour")
same("${out}" "${want}")

# Explicit opt-out in ery.toml still denies permissions until overridden.
set(deny ${work}/deny-proj)
file(MAKE_DIRECTORY ${deny}/src)
file(WRITE ${deny}/ery.toml "name = \"deny\"\nversion = \"0.1.0\"\nedition = \"2026\"\nentry = \"src/main.ery\"\n")
file(WRITE ${deny}/src/main.ery "use fs\n\ndef main()\n    room = own(Byte, 8)\n    _ = fs.read_file(\"a\", room)\nend\n")
set(at ${deny})
ery(run)
expect(0 "project without [permissions] allows files")
file(WRITE ${deny}/ery.toml "name = \"deny\"\nversion = \"0.1.0\"\nedition = \"2026\"\nentry = \"src/main.ery\"\n[permissions]\nfiles = false\nstore = false\nnetwork = false\n")
ery(run)
expect(1 "files = false denies files")
says("E016")
ery(run --allow-files)
expect(0 "flag overrides files = false")
file(WRITE ${deny}/src/main.ery "use std.store\n\ndef main()\n    room = own(Byte, 8)\n    _ = store.read(room)\nend\n")
ery(run)
expect(1 "store = false denies store")
says("E029")
ery(run --allow-store)
expect(0 "flag overrides store = false")
file(WRITE ${deny}/src/main.ery "use std.net\n\ndef main()\n    _ = net.now()\nend\n")
ery(run)
expect(1 "network = false denies network")
says("E017")
ery(run --allow-net)
expect(0 "flag overrides network = false")

# run --app explains E003 while preserving the protocol line and exit status 121.
set(at ${work})
file(WRITE ${at}/spin.ery "def main()\n    while true\n    end\nend\n")
ery(run spin.ery --app --edition 2026)
expect(121 "interpreter budget exhausted on run --app")
if(NOT err MATCHES "^E003 [0-9]+ [0-9]+\nnote: run --app uses the interpreter.*ery run")
  message(FATAL_ERROR "unexpected E003 stderr: ${err}")
endif()

# ery dev runs natively, keeps the previous process on build errors, restarts on
# valid saves, and stops cleanly on SIGTERM without leaving temporary binaries.
set(devdir ${work}/dev-test)
file(MAKE_DIRECTORY ${devdir})
file(WRITE ${devdir}/app.ery "def main()\n    print(\"v1\")\n    while true\n    end\nend\n")
file(WRITE ${work}/test-dev.sh "#!/bin/sh
set -eu
cli=\"$1\"
dir=\"$2\"
out=\"$dir/out\"
err=\"$dir/err\"
: >\"$out\"
: >\"$err\"
\"$cli\" dev \"$dir/app.ery\" >\"$out\" 2>\"$err\" &
pid=$!
trap 'kill -TERM \"$pid\" 2>/dev/null || true; wait \"$pid\" 2>/dev/null || true' EXIT
i=0
while ! grep -q '^v1$' \"$out\"; do
  i=$((i + 1))
  [ \"$i\" -lt 100 ] || { echo 'timed out waiting for v1'; cat \"$out\" \"$err\"; exit 1; }
  sleep 0.1
done
printf 'def main( broken\\n' >\"$dir/app.ery.tmp\"
mv \"$dir/app.ery.tmp\" \"$dir/app.ery\"
i=0
while ! grep -q 'build failed, keeping previous process' \"$err\"; do
  i=$((i + 1))
  [ \"$i\" -lt 100 ] || { echo 'timed out waiting for build failure note'; cat \"$out\" \"$err\"; exit 1; }
  sleep 0.1
done
kill -0 \"$pid\"
if grep -q 'exited' \"$err\"; then
  echo 'previous process exited on failed rebuild'
  cat \"$out\" \"$err\"
  exit 1
fi
sleep 0.1
printf 'def main()\\n    print(\"v2\")\\n    while true\\n    end\\nend\\n' >\"$dir/app.ery.tmp\"
mv \"$dir/app.ery.tmp\" \"$dir/app.ery\"
i=0
while ! grep -q '^v2$' \"$out\" || ! grep -q 'restarted' \"$err\"; do
  i=$((i + 1))
  [ \"$i\" -lt 100 ] || { echo 'timed out waiting for v2 restart'; cat \"$out\" \"$err\"; exit 1; }
  sleep 0.1
done
trap - EXIT
kill -TERM \"$pid\"
wait \"$pid\"
")
execute_process(COMMAND /bin/sh ${work}/test-dev.sh ${cli} ${devdir}
  TIMEOUT 30 RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err)
expect(0 "ery dev watch, keep-alive on error, restart, clean stop")
foreach(place /tmp /var/tmp)
  file(GLOB left "${place}/ery-??????/program")
  if(left)
    message(FATAL_ERROR "a program was left behind after ery dev: ${left}")
  endif()
endforeach()

# Every program in the documents for people is one.
file(MAKE_DIRECTORY ${work}/documents)
file(WRITE ${work}/documents/names.ery "pub def function()\nend\n")
set(programs 0)
foreach(document README.md docs/language/edition.md docs/language/web.md docs/projects.md
    skills/erydan/SKILL.md skills/erydan-backend/SKILL.md)
  file(READ ${root}/${document} rest)
  while(TRUE)
    string(FIND "${rest}" "```erydan\n" from)
    if(from EQUAL -1)
      break()
    endif()
    math(EXPR from "${from} + 10")
    string(SUBSTRING "${rest}" ${from} -1 rest)
    string(FIND "${rest}" "```" to)
    string(SUBSTRING "${rest}" 0 ${to} program)
    string(SUBSTRING "${rest}" ${to} -1 rest)
    math(EXPR programs "${programs} + 1")
    file(WRITE ${work}/documents/p${programs}.ery "${program}")
    ery(check documents/p${programs}.ery)
    expect(0 "a program in ${document}")
    if(NOT program MATCHES "(^|\n)(pub )?(fn|struct [A-Za-z]+ {)")
      ery(fmt --check documents/p${programs}.ery)
      expect(0 "its layout, in ${document}")
    endif()
  endwhile()
endforeach()
if(programs LESS 10)
  message(FATAL_ERROR "only ${programs} programs in the documents")
endif()

# A Classic file by itself runs as it always did, or when its edition is said.
file(WRITE ${at}/classic.ery "fn main() { 7 }\n")
foreach(more "" --allow-net --release)
  ery(run classic.ery ${more})
  expect(2 "not a form of the protocol")
  says("E012")
endforeach()
ery(run classic.ery --app)
expect(7 "the protocol")
ery(run classic.ery --edition classic)
expect(7 "the edition is said")

# Pure functions as a WebAssembly module.
ery(new pure)
set(at ${work}/pure)
configure_file(${root}/examples/edition/pure.ery ${at}/src/main.ery COPYONLY)
ery(build --wasm)
expect(0 "a module")
says("build/wasm/pure.wasm")
file(READ ${at}/build/wasm/pure.wasm magic HEX LIMIT 4)
same("${magic}" "0061736d")
if(node)
  file(WRITE ${work}/run.mjs "import fs from 'node:fs'
const m = await WebAssembly.instantiate(fs.readFileSync(process.argv[2]))
const e = m.instance.exports
console.log(String(e.ery_gcd(84n, 126n)), String(e.ery_main()))
")
  execute_process(COMMAND ${node} ${work}/run.mjs ${at}/build/wasm/pure.wasm
    OUTPUT_VARIABLE out ERROR_VARIABLE err RESULT_VARIABLE status TIMEOUT 20)
  expect(0 "the module runs")
  same("${out}" "42 18\n")
endif()

# An installed compiler needs nothing of the repository (including paths with spaces).
set(at ${work})
execute_process(COMMAND ${CMAKE_COMMAND} --install ${build} --prefix "${work}/Installed Space"
  OUTPUT_QUIET ERROR_VARIABLE err RESULT_VARIABLE status TIMEOUT 60)
expect(0 "install")
set(cli "${work}/Installed Space/bin/ery")
ery()
expect(0 "welcome from installed ery")
says("ery new hello")
ery(unknown-command)
expect(2 "unknown command")
same("${out}" "")
same("${err}" "error[E012]: invalid command or options\nRun 'ery help' to see available commands.\n")
set(at ${work}/quick-start)
file(MAKE_DIRECTORY "${at}")
ery(new hello)
expect(0 "create the starter project")
set(at ${at}/hello)
ery(run)
expect(0 "run the starter project")
says("Hello")
ery(test)
expect(0 "test the starter project")
says("1 passed, 0 failed")
set(at ${work})
ery(version)
expect(0 version)
ery(new away --web)
expect(0 "new --web")
set(at ${work}/away)
ery(check)
expect(0 check)
ery(test)
expect(0 test)
says("2 passed, 0 failed")
ery(fmt --check)
expect(0 "the web project is laid out")
ery(build)
expect(0 "build")
# This server uses std::netx and was just built, so its runtime is here.
ery(doctor)
expect(0 doctor)
says("network runtime  found\n")
file(REMOVE_RECURSE ${work})
