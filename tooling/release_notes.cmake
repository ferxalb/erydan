# Validates signed release artifacts, writes consolidated SHA256SUMS, and
# generates RELEASE_NOTES.md from the release index, manifests, and CHANGELOG.md.
#
# Usage:
#   cmake -Ddir=dist -Dversion=X.Y.Z -Dcommit=SHA \
#     [-Dchangelog=CHANGELOG.md] [-Dpub=tooling/release.pub] \
#     [-Dir_doc=docs/internals/ir.md] [-Dout=dist/RELEASE_NOTES.md] \
#     [-Dwrite_sums=ON] [-Dci_run_url=...] [-Dcompare_url=...] \
#     [-Drelease_url=...] -P tooling/release_notes.cmake
cmake_minimum_required(VERSION 4.5)

if(NOT DEFINED dir OR NOT DEFINED version)
  message(FATAL_ERROR "usage: cmake -Ddir=DIR -Dversion=X.Y.Z [-Dcommit=SHA] -P tooling/release_notes.cmake")
endif()

set(root "${CMAKE_CURRENT_LIST_DIR}/..")
get_filename_component(dir "${dir}" ABSOLUTE)
if(NOT DEFINED changelog)
  set(changelog "${root}/CHANGELOG.md")
endif()
if(NOT DEFINED pub)
  set(pub "${root}/tooling/release.pub")
endif()
if(NOT DEFINED ir_doc)
  set(ir_doc "${root}/docs/internals/ir.md")
endif()
if(NOT DEFINED out)
  set(out "${dir}/RELEASE_NOTES.md")
endif()
if(NOT DEFINED write_sums)
  set(write_sums ON)
endif()
if(NOT DEFINED commit)
  set(commit "")
endif()

# Match driver/release.c version syntax: three decimal numbers < 100000, no leading zeros.
if(NOT version MATCHES "^(0|[1-9][0-9]*)[.](0|[1-9][0-9]*)[.](0|[1-9][0-9]*)$")
  message(FATAL_ERROR "invalid release version: ${version}")
endif()
if(NOT CMAKE_MATCH_1 LESS 100000 OR NOT CMAKE_MATCH_2 LESS 100000 OR NOT CMAKE_MATCH_3 LESS 100000)
  message(FATAL_ERROR "invalid release version (component >= 100000): ${version}")
endif()
if(NOT commit STREQUAL "")
  string(LENGTH "${commit}" commit_len)
  if(NOT commit MATCHES "^[0-9a-f]+$" OR commit_len LESS 7 OR commit_len GREATER 40)
    message(FATAL_ERROR "invalid commit SHA: ${commit}")
  endif()
endif()

function(format_bytes count out_var)
  if(count LESS 1024)
    set(${out_var} "${count} B" PARENT_SCOPE)
  elseif(count LESS 1048576)
    math(EXPR whole "${count} / 1024")
    math(EXPR rem "(${count} % 1024) * 10 / 1024")
    set(${out_var} "${whole}.${rem} KiB (${count} bytes)" PARENT_SCOPE)
  else()
    math(EXPR whole "${count} / 1048576")
    math(EXPR rem "(${count} % 1048576) * 100 / 1048576")
    if(rem LESS 10)
      set(rem "0${rem}")
    endif()
    set(${out_var} "${whole}.${rem} MiB (${count} bytes)" PARENT_SCOPE)
  endif()
endfunction()

# Read and validate erydan-release.txt.
set(index_name "erydan-release.txt")
set(index_path "${dir}/${index_name}")
if(NOT EXISTS "${index_path}")
  message(FATAL_ERROR "missing ${index_name} in ${dir}")
endif()
if(NOT EXISTS "${index_path}.minisig")
  message(FATAL_ERROR "missing ${index_name}.minisig in ${dir}")
endif()
file(STRINGS "${index_path}" index_lines)
list(LENGTH index_lines index_len)
if(index_len LESS 4)
  message(FATAL_ERROR "${index_name} is incomplete")
