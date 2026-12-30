#!/usr/bin/env bash
# Creates the GitHub Release of a signed bundle as a draft, checks it, and publishes
# it unless DRAFT is true. The publish job of release-package.yml runs this after it
# verified the bundle. It never changes a release that was there before.
#
# From the environment: TAG, VERSION, COMMIT_SHA (what the archives were built from),
# DRAFT, GH_TOKEN and what the runner sets. The bundle is in dist. It has to run in
# the bash of macOS too, where the suite `publish` tests it.
set -euo pipefail
if gh release view "$TAG" --repo "$GITHUB_REPOSITORY" >/dev/null 2>&1; then
  echo "release $TAG already exists; refusing to modify an existing release" >&2
  exit 1
fi

assets=(
  dist/erydan-release.txt
  dist/erydan-release.txt.minisig
  dist/get.sh
  dist/get.sh.minisig
  dist/SHA256SUMS
)
for target in x86_64-macos aarch64-macos x86_64-linux; do
  assets+=(
    "dist/erydan-$VERSION-$target.tar.gz"
    "dist/erydan-$VERSION-$target.tar.gz.minisig"
    "dist/erydan-$VERSION-$target.tar.gz.sha256"
    "dist/erydan-$VERSION-$target.manifest.json"
  )
done

# Print the commit of the release tag, or nothing if there is no such tag.
# A failed request is an error and never means that the tag is absent.
tag_commit() {
  local found ref type sha
  # These are all the tags that begin so, such as v1.2.30 for v1.2.3.
  found="$(gh api "repos/$GITHUB_REPOSITORY/git/matching-refs/tags/$TAG" \
    --jq '.[] | .ref + " " + .object.type + " " + .object.sha')" || return 1
  while read -r ref type sha; do
    if [ "$ref" = "refs/tags/$TAG" ]; then break; fi
  done <<< "$found"
  [ "$ref" = "refs/tags/$TAG" ] || return 0
  while [ "$type" = "tag" ]; do
    found="$(gh api "repos/$GITHUB_REPOSITORY/git/tags/$sha" \
      --jq '.object.type + " " + .object.sha')" || return 1
    read -r type sha <<< "$found"
  done
  echo "$sha"
}
require_prepared_commit() {
  if [ "$1" != "$COMMIT_SHA" ]; then
    echo "tag $TAG is at '$1', but this release was built from $COMMIT_SHA" >&2
    exit 1
  fi
}

# The tag can have been made or moved since `prepare` looked at it.
target_args=()
existing="$(tag_commit)"
if [ -n "$existing" ]; then
  require_prepared_commit "$existing"
else
  target_args=(--target "$COMMIT_SHA")
fi

notes_file="$RUNNER_TEMP/RELEASE_NOTES.md"
cp dist/RELEASE_NOTES.md "$notes_file"
printf '\nPublished by workflow run: %s/%s/actions/runs/%s\n' \
  "$GITHUB_SERVER_URL" "$GITHUB_REPOSITORY" "$GITHUB_RUN_ID" >> "$notes_file"

gh release create "$TAG" --repo "$GITHUB_REPOSITORY" \
  ${target_args[@]+"${target_args[@]}"} \
  --title "Erydan $TAG" \
  --notes-file "$notes_file" \
  --draft \
  "${assets[@]}"

uploaded_count="$(gh release view "$TAG" --repo "$GITHUB_REPOSITORY" --json assets --jq '.assets | length')"
expected_count="${#assets[@]}"
if [ "$uploaded_count" -ne "$expected_count" ]; then
  echo "draft release $TAG has $uploaded_count assets, expected $expected_count" >&2
  exit 1
fi

# Uploading took time, and publishing makes the tag if there is none, so
# look again before a draft is kept or published, and once more after.
existing="$(tag_commit)"
if [ -n "$existing" ]; then
  require_prepared_commit "$existing"
fi

if [ "$DRAFT" = "true" ]; then
  release_url="$(gh release view "$TAG" --repo "$GITHUB_REPOSITORY" --json url --jq .url)"
  echo "## Draft release created: $release_url ($uploaded_count assets)" >> "$GITHUB_STEP_SUMMARY"
  exit 0
fi

gh release edit "$TAG" --repo "$GITHUB_REPOSITORY" \
  --draft=false --prerelease=false --latest
# Only a tag that was read and is wrong withdraws the release. One that
# cannot be read says nothing about it.
existing=""
for attempt in 1 2 3 4 5; do
  if existing="$(tag_commit)" && [ -n "$existing" ]; then break; fi
  existing=""
  sleep "$attempt"
done
if [ -z "$existing" ]; then
  echo "release $TAG is public, but its tag could not be read: check by hand that it is at $COMMIT_SHA" >&2
  exit 1
fi
if [ "$existing" != "$COMMIT_SHA" ]; then
  echo "tag $TAG moved to $existing while the release built from $COMMIT_SHA was published" >&2
  # What the release is now decides what is said, not what the request returned.
  gh release edit "$TAG" --repo "$GITHUB_REPOSITORY" --draft=true || echo "the request to withdraw it failed" >&2
  state="$(gh release view "$TAG" --repo "$GITHUB_REPOSITORY" --json isDraft --jq .isDraft)" || state="unknown"
  case "$state" in
    true) echo "the release is a draft again: correct the tag, then follow the recovery of a draft in DEVELOPMENT.md" >&2 ;;
    false) echo "THE RELEASE IS STILL PUBLIC and could not be withdrawn: withdraw it by hand now" >&2 ;;
    *) echo "whether the release was withdrawn could not be confirmed: look at once, and withdraw it by hand if it is public" >&2 ;;
  esac
  exit 1
fi
release_url="$(gh release view "$TAG" --repo "$GITHUB_REPOSITORY" --json url --jq .url)"
echo "## Published release: $release_url ($uploaded_count assets)" >> "$GITHUB_STEP_SUMMARY"
