# Erydan handoff

## Current state

The first public version is **v0.0.1**, with [EryIR 14](docs/internals/ir.md). Public release notes live in [CHANGELOG.md](CHANGELOG.md). The [architecture](docs/architecture.md), [security model](docs/security-model.md) and [CLI reference](docs/cli.md) describe the implementation and its contracts.

## Verification

Run the host-relevant local profile during development. The [CI qualification matrix](DEVELOPMENT.md#profiles) covers Release and ASan/UBSan builds. Exhaustive differential campaigns and planted defects run in CI. See the [target reference](docs/internals/targets.md) for the distinction between cross emission and execution.

## Release work

- Release archives embed the maintainer’s minisign public key from `tooling/release.pub`. release-package.yml signs with the secret key in the environment `release`. That job has not run yet.
- Qualify the exact release commit in CI, then build, sign and publish the archives using the [release procedure](DEVELOPMENT.md#publishing-a-release).