endif()
list(GET index_lines 0 line0)
list(GET index_lines 1 line1)
list(GET index_lines 2 line2)
if(NOT line0 STREQUAL "erydan-release 1")
  message(FATAL_ERROR "unexpected release index header: ${line0}")
endif()
if(NOT line1 STREQUAL "version ${version}")
  message(FATAL_ERROR "${index_name} declares '${line1}', expected 'version ${version}'")
endif()
if(NOT line2 MATCHES "^released ([0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9])$")
  message(FATAL_ERROR "invalid released date line: ${line2}")
endif()
set(released_date "${CMAKE_MATCH_1}")

# Extract signing key IDs from tooling/release.pub.
set(key_ids "")
if(NOT EXISTS "${pub}")
  message(FATAL_ERROR "missing public key file: ${pub}")
endif()
file(STRINGS "${pub}" pub_lines)
foreach(line IN LISTS pub_lines)
  if(line MATCHES "minisign public key ([0-9A-Fa-f]+)")
    string(LENGTH "${CMAKE_MATCH_1}" key_id_len)
    if(key_id_len EQUAL 16)
      list(APPEND key_ids "`${CMAKE_MATCH_1}`")
    endif()
  endif()
endforeach()
if(key_ids)
  list(JOIN key_ids ", " key_ids_text)
else()
  set(key_ids_text "see `tooling/release.pub`")
endif()

# Extract EryIR version from docs/internals/ir.md.
set(eryir_label "unknown")
if(EXISTS "${ir_doc}")
  file(STRINGS "${ir_doc}" ir_head LIMIT_COUNT 1)
  if(ir_head MATCHES "^# (EryIR [0-9]+)$")
    set(eryir_label "${CMAKE_MATCH_1}")
  endif()
endif()

# Extract the exact ## vVERSION section from CHANGELOG.md (anchored at line start).
if(NOT EXISTS "${changelog}")
  message(FATAL_ERROR "missing changelog: ${changelog}")
endif()
file(READ "${changelog}" changelog_raw)
string(REPLACE "\r\n" "\n" changelog_raw "${changelog_raw}")
set(changelog_padded "\n${changelog_raw}")
set(needle "\n## v${version}\n")
string(FIND "${changelog_padded}" "${needle}" start_pos)
if(start_pos EQUAL -1)
  message(FATAL_ERROR "CHANGELOG.md has no section for '## v${version}'")
endif()
string(LENGTH "${needle}" needle_len)
math(EXPR body_start "${start_pos} + ${needle_len}")
string(SUBSTRING "${changelog_padded}" "${body_start}" -1 rest)
# The next heading can follow at once, which leaves this section empty.
string(PREPEND rest "\n")
string(FIND "${rest}" "\n## " next_pos)
if(next_pos EQUAL -1)
  set(notes_body "${rest}")
else()
  string(SUBSTRING "${rest}" 0 "${next_pos}" notes_body)
endif()
string(STRIP "${notes_body}" notes_body)
if(notes_body STREQUAL "")
  message(FATAL_ERROR "CHANGELOG.md section '## v${version}' is empty")
endif()

# Collect archive entries, validate sidecars, and prepare Markdown tables.
set(download_rows "")
set(req_rows "")
set(sum_files "${index_name}" "${index_name}.minisig")
set(abi_version "")
set(archive_count 0)
set(target_list "")

