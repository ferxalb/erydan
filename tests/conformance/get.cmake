# Tests tooling/get.sh offline with --from DIR, synthetic archives, and stand-ins
# for minisign: signature pass/fail, missing minisign fallback vs --require-minisign,
# strict index parsing, size/SHA-256 checks, unsafe archive rejection, --verify-only,
# custom --prefix with spaces, and key sync with tooling/release.pub.
#   cmake -Droot=DIR -P tests/conformance/get.cmake
cmake_minimum_required(VERSION 4.5)
find_program(sh sh REQUIRED)
get_filename_component(root "${root}" ABSOLUTE)
set(get_sh "${root}/tooling/get.sh")
set(work "${CMAKE_CURRENT_BINARY_DIR}/get-work")
file(REMOVE_RECURSE "${work}")
file(MAKE_DIRECTORY "${work}")

# Syntax check.
execute_process(COMMAND "${sh}" -n "${get_sh}"
  TIMEOUT 20 RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT rc STREQUAL "0")
  message(FATAL_ERROR "sh -n tooling/get.sh failed: ${rc}\n${out}\n${err}")
endif()

# Verify embedded public keys match tooling/release.pub.
file(STRINGS "${root}/tooling/release.pub" pub_keys REGEX "^RW")
file(READ "${get_sh}" get_text)
if(NOT pub_keys)
  message(FATAL_ERROR "no public keys found in tooling/release.pub")
endif()
foreach(k IN LISTS pub_keys)
  string(FIND "${get_text}" "${k}" at)
  if(at EQUAL -1)
    message(FATAL_ERROR "tooling/get.sh does not embed key ${k} from tooling/release.pub")
  endif()
endforeach()
list(GET pub_keys 0 first_key)

# Build a minimal PATH directory that contains required POSIX tools but no minisign.
set(no_ms "${work}/no-minisign")
file(MAKE_DIRECTORY "${no_ms}")
# GNU tar runs gzip as a program of its own, so it has to be there.
foreach(tool sh uname tr wc tail cat mktemp chmod rm cp mkdir tar gzip mv ln dirname rmdir sync grep)
  find_program(found_${tool} "${tool}" PATHS /bin /usr/bin NO_DEFAULT_PATH)
  if(NOT found_${tool})
    find_program(found_${tool} "${tool}")
  endif()
  if(NOT found_${tool})
    message(FATAL_ERROR "required tool not found: ${tool}")
  endif()
  file(CREATE_LINK "${found_${tool}}" "${no_ms}/${tool}" SYMBOLIC)
endforeach()
find_program(sha_tool NAMES sha256sum shasum PATHS /bin /usr/bin NO_DEFAULT_PATH)
if(NOT sha_tool)
  find_program(sha_tool NAMES sha256sum shasum REQUIRED)
endif()
get_filename_component(sha_name "${sha_tool}" NAME)
file(CREATE_LINK "${sha_tool}" "${no_ms}/${sha_name}" SYMBOLIC)

