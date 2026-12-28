# Erydan handoff

## Current state

The first public version is **v0.0.1**, with [EryIR 14](docs/internals/ir.md). Public release notes live in [CHANGELOG.md](CHANGELOG.md). The [architecture](docs/architecture.md), [security model](docs/security-model.md) and [CLI reference](docs/cli.md) describe the implementation and its contracts.

## Verification

Run the host-relevant local profile during development. The [CI qualification matrix](DEVELOPMENT.md#profiles) covers Release and ASan/UBSan builds. Exhaustive differential campaigns and planted defects run in CI. See the [target reference](docs/internals/targets.md) for the distinction between cross emission and execution.

## Release work

- Release archives embed the maintainer’s minisign public key from `tooling/release.pub`. `release-package.yml` now automates validation (`prepare`), multi-target packaging (`package`), minisign signing plus `SHA256SUMS` and `RELEASE_NOTES.md` generation (`sign`, via `tooling/release_notes.cmake`), and isolated draft-then-publish GitHub Release creation (`publish`, outside the `release` environment with no signing secrets).
- The GitHub environment `release` now exists with custom deployment policies allowing `main` and tags `v[0-9]*.[0-9]*.[0-9]*`. `ERYDAN_MINISIGN_KEY` must still be moved from repository secrets into the `release` environment (and removed from repository secrets), and `ERYDAN_MINISIGN_PASSWORD` must be added to the `release` environment. Who may create and move tags `v*` must also be limited by a tag ruleset, or a reviewer required for the environment. The `sign` and `publish` jobs have not run yet, and no release or tag has been published.
- Fixed the stack-use-after-return in synthesized `Opt<T>`/`List<T>` names (`compiler/frontend/types.c`, `format` and `json_models` under ASan) and Linux `std::netx` backend selection in `tests/differential/serve_conc.c` and `tests/differential/stream_web.c`. Qualify the exact release commit in CI before running the [release procedure](DEVELOPMENT.md#publishing-a-release).