math(EXPR last_idx "${index_len} - 1")
foreach(i RANGE 3 "${last_idx}")
  list(GET index_lines "${i}" entry)
  if(NOT entry MATCHES "^archive ([a-z0-9_-]+) ([0-9]+) ([0-9a-f]+)$")
    message(FATAL_ERROR "malformed archive line in ${index_name}: ${entry}")
  endif()
  set(target "${CMAKE_MATCH_1}")
  set(stated_bytes "${CMAKE_MATCH_2}")
  set(stated_sha "${CMAKE_MATCH_3}")
  string(LENGTH "${stated_sha}" stated_sha_len)
  if(NOT stated_sha_len EQUAL 64)
    message(FATAL_ERROR "invalid sha256 length in ${index_name}: ${entry}")
  endif()
  set(archive_name "erydan-${version}-${target}.tar.gz")
  set(manifest_name "erydan-${version}-${target}.manifest.json")

  foreach(required "${archive_name}" "${archive_name}.sha256" "${archive_name}.minisig" "${manifest_name}")
    if(NOT EXISTS "${dir}/${required}")
      message(FATAL_ERROR "missing release file: ${required}")
    endif()
  endforeach()

  file(SIZE "${dir}/${archive_name}" actual_bytes)
  file(SHA256 "${dir}/${archive_name}" actual_sha)
  if(NOT actual_bytes EQUAL stated_bytes)
    message(FATAL_ERROR "size mismatch for ${archive_name}: ${actual_bytes} != ${stated_bytes}")
  endif()
  if(NOT actual_sha STREQUAL stated_sha)
    message(FATAL_ERROR "sha256 mismatch for ${archive_name}")
  endif()
  file(READ "${dir}/${archive_name}.sha256" sidecar_sha)
  if(NOT sidecar_sha STREQUAL "${actual_sha}  ${archive_name}\n")
    message(FATAL_ERROR "${archive_name}.sha256 does not match archive digest")
  endif()

  file(READ "${dir}/${manifest_name}" manifest_json)
  string(JSON m_kind GET "${manifest_json}" kind)
  string(JSON m_ver GET "${manifest_json}" version)
  string(JSON m_target GET "${manifest_json}" target)
  string(JSON m_abi GET "${manifest_json}" abi_version)
  string(JSON m_req_len LENGTH "${manifest_json}" requires_system_tools)
  set(m_req_text "")
  if(m_req_len GREATER 0)
    math(EXPR m_req_last "${m_req_len} - 1")
    foreach(r_idx RANGE 0 "${m_req_last}")
      string(JSON r_item GET "${manifest_json}" requires_system_tools "${r_idx}")
      if(NOT r_idx EQUAL 0)
        string(APPEND m_req_text ", ")
      endif()
      string(APPEND m_req_text "${r_item}")
    endforeach()
  else()
    set(m_req_text "None")
  endif()
  if(NOT m_kind STREQUAL "release-manifest" OR NOT m_ver STREQUAL version OR NOT m_target STREQUAL target)
    message(FATAL_ERROR "manifest metadata mismatch in ${manifest_name}")
  endif()
  if(abi_version STREQUAL "")
    set(abi_version "${m_abi}")
  elseif(NOT abi_version STREQUAL m_abi)
    message(FATAL_ERROR "inconsistent manifest abi_version in ${manifest_name}")
  endif()

  format_bytes("${actual_bytes}" size_human)
  string(APPEND download_rows
    "| `${target}` | `${archive_name}` | ${size_human} | `${actual_sha}` | `.minisig`, `.sha256`, `.manifest.json` |\n")
  string(APPEND req_rows
    "| `${target}` | ${m_req_text} |\n")
  list(APPEND sum_files "${archive_name}" "${archive_name}.minisig" "${archive_name}.sha256" "${manifest_name}")
  list(APPEND target_list "`${target}`")
  math(EXPR archive_count "${archive_count} + 1")
endforeach()

if(archive_count EQUAL 0)
  message(FATAL_ERROR "${index_name} lists no archives")
endif()

if(EXISTS "${dir}/get.sh")
  if(NOT EXISTS "${dir}/get.sh.minisig")
    message(FATAL_ERROR "missing get.sh.minisig in ${dir}")
  endif()
  list(APPEND sum_files "get.sh" "get.sh.minisig")
endif()

# Write consolidated SHA256SUMS deterministically.
if(write_sums)
  list(SORT sum_files)
  set(sums_content "")
  foreach(rel IN LISTS sum_files)
    file(SHA256 "${dir}/${rel}" d)
    string(APPEND sums_content "${d}  ${rel}\n")
  endforeach()
  file(WRITE "${dir}/SHA256SUMS" "${sums_content}")
  message(STATUS "wrote ${dir}/SHA256SUMS (${archive_count} targets)")
