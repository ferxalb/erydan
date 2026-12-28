# Erydan handoff

## Current state

The first public version is **v0.0.1**, with [EryIR 14](docs/internals/ir.md). Public release notes live in [CHANGELOG.md](CHANGELOG.md). The [architecture](docs/architecture.md), [security model](docs/security-model.md) and [CLI reference](docs/cli.md) describe the implementation and its contracts.

## Verification

Run the host-relevant local profile during development. The [CI qualification matrix](DEVELOPMENT.md#profiles) covers Release and ASan/UBSan builds. Exhaustive differential campaigns and planted defects run in CI. See the [target reference](docs/internals/targets.md) for the distinction between cross emission and execution.

## Release work

- Release archives embed the maintainer’s minisign public key from `tooling/release.pub`. `release-package.yml` now automates validation (`prepare`), multi-target packaging (`package`), minisign signing plus `SHA256SUMS` and `RELEASE_NOTES.md` generation (`sign`, via `tooling/release_notes.cmake`), and isolated draft-then-publish GitHub Release creation (`publish`, outside the `release` environment with no signing secrets).
- The GitHub environment `release` (allowing `main` and tags `v[0-9]*.[0-9]*.[0-9]*`) is not yet configured on GitHub. `ERYDAN_MINISIGN_KEY` currently exists as a repository secret rather than inside the `release` environment, and `ERYDAN_MINISIGN_PASSWORD` is not yet set. No release or tag has been published yet.
- The latest `C17` workflow run on `main` (`da9da72`) failed on Ubuntu (`serve_conc`, `stream_web`) and had a cancelled `macos-15` Release job. Resolve and qualify the exact release commit before running the [release procedure](DEVELOPMENT.md#publishing-a-release).
