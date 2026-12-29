# Erydan handoff

## Current state

The first public version is **v0.0.1**, with [EryIR 14](docs/internals/ir.md). Public release notes live in [CHANGELOG.md](CHANGELOG.md). The [architecture](docs/architecture.md), [security model](docs/security-model.md) and [CLI reference](docs/cli.md) describe the implementation and its contracts.

## Native performance

- `bytes` and `stencil` are the kernels where C is clearly ahead. In `bytes` it is the branches of the loop and where the code lies: the same instructions differ by a quarter between placements. Aligning functions needs a change of the object format and of the witness.
- Rotations, sums that wrap in 32 bits and branches on flags that are still set are done for x86_64 only. For arm64 the code of a program changes only by the choice of what is spilled, narrow shifts without a check, and stored values.
- A program of about 92,000 lines exceeds the 30 seconds that the C compiler gets, as [documented](docs/internals/backend.md#driver). It is one translation unit. Dividing it is not done.

- `&&` and `||` whose right side cannot trap are computed without a branch outside of conditions, words and pairs of bytes have operations of their own, and SHA-256 reads and hashes many blocks at once. The [measurements](benchmarks/results.md) name the aims that were not reached: SHA-256 in 400 ms, a search for each line in 48 ms and words by a loop over bytes in 200 ms, each for 100 MB.
- The allocator still gives a value one place for its life. The loops of these programs spill nothing, so splitting has no measurement in its favour. A version of SHA-256 that kept its state in variables across a whole block spilled and was a quarter slower. Writing it with copies in the loop settled that, and it is the case to begin with.
- AVX2 is not used, for the reason in the [contract](docs/internals/native.md#read-only-bulk-byte-operations).
- The encoder of x86-64 is the first part of the native backend in Erydan ([ADR 031](docs/adr/031-erydan-in-erydan.md)). In C remain the frontend, the validator, the interpreter, selection, allocation, facts, jumps and links, the fixed sequences, everything for arm64, the object files, the witness and the C backend.

## Verification

The operations for words and pairs on arm64 have run only in the emulator of the tests. The changes to the frontend, the validator, the witness and the native backend since the last merge have no run on Linux or arm64, with sanitizers, or of the checks that tooling/affected.cmake names. The new planted defects were each noticed on `macOS 26 x86_64`.

Validation is [local first](DEVELOPMENT.md#validation). A pull request runs one job, a change to a critical part also runs what tooling/affected.cmake selects, and a release is qualified by one run of ci.yml on its final commit. The final commit of v0.0.1 has no such run yet.

The last changes to native code, to scans and to the cleanup after a failed C build were merged without a complete run of the defects, the campaigns and the sanitizers on macOS arm64 and Linux arm64. `gh workflow run exhaustive.yml --ref main -f check=NAME` closes that for `defects`, `defects-macos`, `campaigns`, `sanitizers-macos` and `sanitizers-linux-arm64`. On Linux arm64 the sanitizer build is made by Clang, so nothing runs what GCC makes there with sanitizers. The [measurements](benchmarks/results.md) are of one host with `Ubuntu 24 x86_64`. macOS needs its own against its own baseline.

Every planted defect that a run on main had left unnoticed has a test now. Those in files of the macOS linker are decided only by the campaign on macOS, as other hosts have files of another linker.

tests/conformance/driver.c failed once on `macOS 15 x86_64` with sanitizers, in a build that has to succeed, and passed there on the next commit. The cause is not known. Its tools have one second, so a slow start would do it. It now prints which build it was and how long it took.

A maintainer approved that [benchmarks/results.md](benchmarks/results.md) stays above 1,000 lines, undivided, for v0.0.1.

A failure that only macOS shows appears in the checks by change or in the qualification of the release, not in the job of a pull request. See the [target reference](docs/internals/targets.md) for the distinction between cross emission and execution.

## Release work

- Release archives embed the maintainer’s minisign public key from `tooling/release.pub`. `release-package.yml` now automates validation (`prepare`), multi-target packaging (`package`), minisign signing plus `SHA256SUMS` and `RELEASE_NOTES.md` generation (`sign`, via `tooling/release_notes.cmake`), and isolated draft-then-publish GitHub Release creation (`publish`, outside the `release` environment with no signing secrets).
- The GitHub environment `release` now exists with custom deployment policies allowing `main` and tags `v[0-9]*.[0-9]*.[0-9]*`. `ERYDAN_MINISIGN_KEY` must still be moved from repository secrets into the `release` environment (and removed from repository secrets), and `ERYDAN_MINISIGN_PASSWORD` must be added to the `release` environment. Who may create and move tags `v*` must also be limited by a tag ruleset, or a reviewer required for the environment. The `sign` and `publish` jobs have not run yet, and no release or tag has been published.
- Fixed the stack-use-after-return in synthesized `Opt<T>`/`List<T>` names (`compiler/frontend/types.c`, `format` and `json_models` under ASan) and Linux `std::netx` backend selection in `tests/differential/serve_conc.c` and `tests/differential/stream_web.c`. Qualify the exact release commit in CI before running the [release procedure](DEVELOPMENT.md#publishing-a-release).
