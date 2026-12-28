# Erydan handoff

## Current state

The first public version is **v0.0.1**, with [EryIR 14](docs/internals/ir.md). Public release notes live in [CHANGELOG.md](CHANGELOG.md). The [architecture](docs/architecture.md), [security model](docs/security-model.md) and [CLI reference](docs/cli.md) describe the implementation and its contracts.

## Native performance

- `bytes` and `stencil` are the kernels where C is clearly ahead. In `bytes` it is the branches of the loop and where the code lies: the same instructions differ by a quarter between placements. Aligning functions needs a change of the object format and of the witness.
- Rotations, sums that wrap in 32 bits and branches on flags that are still set are done for x86_64 only. For arm64 the code of a program changes only by the choice of what is spilled, narrow shifts without a check, and stored values.
- A program of about 92,000 lines exceeds the 30 seconds that the C compiler gets, as [documented](docs/internals/backend.md#driver). It is one translation unit. Dividing it is not done.

## Verification

The last changes to native code, to scans and to the cleanup after a failed C build were run on `Ubuntu 24 x86_64` only, in Release and with ASan and UBSan. Open are macOS x86_64 and arm64, Linux arm64, the exhaustive campaigns and the whole list of planted defects. The [measurements](benchmarks/results.md) are of that one host too, and macOS needs its own against its own baseline.

Three planted defects in the library are noticed by no suite, so the campaign of planted defects fails until there are tests for them: the comparison of lengths in `equals_ascii_ci`, the one in `starts_with_ascii_ci` (both compiler/std/text.ery), and the mask of the count in `outcome` (compiler/std/fs.ery).

Run the host-relevant local profile during development. The [CI qualification matrix](DEVELOPMENT.md#profiles) covers Release and ASan/UBSan builds. Exhaustive differential campaigns and planted defects run in CI. See the [target reference](docs/internals/targets.md) for the distinction between cross emission and execution.

## Release work

- Release archives embed the maintainer’s minisign public key from `tooling/release.pub`. `release-package.yml` now automates validation (`prepare`), multi-target packaging (`package`), minisign signing plus `SHA256SUMS` and `RELEASE_NOTES.md` generation (`sign`, via `tooling/release_notes.cmake`), and isolated draft-then-publish GitHub Release creation (`publish`, outside the `release` environment with no signing secrets).
- The GitHub environment `release` now exists with custom deployment policies allowing `main` and tags `v[0-9]*.[0-9]*.[0-9]*`. `ERYDAN_MINISIGN_KEY` must still be moved from repository secrets into the `release` environment (and removed from repository secrets), and `ERYDAN_MINISIGN_PASSWORD` must be added to the `release` environment. Who may create and move tags `v*` must also be limited by a tag ruleset, or a reviewer required for the environment. The `sign` and `publish` jobs have not run yet, and no release or tag has been published.
- Fixed the stack-use-after-return in synthesized `Opt<T>`/`List<T>` names (`compiler/frontend/types.c`, `format` and `json_models` under ASan) and Linux `std::netx` backend selection in `tests/differential/serve_conc.c` and `tests/differential/stream_web.c`. Qualify the exact release commit in CI before running the [release procedure](DEVELOPMENT.md#publishing-a-release).
