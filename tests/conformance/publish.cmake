# tooling/publish.sh with a stand-in for `gh`: which commit the tag of a release may
# be at, before and after it is published, and what is done and said if it is not.
#   cmake -Droot=DIR -P tests/conformance/publish.cmake
cmake_minimum_required(VERSION 4.5)
find_program(bash bash REQUIRED)
set(work ${CMAKE_CURRENT_BINARY_DIR}/publish-work)
file(REMOVE_RECURSE ${work})
file(MAKE_DIRECTORY ${work}/bin ${work}/dist)
file(WRITE ${work}/dist/RELEASE_NOTES.md "Notes.\n")
# `lookups` has a line for each time that the tag is looked up: `none`, `fail`, or
# what it points to. The object behind an annotated tag Tx is x, so TTx is a tag
# of a tag, and that of `broken` cannot be read. Everything asked is in `log`.
file(WRITE ${work}/bin/gh [=[#!/bin/sh
echo "$*" >> log
case "$*" in
  *matching-refs/tags/v1.2.3\ *)
    read -r line < lookups || { echo "one lookup too many" >> log; exit 1; }
    sed 1d lookups > rest && mv rest lookups
    echo "refs/tags/v1.2.30 commit OTHER"
    case "$line" in
      none) ;;
      fail) exit 1 ;;
      *) echo "refs/tags/v1.2.3 $line" ;;
    esac ;;
  *git/tags/broken\ *) exit 1 ;;
  *git/tags/TT*) echo "tag TA" ;;
  *git/tags/T*) tag=${2##*/T}; echo "commit $tag" ;;
  *"--json assets"*) echo "$ASSETS" ;;
  *"--json isDraft"*) test "$STATE" != fail && echo "$STATE" ;;
  *"--json url"*) echo "the page" ;;
  "release view"*) test "$EXISTS" = yes ;;
  "release create"*) ;;
  "release edit"*--draft=true*) test "$WITHDRAW" = yes ;;
  "release edit"*--draft=false*) ;;
  *) echo "not expected" >> log; exit 1 ;;
esac
]=])
file(WRITE ${work}/bin/sleep "#!/bin/sh\n") # the script waits between its lookups
file(CHMOD ${work}/bin/gh ${work}/bin/sleep PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)

# One run. `lookups` are separated by commas, and it has to use all of them. `done` is
# what it did to the release: create, target (it named the commit), publish, withdraw.
function(run what lookups status done says)
  string(REPLACE "," "\n" lines "${lookups}")
  if(NOT lines STREQUAL "")
    string(APPEND lines "\n")
  endif()
  file(WRITE ${work}/lookups "${lines}")
  file(REMOVE ${work}/log ${work}/summary)
  execute_process(COMMAND ${CMAKE_COMMAND} -E env "PATH=${work}/bin:/usr/bin:/bin"
    TAG=v1.2.3 VERSION=1.2.3 COMMIT_SHA=A DRAFT=false EXISTS=no ASSETS=17 STATE=true
    WITHDRAW=yes GITHUB_REPOSITORY=o/r GITHUB_SERVER_URL=server GITHUB_RUN_ID=1
    RUNNER_TEMP=${work} GITHUB_STEP_SUMMARY=${work}/summary ${ARGN}
    ${bash} ${root}/tooling/publish.sh
    WORKING_DIRECTORY ${work} TIMEOUT 20
    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  file(READ ${work}/log log)
  file(READ ${work}/lookups left)
  set(did "")
  foreach(step "create:release create" "target:--target A" "publish:--draft=false" "withdraw:--draft=true")
    string(REGEX MATCH "^([a-z]+):(.*)$" step "${step}")
    set(name ${CMAKE_MATCH_1})
    string(FIND "${log}" "${CMAKE_MATCH_2}" at)
    if(NOT at EQUAL -1)
      list(APPEND did ${name})
    endif()
  endforeach()
  list(JOIN did " " did)
  string(FIND "${err}." "${says}" at) # the point, since nothing is not found in nothing
  if(NOT rc STREQUAL status OR NOT did STREQUAL done OR at EQUAL -1 OR NOT left STREQUAL "" OR
     log MATCHES "too many|not expected" OR (says STREQUAL "" AND NOT err STREQUAL ""))
    message(FATAL_ERROR "${what}: status ${rc}, not ${status}. Did \"${did}\", not \"${done}\". "
      "Wanted \"${says}\" in\n${err}\nLookups left: ${left}\nAsked:\n${log}")
  endif()
endfunction()

# Published: the tag is made with the release, or was at the commit all the time.
run("no tag" "none,none,commit A" 0 "create target publish" "")
run("a tag" "commit A,commit A,commit A" 0 "create publish" "")
run("an annotated tag" "tag TA,tag TA,tag TA" 0 "create publish" "")
run("a tag of a tag" "tag TTA,tag TTA,tag TTA" 0 "create publish" "")
run("a tag seen late" "none,none,none,fail,none,none,commit A" 0 "create target publish" "")

# Nothing is created.
set(elsewhere "is at 'B', but this release was built from A")
run("a tag elsewhere" "commit B" 1 "" "${elsewhere}")
run("an annotated tag elsewhere" "tag TB" 1 "" "${elsewhere}")
run("no answer" "fail" 1 "" "")
run("no answer about the annotated tag" "tag broken" 1 "" "")

run("a release that exists" "" 1 "" "already exists" EXISTS=yes)

# A draft is left and not published.
run("too few files" "none" 1 "create target" "has 16 assets, expected 17" ASSETS=16)
run("a tag moved during the upload" "commit A,commit B" 1 "create" "${elsewhere}")
run("a tag made during the upload" "none,commit B" 1 "create target" "${elsewhere}")
run("no answer after the upload" "none,fail" 1 "create target" "")
run("a draft" "none,none" 0 "create target" "" DRAFT=true)
run("a draft of a tag" "commit A,commit A" 0 "create" "" DRAFT=true)
run("a draft whose tag moved" "none,commit B" 1 "create target" "${elsewhere}" DRAFT=true)

# Withdrawn, but only for a tag that was read.
set(raced "none,none,commit B")
set(all "create target publish withdraw")
run("withdrawn" "${raced}" 1 "${all}" "the release is a draft again")
run("withdrawn although the request failed" "${raced}" 1 "${all}" "the release is a draft again" WITHDRAW=no)
run("not withdrawn" "${raced}" 1 "${all}" "STILL PUBLIC" WITHDRAW=no STATE=false)
run("not withdrawn although accepted" "${raced}" 1 "${all}" "STILL PUBLIC" STATE=false)
run("perhaps withdrawn" "${raced}" 1 "${all}" "could not be confirmed" STATE=fail)
run("a tag that cannot be read" "none,none,fail,none,fail,none,fail" 1 "create target publish"
  "its tag could not be read")
file(REMOVE_RECURSE ${work})
file(MAKE_DIRECTORY ${work})
