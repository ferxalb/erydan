# Development

Use CMake 4.5+ and a hosted C17 compiler with exact 16/64-bit unsigned types and at least 32-bit unsigned int. Use the README commands for a single build. Locally on macOS Intel x86_64, run the host-relevant `local` profile (`cmake -Dprofile=local -Djobs=2 -P tooling/gates.cmake`) with an incremental Release build, at most 2 compilation jobs, 1 test suite at a time, and no overlapping builds, tests or benchmarks. These gates come [before every push](#validation). Do not run `full` gates locally there. On other hosts, `cmake -P tooling/gates.cmake` runs the publication check, then builds Release and Debug with ASan + UBSan in separate trees and runs every suite of each. It stops at the first build whose suites fail, after all of them ran. Use fresh directories for qualification. Format C and headers with clang-format (LLVM style). No package installation step in CMake.

## Building without CMake

A C compiler, with the SDK on macOS or `ld` and the headers of the C library on Linux on x86-64, is enough to build `erydan`, `libery_netx.a` and the build engine itself ([ADR 035](docs/adr/035-build-engine.md)). On Linux the engine takes `/usr/bin/cc`, and OpenSSL where the system has its development files:

```sh
sh tooling/bootstrap.sh build-native             # once
build-native/ery-build --out build-native        # afterwards
build-native/ery-build --out build-native --plan # what would run, and runs nothing
```

Run them from the root of the clone, or give `--root`. `--explain` names each action that runs and why: 1 it never ran, 2 its command changed, 3 an input, 4 a product. Goals are `erydan`, `libery_netx.a`, `ery-build` and on Linux `libery_netx_linux.a`, which native programs with `std::netx` need beside the driver. The sources are listed in tooling/sources.txt, which CMake reads too, so a new file is added there once. The warnings, the macros of the driver, the settings of the runtimes and the libraries of each system are in that file too and are stated once; tooling/build/product.txt has only what CMake says in its own terms. The suite `equivalence` fails when the two would compile or link differently. The suites, the gates, installing and releasing still need CMake.

The `local` profile has the engine's suites `plan`, `builder` and `equivalence`, which build nothing of the product. `bootstrap` builds all of it from nothing and is in the full set only. Run it after a change to tooling/bootstrap.sh: `ctest --test-dir build-release -R '^bootstrap$'`.

An output directory holds its own products and nothing else. One that an `ery-build` without the mark in its lock file made is refused; remove it.

## Validation

Validation is local first. CI confirms what a host cannot show by itself and is not where a change is tried out.

| When | What | Where |
| --- | --- | --- |
| before every push | the `local` gates | your computer |
| every push to a pull request | every suite once, with ASan and UBSan, on Linux x86_64 | ci.yml, 1 job |
| last commit of a pull request that touches a critical part | [the checks that it needs](#checks-by-change) | exhaustive.yml, by hand |
| final commit of a release, once | the [qualification](#qualifying-a-release) | ci.yml, by hand, 5 jobs |

A push to `main` starts nothing and nothing runs on a schedule.

1. Run `cmake -Dprofile=local -Djobs=2 -P tooling/gates.cmake`. It has to pass on the files that you push. A change of documents alone needs only `cmake -P tooling/public.cmake`.
2. Run `cmake -P tooling/affected.cmake`. It names what else the change needs.
3. Push once these pass, and not to see what CI says. If a job fails, reproduce it locally where the host allows before the next push.

### Checks by change

tooling/affected.cmake compares the change with `origin/main` and selects from these rules. The job of a pull request prints the same list in its summary.

| Changed | Checks |
| --- | --- |
| a source with planted defects, or a line of the lists in tests/defects*.cmake | `defects`: those of these sources, on Linux x86_64 |
| a source with defects that only macOS shows | `defects-macos`: on arm64 and x86_64 |
| compiler/ir, the C and native backends, the witness, interpreter | `campaigns` |
| compiler/ir, compiler/frontend, compiler/semantic | `mutation` |
| driver, runtime, interpreter | `sanitizers-macos` on arm64 and x86_64 |
| the Mach-O, Darwin and ARM64 parts of the backends, tooling/build | `sanitizers-macos` |

Every job on macOS is on `macOS 26`. `sanitizers-linux-arm64` runs by name only: no change selects it.

```sh
gh workflow run exhaustive.yml --ref BRANCH                      # what the change needs
gh workflow run exhaustive.yml --ref BRANCH -f check=mutation    # one check, whole
gh workflow run exhaustive.yml --ref BRANCH -f check=defects -f only='12;40'
gh workflow run exhaustive.yml --ref BRANCH -f platform=macos-26 # only its jobs on that runner, the others stay due
```

They have to pass on the last commit before it is merged. No workflow enforces this: the pull request names the run. A failure that the change did not cause is reported there and in HANDOFF.md.

A check that depends on more than names of files is a matter of judgement. If a change weakens or removes a suite, run `-f check=defects`. On Linux arm64 the sanitizer build uses Clang, because suites built there by GCC run out of time.

## Qualifying a release

One commit has to pass ci.yml started by hand: every suite with sanitizers and in Release on Linux x86_64, every suite in Release on macOS arm64, and the `fast` suites in Release on macOS x86_64 and Linux arm64. Start it once, on the final commit on `main`, when nothing else is to be merged. A new commit needs it again.

```sh
SHA=$(git rev-parse origin/main)
gh workflow run ci.yml --ref main
gh run list --workflow ci.yml --commit "$SHA"
```

`prepare` of the release refuses a commit without it. The runs on macOS x86_64 and Linux arm64 are reduced, and macOS and Linux arm64 have no sanitizer build here: the [checks by change](#checks-by-change) have them.

## ARM Lab

.github/workflows/arm-lab.yml probes and measures on hosted ARM64 runners. It is started by hand only, runs no suite and is no part of a qualification. It uses standard runners, which a public repository has at no cost, and no secret beyond the token of the job.

```sh
gh workflow run arm-lab.yml                                  # macos-26, smoke
gh workflow run arm-lab.yml --ref BRANCH -f platform=all -f mode=benchmark
gh run list --workflow arm-lab.yml --limit 5
gh run watch RUN
gh run download RUN --dir lab
```

`platform` is `macos-26` (default), `ubuntu-24.04-arm` or `all`. `mode` is `smoke` (default), the probes alone, or `benchmark`, which measures too. A newer run for the same branch and mode cancels the older one.

Every run first proves the host: `uname`, what the runner says, no Rosetta or emulated processor, and the architecture of the executables it built. It then probes each backend with one program of each kind. On macOS it also makes a static, an object and a dynamic library and calls them from C, counts the vector instructions in a program that it ran, and serves examples/backend/api.ery over HTTP and HTTPS, with a certificate made for that run. On Linux ARM64 native code is refused with E503, so nothing there is evidence of native execution, and the report says `unsupported`, never `passed`.

`benchmark` measures the kernels of benchmarks/kernels as native code (macOS only), by the C backend and as the same C++ built with `clang++ -O3`, and on macOS the operations on bytes. A regression is suspected when the ratio of a side to `clang++` is more than 10% above that of the last `benchmark` run of the platform on the default branch, and both runs were stable.

The job summary has the capability matrix, the speed and the commands to reproduce. The artifact `arm-lab-PLATFORM-MODE` has `summary.md`, `results.json`, JUnit files, logs and disassembly of some kernels, also when the run fails. It is kept for 30 days. As AGENTS.md demands of everything published, it names a system and a compiler by their major version, and the processor by its architecture and features only.

The work is in tooling/arm_lab.cmake and the three files that it includes, which also runs by hand on an ARM64 host: `cmake -Dmode=smoke -Dplatform=macos-26 -P tooling/arm_lab.cmake`. The upload uses the action `actions/upload-artifact` (MIT license), pinned to a commit.

## Publishing a release

release-package.yml validates, builds, signs, documents and publishes each release. It uses minisign 0.11 or later (ISC license) from the packages of Ubuntu, which no build and no gate needs. The secret key and its password are secrets of the environment `release`, which only the branch `main` and release tags `v[0-9]*.[0-9]*.[0-9]*` can use. They are never in the repository.

Once, make the key with a password, keep a copy of it offline, and commit the public half:

```sh
minisign -G -p tooling/release.pub -s ~/.minisign/erydan.key
```

Then make the environment, allow `main` and semver tags, and give it both secrets. The last command asks for the password:

```sh
REPO=$(gh repo view --json nameWithOwner --jq .nameWithOwner)
printf '{"deployment_branch_policy":{"protected_branches":false,"custom_branch_policies":true}}' |
  gh api --method PUT "repos/$REPO/environments/release" --input -
gh api --method POST "repos/$REPO/environments/release/deployment-branch-policies" -f name=main -f type=branch
gh api --method POST "repos/$REPO/environments/release/deployment-branch-policies" -f name='v[0-9]*.[0-9]*.[0-9]*' -f type=tag
gh secret set ERYDAN_MINISIGN_KEY --repo "$REPO" --env release < ~/.minisign/erydan.key
gh secret set ERYDAN_MINISIGN_PASSWORD --repo "$REPO" --env release
```

The ancestry check of `prepare` is part of the tagged commit itself, so it stops a mistake and not somebody who may push tags. Limit who can create and move tags `v*` with a tag ruleset, or require a reviewer for the environment `release`, before it holds the secrets.

Before releasing `X.Y.Z`, update `CMakeLists.txt`, `editors/vscode/package.json` and add a non-empty `## vX.Y.Z` section to `CHANGELOG.md`, then [qualify](#qualifying-a-release) the exact commit in CI, which `prepare` checks. Pushing the tag publishes.

For each release, push the tag (pointing to a commit on `main`) or run the workflow manually from `main`:

```sh
# Option 1: tag push (validates, packages, signs, generates notes and publishes)
git tag vX.Y.Z SHA
git push origin vX.Y.Z

# Option 2: manual dispatch (version defaults to CMakeLists.txt; pass -f publish=false for a dry run)
gh workflow run release-package.yml --ref main -f version=X.Y.Z
```

Manual dispatch also accepts `-f draft=true` to stop at a draft release and `-f require_ci=false` to bypass the non-PR `ci.yml` check on that exact commit. From another branch the workflow builds packages only and neither signs nor publishes.

The workflow runs four separated jobs:

1. `prepare` checks `tooling/public.cmake`, validates version syntax (`driver/release.c`), checks that `CMakeLists.txt`, `editors/vscode/package.json` and `CHANGELOG.md` match, verifies that the commit of a release tag is on `main` whether the tag was pushed or the run was started by hand, refuses existing releases and conflicting tags, and checks for a passing non-PR `ci.yml` run on the exact commit when required.
2. `package` builds and smoke-tests relocatable archives for `x86_64-macos`, `aarch64-macos` and `x86_64-linux` in a prefix containing spaces.
3. `sign` runs inside the `release` environment with `contents: read`. It copies `tooling/get.sh` into `dist/`, signs the release index, `get.sh` and every archive via tooling/release.cmake, deletes the secret key before running the packaged compiler with `erydan update --check --from dist`, then runs tooling/release_notes.cmake to write consolidated `SHA256SUMS` and `RELEASE_NOTES.md`, and uploads `signed-X.Y.Z`.
4. `publish` runs outside the `release` environment (with no signing secrets) and holds `contents: write` to publish the GitHub Release and `actions: read` to fetch the signed bundle. It re-verifies `SHA256SUMS` and every minisign signature (including `get.sh.minisig`) against `tooling/release.pub`, then runs tooling/publish.sh, which refuses a tag that is not at the commit the archives were built from, creates the release as a draft with all 17 assets and the generated notes, checks the uploaded asset count and the tag again, and promotes it to the latest non-draft, non-prerelease release.

If `publish` stops before the promotion, it can leave a draft, and a retry refuses to touch it. Make sure that it is a draft and the one of the failed run, delete it alone, and run the failed job again while the artifacts of the run exist (30 days). Never delete or change a published release.

There is one exception, which the job makes itself: if the tag moved to another commit at the moment of publication, it turns the release back into a draft and fails. Correct the tag, then proceed as above. If the job says that the release is still public or that it could not confirm the withdrawal, look at the release and, if it is public, turn it into a draft by hand at once with `gh release edit vX.Y.Z --draft=true`. The hosting refuses that where immutable releases are turned on.

```sh
gh release view vX.Y.Z --json isDraft,createdAt,targetCommitish,assets
gh release delete vX.Y.Z                        # only if isDraft is true. Keeps the tag
gh run rerun RUN_ID --failed
```

A draft made on purpose with `-f draft=true` is not deleted but completed. Check that the tag, if there is one, is at the commit named in the notes, download the assets and check them, then publish. `ery update --check` checks the signed index only and nothing signs `SHA256SUMS`, so each archive needs its own check with minisign, and has to be the one that the index names, since an older archive has a valid signature too. The last command runs only if all of them pass:

```sh
gh release download vX.Y.Z --dir check
(
  set -e
  ery update --check --from check
  (cd check && sha256sum -c SHA256SUMS)
  grep -qx "version X.Y.Z" check/erydan-release.txt
  for target in x86_64-macos aarch64-macos x86_64-linux; do
    archive=check/erydan-X.Y.Z-$target.tar.gz
    good=no
    for key in $(grep '^RW' tooling/release.pub); do
      if minisign -V -q -P "$key" -m "$archive"; then good=yes; fi
    done
    test "$good" = yes
    size=$(wc -c < "$archive" | tr -d ' ')
    digest=$(sha256sum "$archive" | cut -d ' ' -f 1)
    grep -qx "archive $target $size $digest" check/erydan-release.txt
  done
  gh release edit vX.Y.Z --draft=false --prerelease=false --latest
)
```

Without the hosting, `cmake -Ddir=dist -Dkey=SECRET_KEY -P tooling/release.cmake` signs the archives in `dist` on any machine that has the key, and `cmake -Ddir=dist -Dversion=X.Y.Z -Dcommit=SHA -P tooling/release_notes.cmake` writes `SHA256SUMS` and `RELEASE_NOTES.md`.

The version is the one in CMakeLists.txt. tooling/package.cmake refuses another. tooling/release.cmake refuses archives of two versions, an archive that differs from its checksum and a compiler without the keys of tooling/release.pub. It then writes the [index](docs/internals/artifact-format.md#release-index), signs it and each archive, and checks every signature by the public key. The tag has to be `v` and the version, and the release must be marked neither as a draft nor as a pre-release, or `ery update` does not find it. Its files are never exchanged afterwards. A repair is a new version.

To replace a key, add the new public key to tooling/release.pub, publish a release signed by the old one, and sign the later ones by the new one. Remove the old key when nobody needs it. At most four keys fit. If a secret key was exposed, say so in the release and in SECURITY.md: compilers that know it have to be installed again by hand.

## Profiles

A fresh configure defaults to the compiler and runtime. Use `-DBUILD_TESTING=ON` to build and register the suites. The gates, CI and planted-defect builds enable this option explicitly. Benchmark executables are built by their named targets. The `bench` target builds and runs the kernel comparison.

To rebuild only the compiler and runtime in an existing Release tree, use
`cmake --build build-release --target erydan --parallel 1`. The `made` target
checks part inputs and the selected `stage` before invoking the generator.
Unchanged products retain their timestamps, so header consumers and link
targets only rebuild when their own inputs change. See [ADR 031](docs/adr/031-erydan-in-erydan.md).

[tests/profiles.cmake](tests/profiles.cmake) lists every registered suite once, with its profile and where it exists. A configure fails if a suite is registered and not listed, or listed and not registered. Each suite runs in a directory of its own below `test-work` of the build tree, so suites can run at the same time. One build tree takes one `ctest` at a time.

| Profile | Holds | Command |
| --- | --- | --- |
| local | host-relevant suites for local development (Release, 1 suite at a time; excludes arm64, Linux-only, cross-target, campaigns, large generated workloads and the build of the product from nothing) | `ctest --test-dir build-release --parallel 1 -L '^local$' --no-tests=error` |
| fast | short suites, for use while working, Release | `ctest --test-dir build --parallel 2 -L '^fast$' --no-tests=error` |
| full | every suite, as in CI | `ctest --test-dir build --parallel 2 --no-tests=error` |
| exhaustive | what [a change to a critical part](#checks-by-change) needs (CI only) | `cmake -Dpart=PART -Dwork=DIR -P tooling/exhaustive.cmake` |

The gates and the profiles use two places unless `-Djobs=` or `--parallel` says otherwise, which is meant for working on a machine that does other things too. `cmake -Djobs=4 -P tooling/gates.cmake` uses four. A scalar or campaign suite runs `ERYDAN_LANES` C compilers at once, 2 unless the configure says otherwise, and takes as many places. The gates keep their build trees, so a second run builds only what changed. They use Ninja where it is found, and CMake's `CMAKE_C_COMPILER_LAUNCHER` in the environment names a compiler cache. Neither is a requirement.

`cmake -Dprofile=local -Djobs=2 -P tooling/gates.cmake` runs the publication check, an incremental Release build (up to 2 jobs), and the `local` suites one at a time. `cmake -Dprofile=fast -P tooling/gates.cmake` runs the gates with that profile. `PART` of exhaustive is `campaigns`, `mutation`, `sanitizers` or `defects`.

Hosted CI runner images carry an older CMake, so .github/workflows/ci.yml fetches one pinned Kitware release of CMake 4.5 per system and architecture (Linux x86_64, Linux arm64 and universal macOS) with the preinstalled GitHub CLI and checks its SHA-256 before unpacking it. CMake is distributed under the BSD 3-Clause license. It is a build tool only and no part of it is stored in this repository. To change the release, update the file names and all three digests together from the published checksum list.

CTest limits most suites to 120 seconds (170 to 270 for the memory, resource, composition, mutation, typed and native suites, and up to 420 under sanitizers for `edition`, `edition_web`, `watch` and tight CLI/stream/access suites), CLI children to 35 seconds and native programs to five. `cmake --build build --target bench` runs the [benchmarks](benchmarks/README.md) on POSIX. Windows is not covered by CI and has no native driver. Configure separate build directories for different compilers. Never infer target execution from cross compilation. A cross build runs `stage` while it builds and needs CMAKE_CROSSCOMPILING_EMULATOR for that ([ADR 031](docs/adr/031-erydan-in-erydan.md)).

On a native Linux x86_64 build the driver links with the linker that CMake found for the compiler. Elsewhere the native backend and its witness are built and tested as a library, their code is not run, and the driver refuses `--backend native`.

Fuzz compile(bytes,length,&error) with a valid byte buffer and release each returned handle. For validator fuzzing populate initialized IR records via typed fields, mutating counts, spans, opcodes and indices independently. Do not cast arbitrary byte buffers to IR. Keep reproducers in tests and compare both execution paths before accepting a fix.

The clients in Rust and Zig of `library_programs` are built where CMake finds `rustc` and `zig`, and left out with a message where not. Neither is a requirement.

## Campaigns

The `campaign_*` suites compile the C of only a part of their programs, because a C compiler takes about 30 milliseconds for each. `-Dpart=campaigns` of the exhaustive profile compares all of them with the C backend too. One campaign can also be run by hand from a build directory, with `compiled` as large as `count` and one C file (`units`) for about every 1,000 programs, for example:

```sh
cmake -Dname=memory -Dtool=$PWD/memory_generated -Dcli=$PWD/erydan -Dcc=/usr/bin/cc \
  -Dstrict=ON -Ddirect=ON -Dfirst=100000 -Dcount=26000 -Dcompiled=26000 -Dunits=26 \
  -Dhosted=40 -Dleast=26000 -P ../tests/differential/campaign.cmake
```

`name` is `memory`, `resource`, `compose` or `typed`. The registered seeds and counts are in CMakeLists.txt, the sources in tooling/sources.txt, and another `first` gives programs that nobody has run.

When the witness refuses a program that it should take, `REASONS=1 witness_test` lists the reasons that it can give and how often its suite saw each.

## Planted defects

A test that cannot fail proves nothing. `cmake -Dwork=DIR -P tests/defects.cmake` copies the sources and build inputs to DIR, which must not exist, breaks one rule at a time and requires a suite to fail. Four processes with `-Dparts=4` and `-Dpart=0` to `3`, each with its own directory, take more than an hour. `-Donly=` with a list of numbers separated by semicolons repeats only those, and `-Dfiles=` with a list of sources plants only the defects in them. exhaustive.yml runs those of [the sources that changed](#checks-by-change). They are required after a change to a rule for owners, loans, modules, instances or native code, in the validator, the witness or elsewhere. Add the defect that the change makes possible. Nobody plants the whole list for a release, because it tests the tests: `-f check=defects` does it when many suites changed.

Some defects are in what only macOS links, and a few in what only one processor has. Each says so with `needs` in the list, keeps its number on every host and is named at the end of a run that left it out. `-Dsystem=ON` plants only those of the system it runs on, which is how to use the list on macOS: suites that need Linux are missing there, so other defects would survive. exhaustive.yml does so on macOS arm64 and x86_64.

`DIR/results.tsv` has one line for each defect: its number, file, the host it needs, the result and the suite that noticed it. The jobs show it and keep it as an artifact named after the commit. A defect whose text is gone (`stale`) or that does not build (`undecided`) fails the run and does not stop it.

A suite that could not run, or whose output says that the host failed it, notices nothing, and a defect that no other suite notices is then undecided and fails the run. A run writes `DIR/history.tsv`, and `-Dhistory=` with such a file asks the suite that noticed each defect first. It changes the order and no verdict. tests/harness.cmake has both rules.

The suite named for a defect is the first that failed, which says nothing about the others. `-Dattribute=ON` also runs every registered suite against each defect and writes all that failed to `DIR/attribution.tsv`. That takes minutes for each defect, so give it a few with `-Donly=`. Do not remove a suite on the strength of first detections.

## Comparing two builds

Before changing the compiler or interpreter, build the current tree into its own directory and keep it with its sources. Compile one and the same tests/differential/observe.c against each of the two libraries, with the headers of each, since what it prints can change too. `observe_tool SOURCE_CASES IR_CASES SEED.ery...` writes one line per mutated input, so two builds agree when their outputs are byte identical, except for sources that only the newer one accepts: `observe_tool 400000 200000 examples/*.ery examples/memory/*.ery benchmarks/kernels/*.ery`. It reaches the compiler through `compiler/ir/internal.h`, so both builds must share that interface. Give both the seeds that the older build accepts, since it reports the others as rejected. The EryIR mutations choose from the opcodes and limits of their build, so where those differ only the source part compares line by line. Performance comparisons are described with the [benchmarks](benchmarks/README.md).
