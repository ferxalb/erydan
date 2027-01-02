# Installing Erydan

Release archives are relocatable and contain:

- `bin/erydan` and the `bin/ery` symlink
- `lib/erydan/libery_netx.a`, and on Linux x86_64 `lib/erydan/libery_netx_linux.a`
- `share/erydan/LICENSE`, `README.md`, selected `docs/`, `examples/`, and `editors/vscode/`
- `manifest.json`, `SHA256SUMS`, and `install.sh`

Users of packaged Erydan do not need CMake for ordinary projects.

## Quick install

On macOS or Linux (`x86_64-macos`, `aarch64-macos` or `x86_64-linux`):

```sh
curl -fsSL https://raw.githubusercontent.com/ferxalb/erydan/main/tooling/get.sh | sh
```

The archives of v0.0.1 for macOS need macOS 15. Later ones are built on macOS 26 and need it.

To inspect the script before running it, download it first:

```sh
curl -fsSLO https://raw.githubusercontent.com/ferxalb/erydan/main/tooling/get.sh
sh get.sh
```

`get.sh` reports the selected target, download and verification stages, and the install destination. It shows a download bar for the archive on an interactive terminal. Captured logs get plain stage messages. After installation, it shows how to select this copy if either command resolves elsewhere or is missing from the installer’s `PATH`, then gives commands to check the version and run a starter project.

The bootstrap downloads `erydan-release.txt` over HTTPS into a private temporary directory. If `minisign` is installed, it fetches the signature for the version named by that index and checks it against the embedded public key from `tooling/release.pub`. Otherwise, it warns that it is relying on the index fetched over HTTPS. Pass `--require-minisign` to require the signature check. It fetches the archive by version, checks the exact size, SHA-256 and archive entry paths, and runs the archive's `install.sh` (keeping `share/erydan/.installed-manifest` for rollback, uninstall and `ery update`).

Pass options via `sh -s --`:

```sh
curl -fsSL https://raw.githubusercontent.com/ferxalb/erydan/main/tooling/get.sh | sh -s -- --prefix "/opt/Erydan Preview"
```

| Option | Does |
| --- | --- |
| `--prefix DIR` | install under `DIR` (default: `$HOME/.local`) |
| `--version V` | install release `V` (`X.Y.Z` or `vX.Y.Z`; default: latest) |
| `--target T` | override detected target (`x86_64-macos`, `aarch64-macos`, `x86_64-linux`) |
| `--from DIR` | read the index and archive from `DIR`, plus the signature when `minisign` is installed |
| `--require-minisign` | fail if `minisign` is not installed |
| `--verify-only` | verify the release without installing |

Releases published after `v0.0.1` also attach `get.sh` and `get.sh.minisig` directly (`https://github.com/ferxalb/erydan/releases/latest/download/get.sh`). `get.sh` never edits shell profiles; add `PREFIX/bin` to your `PATH` manually if prompted.

## Install with `install.sh`

Verify an extracted archive before installing:

```sh
sh install.sh --verify-only
```

Install for the current user (`$HOME/.local` by default):

```sh
sh install.sh
```

Install to a custom prefix (spaces are supported):

```sh
sh install.sh --prefix "/opt/Erydan Preview"
```

Add `PREFIX/bin` to your shell `PATH` manually if needed. `install.sh` never edits shell profiles, runs telemetry, downloads anything, or overwrites unrelated files.

## Updates

```sh
ery update --check    # is there a newer release?
ery update            # install it
```

