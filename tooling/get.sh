#!/bin/sh
# POSIX bootstrap installer for published Erydan release archives.
# Downloads the release index and archive over HTTPS, verifies the minisign
# signature when minisign is available (or warns and still verifies exact size
# and SHA-256 from erydan-release.txt unless --require-minisign is set), checks
# archive paths, and delegates installation to the archive's install.sh.
# Never edits shell profiles or runs telemetry.
set -eu

main() {
  LC_ALL=C
  export LC_ALL
  set -f

  # Space-separated minisign public keys matching tooling/release.pub (up to 4).
  RELEASE_KEYS="RWRIXbV2R666OulaeAkWin6rn/vMHLJwMTApznhZXhdUKwIpQ8pMUbxZ"
  MAX_INDEX_BYTES=4096
  MAX_SIG_BYTES=2048
  MAX_ARCHIVE_BYTES=268435456

  PREFIX="${HOME:+$HOME/.local}"
  REQ_VERSION=""
  TARGET=""
  FROM_DIR=""
  REQUIRE_MINISIGN=0
  VERIFY_ONLY=0
  WORK=""
  ARCHIVE_NAME=""

  usage() {
    cat <<'EOF'
Usage: get.sh [options]

  --prefix DIR         Install under DIR (default: $HOME/.local)
  --version V          Install release V (X.Y.Z or vX.Y.Z; default: latest)
  --target T           Override target (x86_64-macos, aarch64-macos, x86_64-linux)
  --from DIR           Read release index, signature, and archive from DIR
  --require-minisign   Fail if minisign is not installed
  --verify-only        Verify the release archive without installing
  --help               Show this message
EOF
  }

  die() {
    printf 'error: %s\n' "$1" >&2
    exit "${2:-1}"
  }

  while [ "$#" -gt 0 ]; do
    case "$1" in
      --prefix)
        [ "$#" -ge 2 ] && [ -n "$2" ] || die "--prefix requires a non-empty directory" 2
        PREFIX="$2"
        shift 2
        ;;
      --prefix=*)
        PREFIX="${1#--prefix=}"
        [ -n "$PREFIX" ] || die "--prefix requires a non-empty directory" 2
        shift
        ;;
      --version)
        [ "$#" -ge 2 ] && [ -n "$2" ] || die "--version requires a release version" 2
        REQ_VERSION="$2"
        shift 2
        ;;
      --version=*)
        REQ_VERSION="${1#--version=}"
        [ -n "$REQ_VERSION" ] || die "--version requires a release version" 2
        shift
        ;;
      --target)
        [ "$#" -ge 2 ] && [ -n "$2" ] || die "--target requires a target name" 2
        TARGET="$2"
        shift 2
        ;;
      --target=*)
        TARGET="${1#--target=}"
        [ -n "$TARGET" ] || die "--target requires a target name" 2
        shift
        ;;
      --from)
        [ "$#" -ge 2 ] && [ -n "$2" ] || die "--from requires a directory" 2
        FROM_DIR="$2"
        shift 2
        ;;
      --from=*)
        FROM_DIR="${1#--from=}"
        [ -n "$FROM_DIR" ] || die "--from requires a directory" 2
        shift
        ;;
      --require-minisign)
        REQUIRE_MINISIGN=1
        shift
        ;;
      --verify-only)
        VERIFY_ONLY=1
        shift
        ;;
      --help|-h)
        usage
        exit 0
        ;;
      *)
        printf 'error: unknown option: %s\n' "$1" >&2
        usage >&2
        exit 2
        ;;
    esac
  done

  valid_semver() {
    v="$1"
    old_ifs="$IFS"
    IFS=.
    set -- $v
    IFS="$old_ifs"
    [ "$#" -eq 3 ] || return 1
    case "$v" in
      .*|*.|*..*) return 1 ;;
    esac
    for part in "$1" "$2" "$3"; do
      case "$part" in
        ""|*[!0-9]*) return 1 ;;
        0[0-9]*) return 1 ;;
      esac
      [ "${#part}" -le 5 ] || return 1
    done
    return 0
  }

  if [ -n "$REQ_VERSION" ]; then
    REQ_VERSION="${REQ_VERSION#v}"
    valid_semver "$REQ_VERSION" || die "invalid version: $REQ_VERSION (expected X.Y.Z)" 2
  fi

  if [ -z "$PREFIX" ] && [ "$VERIFY_ONLY" -eq 0 ]; then
    die "HOME is not set; pass --prefix DIR" 2
  fi

  detect_target() {
    os="$(uname -s)"
    arch="$(uname -m)"
    case "$os:$arch" in
      Darwin:arm64|Darwin:aarch64)
        printf '%s\n' "aarch64-macos"
        ;;
      Darwin:x86_64|Darwin:amd64)
        printf '%s\n' "x86_64-macos"
        ;;
      Linux:x86_64|Linux:amd64)
        printf '%s\n' "x86_64-linux"
        ;;
      Linux:arm64|Linux:aarch64)
        die "no prebuilt release for Linux arm64 yet; build from source (see docs/installation.md)"
        ;;
      *)
        die "unsupported host ($os $arch); supported targets: x86_64-macos, aarch64-macos, x86_64-linux"
        ;;
    esac
  }

  if [ -z "$TARGET" ]; then
    TARGET="$(detect_target)"
  else
    case "$TARGET" in
      x86_64-macos|aarch64-macos|x86_64-linux) ;;
      *) die "unsupported target: $TARGET (expected x86_64-macos, aarch64-macos, or x86_64-linux)" 2 ;;
    esac
  fi

  CURL_BIN=""
  if [ -z "$FROM_DIR" ]; then
    if [ -x /usr/bin/curl ]; then
      CURL_BIN="/usr/bin/curl"
    elif command -v curl >/dev/null 2>&1; then
      CURL_BIN="$(command -v curl)"
    else
      die "curl is required to download Erydan releases"
    fi
  else
    [ -d "$FROM_DIR" ] || die "release directory not found: $FROM_DIR"
  fi

  sha256_of() {
    file="$1"
    if command -v sha256sum >/dev/null 2>&1; then
      out="$(sha256sum -- "$file")"
    elif command -v shasum >/dev/null 2>&1; then
      out="$(shasum -a 256 -- "$file")"
    else
      die "neither sha256sum nor shasum found"
    fi
    digest="${out%% *}"
    digest="${digest%%	*}"
    [ "${#digest}" -eq 64 ] || die "unexpected sha256 output for $file"
    case "$digest" in
      *[!0-9a-f]*) die "unexpected sha256 output for $file" ;;
    esac
    printf '%s\n' "$digest"
  }

  file_size() {
    sz="$(wc -c < "$1" | tr -d '[:space:]')"
    case "$sz" in
      ""|*[!0-9]*) die "could not determine size of $1" ;;
    esac
    printf '%s\n' "$sz"
  }

  check_size_cap() {
    file="$1"
    cap="$2"
    label="$3"
    sz="$(file_size "$file")"
    [ "${#sz}" -le 10 ] || die "$label exceeds maximum allowed size"
    [ "$sz" -gt 0 ] || die "$label is empty"
    [ "$sz" -le "$cap" ] || die "$label exceeds maximum allowed size ($cap bytes)"
  }

  cleanup() {
    rc="$?"
    trap '' HUP INT TERM
    if [ -n "$WORK" ]; then
      rm -rf -- "$WORK"
    fi
    exit "$rc"
  }

  WORK="$(mktemp -d "${TMPDIR:-/tmp}/erydan-get-XXXXXX")"
  chmod 700 "$WORK"
  trap cleanup EXIT
  trap 'exit 129' HUP
  trap 'exit 130' INT
  trap 'exit 143' TERM

  fetch_file() {
    name="$1"
    dest="$2"
    cap="$3"
    ver="$4"
    if [ -n "$FROM_DIR" ]; then
      src="$FROM_DIR/$name"
      [ -f "$src" ] && [ ! -L "$src" ] || die "missing or symlinked file in --from directory: $name"
      check_size_cap "$src" "$cap" "$name"
      cp -- "$src" "$dest"
      check_size_cap "$dest" "$cap" "$name"
      return 0
    fi
    if [ -n "$ver" ]; then
      url="https://github.com/ferxalb/erydan/releases/download/v${ver}/${name}"
    else
      url="https://github.com/ferxalb/erydan/releases/latest/download/${name}"
    fi
    # -q must come first to ignore curl configuration files.
    set -- --silent
    if [ "$name" = "$ARCHIVE_NAME" ] && [ -t 2 ] && [ "${TERM:-dumb}" != dumb ]; then
      set -- --progress-bar
    fi
    "$CURL_BIN" -q --fail "$@" --show-error --location \
      --proto '=https' --proto-redir '=https' \
      --max-time 120 --max-filesize "$cap" \
      -o "$dest" "$url" || die "failed to download $name"
    check_size_cap "$dest" "$cap" "$name"
  }

  INDEX_FILE="$WORK/erydan-release.txt"
  SIG_FILE="$WORK/erydan-release.txt.minisig"

  printf '\nErydan installer · %s\n\n' "$TARGET" >&2
  if [ -n "$FROM_DIR" ]; then
    printf '  Reading release metadata\n' >&2
  else
    printf '  Downloading release metadata\n' >&2
  fi
  fetch_file "erydan-release.txt" "$INDEX_FILE" "$MAX_INDEX_BYTES" "$REQ_VERSION"

  # Parse and strictly validate erydan-release.txt before using any field.
  nz_bytes="$(tr -d '\000' < "$INDEX_FILE" | wc -c | tr -d '[:space:]')"
  raw_bytes="$(file_size "$INDEX_FILE")"
  [ "$nz_bytes" = "$raw_bytes" ] || die "release index contains NUL bytes"
  [ -z "$(tail -c 1 "$INDEX_FILE")" ] || die "release index is missing a trailing newline"
  cr="$(printf '\r')"
  case "$(cat -- "$INDEX_FILE")" in
    *"$cr"*) die "release index contains carriage returns" ;;
  esac

  INDEX_VERSION=""
  EXPECTED_BYTES=""
  EXPECTED_SHA=""
  SEEN_TARGETS=" "
  LINE_NO=0
  ARCHIVE_COUNT=0

  while IFS= read -r line || [ -n "$line" ]; do
    LINE_NO=$((LINE_NO + 1))
    case "$LINE_NO" in
      1)
        [ "$line" = "erydan-release 1" ] || die "unsupported release index header"
        ;;
      2)
        case "$line" in
          "version "*) INDEX_VERSION="${line#version }" ;;
          *) die "malformed version line in release index" ;;
        esac
        valid_semver "$INDEX_VERSION" || die "invalid version in release index"
        ;;
      3)
        case "$line" in
          "released "[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]) ;;
          *) die "malformed released date line in release index" ;;
        esac
        ;;
      *)
        [ -n "$line" ] || die "unexpected blank line in release index"
        case "$line" in
          " "*|*" "|*"  "*) die "malformed spacing in release index" ;;
        esac
        old_ifs="$IFS"
        IFS=' '
        set -- $line
        IFS="$old_ifs"
        [ "$#" -eq 4 ] && [ "$1" = "archive" ] || die "malformed archive line in release index"
        ent_target="$2"
        ent_bytes="$3"
        ent_sha="$4"
        case "$ent_target" in
          ""|*[!a-z0-9_-]*) die "malformed target in release index" ;;
        esac
        case "$SEEN_TARGETS" in
          *" $ent_target "*) die "duplicate target in release index: $ent_target" ;;
        esac
        SEEN_TARGETS="${SEEN_TARGETS}${ent_target} "
        case "$ent_bytes" in
          ""|0|0[0-9]*|*[!0-9]*) die "malformed archive size in release index" ;;
        esac
        [ "${#ent_bytes}" -le 9 ] || die "archive size out of range in release index"
        [ "$ent_bytes" -le "$MAX_ARCHIVE_BYTES" ] || die "archive size exceeds 256 MiB limit"
        [ "${#ent_sha}" -eq 64 ] || die "malformed archive sha256 in release index"
        case "$ent_sha" in
          *[!0-9a-f]*) die "malformed archive sha256 in release index" ;;
        esac
        ARCHIVE_COUNT=$((ARCHIVE_COUNT + 1))
        [ "$ARCHIVE_COUNT" -le 16 ] || die "release index lists too many archives"
        if [ "$ent_target" = "$TARGET" ]; then
          EXPECTED_BYTES="$ent_bytes"
          EXPECTED_SHA="$ent_sha"
        fi
        ;;
    esac
  done < "$INDEX_FILE"

  [ "$LINE_NO" -ge 4 ] && [ "$ARCHIVE_COUNT" -ge 1 ] || die "release index is incomplete"
  if [ -n "$REQ_VERSION" ] && [ "$INDEX_VERSION" != "$REQ_VERSION" ]; then
    die "release index version $INDEX_VERSION does not match requested $REQ_VERSION"
  fi
  [ -n "$EXPECTED_BYTES" ] && [ -n "$EXPECTED_SHA" ] ||
    die "release $INDEX_VERSION has no archive for target $TARGET"

  # Verify minisign signature against embedded project public keys when available.
  MINISIGN_BIN="$(command -v minisign 2>/dev/null || true)"
  if [ -n "$MINISIGN_BIN" ]; then
    fetch_file "erydan-release.txt.minisig" "$SIG_FILE" "$MAX_SIG_BYTES" "$INDEX_VERSION"
    VERIFIED=0
    for pubkey in $RELEASE_KEYS; do
      if "$MINISIGN_BIN" -V -q -P "$pubkey" -m "$INDEX_FILE" >/dev/null 2>&1; then
        VERIFIED=1
        break
      fi
    done
    [ "$VERIFIED" -eq 1 ] || die "release index signature verification failed"
    printf '  verified Erydan %s signature with minisign\n' "$INDEX_VERSION" >&2
  elif [ "$REQUIRE_MINISIGN" -eq 1 ]; then
    die "minisign is required (--require-minisign) but not found in PATH"
  else
    printf '%s\n' "warning: minisign not found; checking archive size and SHA-256 from erydan-release.txt without signature verification (install minisign or pass --require-minisign to enforce it)" >&2
  fi

  ARCHIVE_NAME="erydan-${INDEX_VERSION}-${TARGET}.tar.gz"
  ARCHIVE_PATH="$WORK/$ARCHIVE_NAME"
  if [ -n "$FROM_DIR" ]; then
    printf '  Reading archive %s (%s bytes)\n' "$ARCHIVE_NAME" "$EXPECTED_BYTES" >&2
  else
    printf '  Downloading %s (%s bytes)\n' "$ARCHIVE_NAME" "$EXPECTED_BYTES" >&2
  fi
  # Fetch by the version declared in the index so a concurrent release cannot mix.
  fetch_file "$ARCHIVE_NAME" "$ARCHIVE_PATH" "$EXPECTED_BYTES" "$INDEX_VERSION"

  ACTUAL_BYTES="$(file_size "$ARCHIVE_PATH")"
  [ "$ACTUAL_BYTES" = "$EXPECTED_BYTES" ] ||
    die "archive size mismatch for $ARCHIVE_NAME (got $ACTUAL_BYTES, expected $EXPECTED_BYTES)"

  ACTUAL_SHA="$(sha256_of "$ARCHIVE_PATH")"
  [ "$ACTUAL_SHA" = "$EXPECTED_SHA" ] ||
    die "archive SHA-256 mismatch for $ARCHIVE_NAME"
  printf '  Verified archive size and SHA-256\n  Checking archive paths and extracting files\n' >&2

  TOP_DIR="erydan-${INDEX_VERSION}-${TARGET}"
  ENTRIES_FILE="$WORK/entries"
  tar -tzf "$ARCHIVE_PATH" > "$ENTRIES_FILE" || die "failed to list archive contents"
  ENTRY_COUNT=0
  while IFS= read -r entry || [ -n "$entry" ]; do
    ENTRY_COUNT=$((ENTRY_COUNT + 1))
    clean="${entry#./}"
    clean="${clean%/}"
    case "$clean" in
      "") continue ;;
      /*|..|../*|*/../*|*/..)
        die "unsafe path in release archive: $entry"
        ;;
      "$TOP_DIR"|"$TOP_DIR"/*) ;;
      *)
        die "unexpected archive entry outside $TOP_DIR: $entry"
        ;;
    esac
  done < "$ENTRIES_FILE"
  [ "$ENTRY_COUNT" -gt 0 ] || die "release archive is empty"

  mkdir "$WORK/unpacked"
  tar -xzf "$ARCHIVE_PATH" -C "$WORK/unpacked" || die "failed to extract release archive"

  EXTRACTED="$WORK/unpacked/$TOP_DIR"
  [ -f "$EXTRACTED/install.sh" ] && [ ! -L "$EXTRACTED/install.sh" ] ||
    die "release archive is missing install.sh"

  if [ "$VERIFY_ONLY" -eq 1 ]; then
    sh "$EXTRACTED/install.sh" --verify-only
    printf '  Verification complete for Erydan %s\n' "$INDEX_VERSION" >&2
    exit 0
  fi

  printf '  Installing to %s\n' "$PREFIX" >&2
  sh "$EXTRACTED/install.sh" --prefix "$PREFIX"

  PREFIX_ABS="$(CDPATH= cd -P -- "$PREFIX" && pwd -P)"
  BIN_DIR="$PREFIX_ABS/bin"
  if [ "$(command -v ery || true)" != "$BIN_DIR/ery" ] ||
     [ "$(command -v erydan || true)" != "$BIN_DIR/erydan" ]; then
    printf '\nSelect this installation in your current shell\n  export PATH='
    # Quote the prefix as a shell literal, including embedded apostrophes.
    rest="$BIN_DIR"
    printf "'"
    while [ "${rest#*\'}" != "$rest" ]; do
      printf "%s'\\\\''" "${rest%%\'*}"
      rest="${rest#*\'}"
    done
    printf "%s'" "$rest"
    printf ':"$PATH"\n'
  fi

  printf '\nGet started\n  ery --version\n  ery new hello\n  cd hello\n  ery run\n\n'
}

main "$@"