endif()

list(JOIN target_list ", " targets_text)
string(CONCAT meta_table
  "| Version | `${version}` |\n"
  "| Tag | `v${version}` |\n"
  "| Released (UTC) | `${released_date}` |\n"
  "| EryIR | ${eryir_label} |\n"
  "| Release manifest ABI | `${abi_version}` |\n"
  "| Targets | ${archive_count} (${targets_text}) |\n"
  "| Minisign key ID(s) | ${key_ids_text} |\n")
if(NOT commit STREQUAL "")
  string(APPEND meta_table "| Commit | `${commit}` |\n")
endif()
if(DEFINED ci_run_url AND NOT ci_run_url STREQUAL "")
  string(APPEND meta_table "| Qualification run | [C17 CI](${ci_run_url}) |\n")
endif()
if(DEFINED compare_url AND NOT compare_url STREQUAL "")
  string(APPEND meta_table "| Full diff | [Compare changes](${compare_url}) |\n")
endif()

set(verify_note "")
if(DEFINED release_url AND NOT release_url STREQUAL "")
  set(verify_note "\nRelease page: ${release_url}\n")
endif()

string(CONCAT md
  "# Erydan v${version}\n\n"
  "| Field | Value |\n"
  "| --- | --- |\n"
  "${meta_table}\n"
  "## Highlights\n\n"
  "${notes_body}\n\n"
  "## Downloads\n\n"
  "| Target | Archive | Size | SHA-256 | Sidecars |\n"
  "| --- | --- | --- | --- | --- |\n"
  "${download_rows}\n"
  "Each release also includes `erydan-release.txt`, `erydan-release.txt.minisig`, and a consolidated `SHA256SUMS` covering all release assets.\n\n"
  "## Host requirements\n\n"
  "| Target | Required system tools |\n"
  "| --- | --- |\n"
  "${req_rows}\n"
  "## Verify before installing\n\n"
  "Check consolidated SHA-256 digests:\n\n"
  "```sh\n"
  "sha256sum -c SHA256SUMS\n"
  "# macOS:\n"
  "shasum -a 256 -c SHA256SUMS\n"
  "```\n\n"
  "Verify minisign signatures against the repository public key (`tooling/release.pub`, key ID(s): ${key_ids_text}):\n\n"
  "```sh\n"
  "minisign -V -p release.pub -m erydan-release.txt\n"
  "minisign -V -p release.pub -m erydan-${version}-TARGET.tar.gz\n"
  "```\n\n"
  "> macOS archives are not notarized by Apple. Downloads fetched with a browser receive the quarantine attribute; after verifying the signature, remove it before extracting with `xattr -d com.apple.quarantine erydan-${version}-TARGET.tar.gz`.\n\n"
  "## Install and update\n\n"
  "Quick install on macOS or Linux (verifies `minisign` when installed, and always checks size and SHA-256 against `erydan-release.txt`):\n\n"
  "```sh\n"
  "curl -fsSL https://github.com/ferxalb/erydan/releases/latest/download/get.sh | sh\n"
  "```\n\n"
  "First install manually from an extracted archive:\n\n"
  "```sh\n"
  "tar -xzf erydan-${version}-TARGET.tar.gz\n"
  "cd erydan-${version}-TARGET\n"
  "sh install.sh --verify-only\n"
  "sh install.sh\n"
  "```\n\n"
  "Existing installations installed with `install.sh` can update directly:\n\n"
  "```sh\n"
  "ery update --check\n"
  "ery update\n"
  "```\n\n"
  "Offline verification and installation from a downloaded directory:\n\n"
  "```sh\n"
  "ery update --check --from ./dist\n"
  "ery update --from ./dist\n"
  "```\n\n"
  "> **Experimental:** Erydan is experimental. Do not use it in production. Review `docs/security-model.md` before running untrusted code."
  "${verify_note}\n")

file(WRITE "${out}" "${md}")
message(STATUS "wrote ${out}")