| Command | Does |
| --- | --- |
| `ery update` | installs the newest release in the place of this one |
| `ery update --check` | says which release that is and changes nothing |
| `ery update --version V` | installs that release. The version that is installed already is installed again, which repairs it |
| `ery update --version V --allow-downgrade` | the same for an older one |
| `ery update --from DIR` | takes the files from a directory instead of the network, with any of the above |
| `--json` | gives one [record](cli.md#json) instead of lines, or a diagnostic |

`ery update` runs only when it is given. No other command looks for a release. It uses the `curl` of the system at `/usr/bin/curl`, over https and without its configuration files or the proxy of the environment. Where that does not get through, fetch `erydan-release.txt`, `erydan-release.txt.minisig` and the archive for the host by another way and name their directory with `--from`. They are checked in the same way.

What happens, in this order:

1. The index of the release and its [minisign](internals/artifact-format.md#release-index) signature are fetched. A key that is part of the installed compiler has to have signed it. `ery doctor` names those keys.
2. The archive for this host is fetched and has to have the size and the SHA-256 that were signed.
3. It is unpacked in a private directory in the prefix, and the new compiler has to start on this host and say its version.
4. Its `install.sh` replaces the files, the compiler last.

Until step 4 nothing of the installation has changed, and an interruption with Ctrl-C ends the command. During steps 3 and 4 it is ignored. The status is 0 if there was nothing to do, a newer release was found or it was installed, 1 if not and 2 for a wrong command line.

| | |
| --- | --- |
| E024 | this compiler cannot replace itself: it was built without a key, was not installed by `install.sh`, belongs to another user, or another update is running |
| E025 | the release cannot be fetched, or does not exist |
| E026 | the release is not signed by a key of this compiler, or is not what was signed |
| E027 | the release has nothing for this host, or is older and `--allow-downgrade` is missing |
| E028 | the release does not run here or could not be installed. What had been replaced was put back |

**When a key is replaced**, the last release that the old key signs has a compiler that knows both. Who skipped it installs that one first with `--version`.

## The first install

When installing manually without `get.sh`, each archive has a signature of its own, `ARCHIVE.minisig`, and the public key is in tooling/release.pub of the repository:

```sh
minisign -V -p release.pub -m erydan-VERSION-TARGET.tar.gz
```

Releases for macOS are not notarized by Apple. A browser marks what it fetches, and macOS refuses to run a program with that mark. `curl` sets none. Remove it from an archive that you have verified, before you unpack it, with `xattr -d com.apple.quarantine ARCHIVE`.

## What install.sh does

`install.sh` verifies every regular file against `SHA256SUMS`, stages the release beside the destination, records ownership in `share/erydan/.installed-manifest` and replaces each file by a rename, the compiler last. Files of the older release that the new one does not have are removed. A file that no Erydan manifest names is never replaced, and stops the installer before anything changes.

After a failure, or an interruption by a signal, everything is put back. An installer that was killed cannot do that. The compiler in the prefix still runs then, and installing again completes it. Directories `.erydan-stage-*` and `.erydan-backup-*` that it left can be removed.

## Uninstall

Remove an installed copy cleanly:

```sh
sh install.sh --uninstall --prefix "/opt/Erydan Preview"
```

## Build from source

On macOS and on Linux on x86-64, see [building without CMake](../DEVELOPMENT.md#building-without-cmake)
for the C17 bootstrap and subsequent incremental builds with `ery-build`.

With CMake 4.5+ and a C17 compiler:

```sh
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release
cmake --build build-release --parallel 2
cmake --install build-release --prefix /path/to/prefix
```

The runtimes go to `lib/erydan`, or with `-DCMAKE_INSTALL_LIBDIR=lib64` at the first command to `lib64/erydan`. The compiler looks for them there from its own place, so the tree can be moved whole. Release archives always have `lib`.

The default source build produces the compiler and its runtime. See [development](../DEVELOPMENT.md#profiles) for test and benchmark builds. The precompiled archive contains the compiler and runtime, so installing it skips the C17 and CMake bootstrap. The destination tools below still apply.

If you only need to rebuild the compiler in an existing Release tree, use
`cmake --build build-release --target erydan --parallel 1`. This builds the
compiler and its dependencies with one job, even in a tree configured for tests.

A compiler that was built and not installed by `install.sh` does not update itself. Package a relocatable release archive from a built tree, whose version is that of its compiler:

```sh
cmake -Dbuild=build-release -Dout=dist -Dtarget=x86_64-macos -P tooling/package.cmake
```

[DEVELOPMENT.md](../DEVELOPMENT.md#publishing-a-release) says how releases are signed.

## Destination system tools

| Target | Required on destination machine |
| --- | --- |
| `x86_64-macos` | Apple developer tools (`xcrun`, `ld`, macOS SDK) resolved at runtime; C compiler only for `--backend c` |
| `aarch64-macos` | Apple developer tools (`xcrun`, `ld`, macOS SDK) resolved at runtime; C compiler only for `--backend c` |
| `x86_64-linux` | System linker (`ld`) for native builds; C17 compiler (and optional OpenSSL) for `--backend c`, which `std::netx` needs for names of hosts and TLS |
| `wasm32-core` | None |

## Troubleshooting

- `ery doctor` builds a small program with each backend and says which of them work. Its `network runtime` is what programs with `std::netx` need: the archive of the native backend, `libery_netx.a` on macOS and `libery_netx_linux.a` on Linux x86_64, and elsewhere the C compiler. On Linux it says nothing of names of hosts and TLS, which need the C compiler and the OpenSSL that this compiler was configured with.
- On macOS, `xcrun --sdk macosx --show-sdk-path` must succeed to link native binaries.
- On macOS versions before macOS 15, `app.listen_tls` fails closed because in-memory PKCS#12 import (`kSecImportToMemoryOnly`) is unavailable; login keychain persistence is never used.
- For explicit `--backend native`, Erydan never falls back silently to C. Use `--backend c` when a target lacks native support for a feature (such as TLS on `x86_64-linux`).
