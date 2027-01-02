#!/bin/sh
# Builds Erydan from a C compiler alone, without CMake or make, on macOS and on
# Linux on x86-64:
#
#   sh tooling/bootstrap.sh OUT
#
# It compiles the compiler in C (`stage`), has that make the two parts that
# tooling/build needs, compiles tooling/build and runs it. Later builds are
# `OUT/ery-build --out OUT` and need none of this. OUT is new, empty or one that
# ery-build made.
set -eu
[ $# -eq 1 ] || { echo "usage: sh tooling/bootstrap.sh OUT" >&2; exit 2; }
case $(uname -s)-$(uname -m) in
  Darwin-x86_64) target=x86_64-macos ;;
  Darwin-arm64) target=aarch64-macos ;;
  Linux-x86_64) target=x86_64-linux ;;
  *) echo "bootstrap: macOS, or Linux on x86-64, only" >&2; exit 1 ;;
esac
root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd -P)
umask 077
mkdir -p -- "$1"
out=$(CDPATH='' cd -- "$1" && pwd -P)
# What is compiled there is run before ery-build looks at the directory, so it
# is looked at here: it is the user's and nobody else writes it.
# The fields are the mode and, third, the owner.
state=$(ls -ld -- "$out" | awk -v me="$(id -un)" \
  '$3 == me && substr($1, 6, 1) != "w" && substr($1, 9, 1) != "w" { print "private" }')
[ "$state" = private ] ||
  { echo "bootstrap: $1 is not a directory that only you write" >&2; exit 1; }
if [ ! -e "$out/lock" ]; then
  [ -z "$(ls -A -- "$out")" ] || { echo "bootstrap: $1 is not empty" >&2; exit 1; }
  printf 'ery-build 1\n' >"$out/lock"
fi
[ ! -L "$out/lock" ] && [ "$(head -c 64 -- "$out/lock")" = 'ery-build 1' ] ||
  { echo "bootstrap: $1 is no directory of ery-build" >&2; exit 1; }
# The compiler with the arguments that every call has. ery-build on Linux takes
# the same one.
if [ "$target" = x86_64-linux ]; then
  cc() { /usr/bin/cc "$@"; }
else
  clang=$(/usr/bin/xcrun --sdk macosx --find clang)
  sdk=$(/usr/bin/xcrun --sdk macosx --show-sdk-path)
  cc() { "$clang" -isysroot "$sdk" "$@"; }
fi
work=$(mktemp -d "$out/.boot-XXXXXX")
trap 'rm -rf -- "$work"' EXIT
trap 'exit 130' HUP INT TERM
cd -- "$root"

sources() {
  awk -v group="$1" '$1 == "source" && $2 == group { print $3 }' tooling/sources.txt
}
compile() {
  from=$1
  to=$work/$(printf '%s' "$from" | tr / _).o
  shift
  cc -std=c17 -O2 -Iinclude -Icompiler "$@" -c "$from" -o "$to"
  objects="$objects $(printf '%s' "$from" | tr / _).o"
}

# The C of the standard library, as CMake and ery-build make it.
while IFS= read -r line; do
  case $line in
    *_BYTES@*)
      name=${line#*@}
      name=${name%%_BYTES@*}
      printf '%s' "${line%%@*}"
      od -An -v -tx1 "compiler/std/$name.ery" |
        awk '{ for (k = 1; k <= NF; k++) printf "0x%s,", $k }'
      printf '%s\n' "${line##*@}"
      ;;
    *) printf '%s\n' "$line" ;;
  esac
done <compiler/std/library.c.in >"$work/library.c"

objects=
for source in $(sources core) $(sources c_writers) tooling/stage.c; do
  compile "$source"
done
compile "$work/library.c"
# The names have no blanks: they are those of sources.
(cd -- "$work" && cc $objects -o stage)

"$work/stage" --native "$target" "$work/plan_part.o" "$work/plan_part.h" \
  tooling/erydan/plan.ery
"$work/stage" --native "$target" "$work/revision_part.o" "$work/revision_part.h" \
  tooling/erydan/revision.ery

objects=
for source in $(sources builder) driver/sha256.c; do
  compile "$source" "-I$work" -Itooling/erydan -DERYDAN_NATIVE_PARTS
done
(cd -- "$work" && cc $objects plan_part.o revision_part.o -o ery-build)

"$work/ery-build" --root "$root" --out "$out"