# Build a PATH directory with a stand-in minisign controlled by ${work}/ms-mode.
set(with_ms "${work}/with-minisign")
file(MAKE_DIRECTORY "${with_ms}")
file(WRITE "${with_ms}/minisign" "#!/bin/sh
mode=\"$(cat '${work}/ms-mode')\"
printf '%s\\n' \"$*\" >> '${work}/ms-log'
[ \"$mode\" = ok ]
")
file(CHMOD "${with_ms}/minisign" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)

# Helper to build a synthetic signed-style release directory in ${work}/rel.
set(ver "1.2.3")
set(tgt "x86_64-linux")
set(top "erydan-${ver}-${tgt}")
set(rel "${work}/rel")
function(make_release)
  file(REMOVE_RECURSE "${rel}" "${work}/stage")
  file(MAKE_DIRECTORY "${rel}" "${work}/stage/${top}/bin" "${work}/stage/${top}/share/erydan")
  file(WRITE "${work}/stage/${top}/bin/erydan" "#!/bin/sh\necho 'erydan ${ver}'\n")
  file(CHMOD "${work}/stage/${top}/bin/erydan" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
  file(WRITE "${work}/stage/${top}/share/erydan/README.md" "hello\n")
  file(COPY_FILE "${root}/tooling/install.sh" "${work}/stage/${top}/install.sh")
  file(CHMOD "${work}/stage/${top}/install.sh" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
  file(SHA256 "${work}/stage/${top}/bin/erydan" bin_sha)
  file(SHA256 "${work}/stage/${top}/share/erydan/README.md" rd_sha)
  file(WRITE "${work}/stage/${top}/SHA256SUMS"
    "${bin_sha}  bin/erydan\n${rd_sha}  share/erydan/README.md\n")
  file(ARCHIVE_CREATE OUTPUT "${rel}/${top}.tar.gz"
    PATHS "${top}" WORKING_DIRECTORY "${work}/stage"
    FORMAT gnutar COMPRESSION GZip)
  file(SIZE "${rel}/${top}.tar.gz" arch_bytes)
  file(SHA256 "${rel}/${top}.tar.gz" arch_sha)
  file(WRITE "${rel}/erydan-release.txt"
    "erydan-release 1\nversion ${ver}\nreleased 2026-12-29\narchive ${tgt} ${arch_bytes} ${arch_sha}\n")
  file(WRITE "${rel}/erydan-release.txt.minisig" "untrusted comment: sig\nsigbytes\n")
  set(arch_bytes "${arch_bytes}" PARENT_SCOPE)
  set(arch_sha "${arch_sha}" PARENT_SCOPE)
endfunction()

function(run_get what path_env want_rc want_text)
  file(REMOVE "${work}/ms-log")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env "PATH=${path_env}"
    "${sh}" "${get_sh}" ${ARGN}
    WORKING_DIRECTORY "${work}" TIMEOUT 30
    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  set(combined "${out}${err}")
  string(FIND "${combined}" "${want_text}" at)
  if(NOT rc STREQUAL want_rc OR (NOT want_text STREQUAL "" AND at EQUAL -1))
    message(FATAL_ERROR "${what}: status ${rc}, wanted ${want_rc}; expected \"${want_text}\" in:\n${combined}")
  endif()
  set(get_output "${combined}" PARENT_SCOPE)
  set(get_errors "${err}" PARENT_SCOPE)
endfunction()

# 1. Help and argument validation.
run_get("help" "${no_ms}" 0 "Usage: get.sh" --help)
run_get("unknown flag" "${no_ms}" 2 "unknown option" --bogus)
run_get("missing prefix" "${no_ms}" 2 "--prefix requires" --prefix)
run_get("bad version" "${no_ms}" 2 "invalid version" --version 01.2.3)
run_get("bad target" "${no_ms}" 2 "unsupported target" --target arm64-linux)
execute_process(COMMAND "${CMAKE_COMMAND}" -E env --unset=HOME "PATH=${no_ms}"
  "${sh}" "${get_sh}" --from "${rel}" --target "${tgt}"
  WORKING_DIRECTORY "${work}" TIMEOUT 20
  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT rc STREQUAL "2")
  message(FATAL_ERROR "unset HOME should exit 2, got ${rc}: ${out}${err}")
endif()

# 2. Happy path with minisign present (valid signature) and prefix with spaces.
make_release()
file(WRITE "${work}/ms-mode" "ok\n")
set(prefix "${work}/My Erydan's Copy")
run_get("minisign ok install" "${with_ms}:${no_ms}" 0 "verified Erydan ${ver} signature with minisign"
  --from "${rel}" --target "${tgt}" --prefix "${prefix}" --version "v${ver}")
if(NOT get_errors MATCHES
    "Reading release metadata.*verified Erydan.*Reading archive.*Verified archive size and SHA-256.*Installing to"
    OR NOT get_output MATCHES "export PATH=.*ery --version.*ery new hello")
  message(FATAL_ERROR "installation should show ordered stages and next steps:\n${get_output}")
endif()
file(READ "${work}/ms-log" ms_log)
string(FIND "${ms_log}" "${first_key}" key_at)
if(key_at EQUAL -1)
  message(FATAL_ERROR "minisign was not invoked with embedded key ${first_key}:\n${ms_log}")
endif()
if(NOT EXISTS "${prefix}/bin/ery" OR NOT EXISTS "${prefix}/share/erydan/.installed-manifest")
  message(FATAL_ERROR "expected installed files and manifest in ${prefix}")
endif()
string(REPLACE "'" [=['\'']=] quoted_prefix "${prefix}")
string(FIND "${get_output}" "export PATH='${quoted_prefix}/bin':\"$PATH\"\n" path_hint)
if(path_hint EQUAL -1)
  message(FATAL_ERROR "the PATH hint did not quote the installation prefix:\n${get_output}")
endif()
execute_process(COMMAND "${prefix}/bin/ery" version
  TIMEOUT 20 RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT rc STREQUAL "0" OR NOT out STREQUAL "erydan ${ver}\n")
  message(FATAL_ERROR "installed binary failed: ${rc} ${out}${err}")
endif()

# An earlier installation can shadow both names even when the prefix is in PATH.
set(shadow "${work}/shadow")
file(MAKE_DIRECTORY "${shadow}")
file(CREATE_LINK "${prefix}/bin/erydan" "${shadow}/ery" SYMBOLIC)
file(CREATE_LINK "${prefix}/bin/erydan" "${shadow}/erydan" SYMBOLIC)
run_get("shadowed prefix" "${shadow}:${prefix}/bin:${with_ms}:${no_ms}"
  0 "export PATH=" --from "${rel}" --target "${tgt}" --prefix "${prefix}")

# 3. Invalid signature fails closed and does not touch a new prefix.
file(WRITE "${work}/ms-mode" "bad\n")
set(bad_prefix "${work}/Bad Sig")
run_get("minisign fail" "${with_ms}:${no_ms}" 1 "signature verification failed"
  --from "${rel}" --target "${tgt}" --prefix "${bad_prefix}")
if(get_output MATCHES "Reading archive|Installing to|ery new hello")
  message(FATAL_ERROR "signature failure showed later installation stages")
endif()
if(EXISTS "${bad_prefix}")
  message(FATAL_ERROR "prefix should not be created after signature failure")
endif()

# 4. --verify-only validates without creating prefix.
file(WRITE "${work}/ms-mode" "ok\n")
set(vo_prefix "${work}/Verify Only")
run_get("verify only" "${with_ms}:${no_ms}" 0 "verified 2 archive files"
  --from "${rel}" --target "${tgt}" --prefix "${vo_prefix}" --verify-only)
if(NOT get_errors MATCHES "Verification complete" OR get_output MATCHES "Installing to|ery new hello")
  message(FATAL_ERROR "verify-only should end after verification")
endif()
if(EXISTS "${vo_prefix}")
  message(FATAL_ERROR "--verify-only should not create prefix")
endif()

# 5. Missing minisign: warns and still installs with SHA-256 verification.
file(RENAME "${rel}/erydan-release.txt.minisig" "${work}/saved.minisig")
set(fb_prefix "${work}/No Minisign")
run_get("no minisign fallback" "${no_ms}" 0 "warning: minisign not found"
  --from "${rel}" --target "${tgt}" --prefix "${fb_prefix}")
if(NOT EXISTS "${fb_prefix}/bin/erydan" OR NOT EXISTS "${fb_prefix}/share/erydan/.installed-manifest")
  message(FATAL_ERROR "expected installed files in ${fb_prefix}")
endif()
file(RENAME "${work}/saved.minisig" "${rel}/erydan-release.txt.minisig")

# 6. --require-minisign fails closed when minisign is absent.
set(req_prefix "${work}/Require Minisign")
run_get("require minisign fails" "${no_ms}" 1 "minisign is required"
  --from "${rel}" --target "${tgt}" --prefix "${req_prefix}" --require-minisign)
if(EXISTS "${req_prefix}")
  message(FATAL_ERROR "prefix should not be created when --require-minisign fails")
endif()

# 7. Tampered archive SHA-256 and wrong size fail closed.
make_release()
set(tamper_prefix "${work}/Tampered")
file(READ "${rel}/erydan-release.txt" good_idx)
string(REPLACE "${arch_sha}" "0000000000000000000000000000000000000000000000000000000000000000" bad_sha_idx "${good_idx}")
file(WRITE "${rel}/erydan-release.txt" "${bad_sha_idx}")
run_get("bad sha256" "${no_ms}" 1 "SHA-256 mismatch"
  --from "${rel}" --target "${tgt}" --prefix "${tamper_prefix}")
math(EXPR wrong_bytes "${arch_bytes} - 1")
string(REPLACE " ${arch_bytes} " " ${wrong_bytes} " bad_sz_idx "${good_idx}")
file(WRITE "${rel}/erydan-release.txt" "${bad_sz_idx}")
run_get("bad size" "${no_ms}" 1 "exceeds maximum allowed size"
  --from "${rel}" --target "${tgt}" --prefix "${tamper_prefix}")
if(EXISTS "${tamper_prefix}")
  message(FATAL_ERROR "prefix should not be created on archive mismatch")
endif()

# 8. Strict release index checks.
make_release()
file(WRITE "${rel}/erydan-release.txt" "erydan-release 2\nversion ${ver}\nreleased 2026-12-29\narchive ${tgt} ${arch_bytes} ${arch_sha}\n")
run_get("bad header" "${no_ms}" 1 "unsupported release index header" --from "${rel}" --target "${tgt}" --verify-only)
file(WRITE "${rel}/erydan-release.txt" "erydan-release 1\nversion ${ver}\nreleased 2026-12-29\narchive ${tgt} ${arch_bytes} ${arch_sha}")
run_get("no trailing newline" "${no_ms}" 1 "missing a trailing newline" --from "${rel}" --target "${tgt}" --verify-only)
file(WRITE "${rel}/erydan-release.txt" "erydan-release 1\r\nversion ${ver}\nreleased 2026-12-29\narchive ${tgt} ${arch_bytes} ${arch_sha}\n")
run_get("cr byte" "${no_ms}" 1 "carriage returns" --from "${rel}" --target "${tgt}" --verify-only)
file(WRITE "${rel}/erydan-release.txt" "erydan-release 1\nversion ${ver}\nreleased 2026-12-29\narchive ${tgt}  ${arch_bytes} ${arch_sha}\n")
run_get("double space" "${no_ms}" 1 "malformed spacing" --from "${rel}" --target "${tgt}" --verify-only)
file(WRITE "${rel}/erydan-release.txt" "erydan-release 1\nversion ${ver}\nreleased 2026-12-29\narchive ${tgt} ${arch_bytes} ${arch_sha}\narchive ${tgt} ${arch_bytes} ${arch_sha}\n")
run_get("duplicate target" "${no_ms}" 1 "duplicate target" --from "${rel}" --target "${tgt}" --verify-only)
file(WRITE "${rel}/erydan-release.txt" "erydan-release 1\nversion ${ver}\nreleased 2026-12-29\narchive x86_64-macos ${arch_bytes} ${arch_sha}\n")
run_get("missing target" "${no_ms}" 1 "no archive for target" --from "${rel}" --target "${tgt}" --verify-only)
file(WRITE "${rel}/erydan-release.txt" "erydan-release 1\nversion ${ver}\nreleased 2026-12-29\narchive ${tgt} ${arch_bytes} ${arch_sha}\n")
run_get("version mismatch" "${no_ms}" 1 "does not match requested" --from "${rel}" --target "${tgt}" --version 1.2.4 --verify-only)
string(REPEAT "a" 4097 huge_idx)
file(WRITE "${rel}/erydan-release.txt" "${huge_idx}")
run_get("oversized index" "${no_ms}" 1 "exceeds maximum allowed size" --from "${rel}" --target "${tgt}" --verify-only)

# 9. Unsafe tar entry outside top-level directory is rejected.
file(REMOVE_RECURSE "${work}/evil")
file(MAKE_DIRECTORY "${work}/evil/other-dir")
file(WRITE "${work}/evil/other-dir/file.txt" "x\n")
file(ARCHIVE_CREATE OUTPUT "${rel}/${top}.tar.gz"
  PATHS "other-dir" WORKING_DIRECTORY "${work}/evil"
  FORMAT gnutar COMPRESSION GZip)
file(SIZE "${rel}/${top}.tar.gz" evil_bytes)
file(SHA256 "${rel}/${top}.tar.gz" evil_sha)
file(WRITE "${rel}/erydan-release.txt"
  "erydan-release 1\nversion ${ver}\nreleased 2026-12-29\narchive ${tgt} ${evil_bytes} ${evil_sha}\n")
run_get("unexpected top dir" "${no_ms}" 1 "unexpected archive entry" --from "${rel}" --target "${tgt}" --verify-only)

file(REMOVE_RECURSE "${work}")
