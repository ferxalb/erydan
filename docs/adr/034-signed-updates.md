# ADR 034 · Accepted

An installed compiler can replace itself with a release that is signed in the format of minisign. `ery update` is described in [Installing](../installation.md#updates), the signed file in [Release index](../internals/artifact-format.md#release-index).

## Context

Releases are unsigned archives with checksums beside them. Whoever can exchange an archive can exchange its checksum. Signatures of a platform vendor need an account with that vendor, cover one platform and say nothing about which release is the newest.

## Decision

* **One key of the project, one signed file.** The signature is over an index that names the version, the date, and the size and SHA-256 of the archive for each target. Everything else follows from it, so nothing that is fetched is used before it was compared with something signed.
* **The keys are part of the compiler.** tooling/release.pub is compiled in. No option, variable or file of the host adds one. Several keys can be there, which is how one follows another.
* **A hosted job signs, a separate job publishes.** The maintainer wants no step by hand for a signature or upload. The secret key and its password are secrets of the environment `release`, which only `main` and release tags `v[0-9]*.[0-9]*.[0-9]*` (pointing to commits on `main`) can use; the signing job holds `contents: read` and runs nothing that was built while the key is there. A separate `publish` job runs outside that environment with no signing secrets, re-verifies `SHA256SUMS` and every signature against `tooling/release.pub`, and promotes a draft release to latest only after every asset is uploaded. The workflow checks that a tag points to `main`, but from the tagged commit, so who may push release tags has to be limited in the hosting. So whoever controls the hosting, the repository, `main` or the release tags can sign and publish a release.
* **The check is in the driver.** It has SHA-512, BLAKE2b and the Ed25519 check by their standards and needs no library or tool. It cannot sign.
* **The transport is not trusted.** The `curl` of the system fetches, by https alone. The driver bounds what it reads by itself. The same files can come from a directory.
* **Only on request.** No other command fetches anything or says that there is a newer release.
* **Forward unless asked.** An older release needs its version and `--allow-downgrade`, so an old index that is served again installs nothing.
* **install.sh is the one installer.** `ery update` runs the one of the new release after its compiler has answered on this host. The compiler is replaced last and by one rename.

## Consequences

* A build without tooling/release.pub, one that was not installed by install.sh, and one that another user owns do not update.
* A lost key ends updates for the compilers that know no other. A stolen one, or a hosting account that was taken over, signs for them until they are replaced by hand. No revocation reaches an installed compiler.
* Whoever controls the network can hide that there is a newer release. The date of the index is shown for that reason.
* macOS refuses a program that a browser fetched and nobody notarized. `curl` leaves no such mark, so updates are not affected and a first install is when a browser is used.
