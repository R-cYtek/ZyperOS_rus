#!/bin/sh
# A PlayStation game's discs, in a PCSX ReARMed core: a playlist of more than
# eight, the disc a game was left on, a .pbp after another one, and a reset
# with the second disc in.
# tools/pcsx-discs-check.c writes a disc, its playlists, two .pbp files and a
# BIOS itself, and asks the core for its discs as Diatom does.
# mk/patches/pcsx_rearmed-discs.patch, pcsx_rearmed-pbp-first-disc.patch and
# pcsx_rearmed-reset.patch are what makes it hold; the core without them has the
# first eight, starts the second .pbp on its second disc, stops at a reset after
# a change of disc, and fails.
#
#   sh mk/pcsx-discs-check.sh [core.so [other.so]]
#
# core.so is vendor/cores/pcsx_rearmed_libretro.so unless given. With
# other.so, a state that build made resumes in core.so with its disc in.
#
# mk/build-pcsx-rearmed.sh runs it on the core it builds, before installing
# it, with its own build of the unpatched tree as other.so. Compiled and run
# in the image that builds the core (mk/pcsx-rearmed.Dockerfile, linux/arm64).
# A few seconds.
set -e

ROOT=$(cd "$(dirname "$0")/.." && pwd)
SO=${1:-$ROOT/vendor/cores/pcsx_rearmed_libretro.so}
OTHER=${2:-}
IMAGE=zyperos-pcsx-rearmed

command -v docker >/dev/null || { echo "need docker" >&2; exit 1; }
[ -f "$SO" ] || { echo "no core at $SO" >&2; exit 1; }
docker image inspect $IMAGE >/dev/null 2>&1 ||
	docker build --platform linux/arm64 -q -f "$ROOT/mk/pcsx-rearmed.Dockerfile" -t $IMAGE "$ROOT/mk" >/dev/null

W=$(mktemp -d "${TMPDIR:-/tmp}/pcsx-discs.XXXXXX")
# Ends 1 unless it reached DONE=1, also where bash 3.2 ends 0 (tools/exit-trap-check.py)
on_exit() {
	exit_rc=$?
	rm -rf "$W"
	[ "$exit_rc" != 0 ] || [ "${DONE-}" = 1 ] || { echo "$0: stopped before its end" >&2; exit_rc=1; }
	exit "$exit_rc"
}
trap on_exit EXIT
cp "$SO" "$W/core.so"
[ -z "$OTHER" ] || cp "$OTHER" "$W/other.so"
docker run --rm --platform linux/arm64 -v "$ROOT:/src:ro" -v "$W:/w" $IMAGE sh -c '
gcc-12 -std=gnu11 -O1 -Wall -Wextra -Werror -I/src/diatom/src \
	-o /w/check /src/tools/pcsx-discs-check.c -ldl &&
mkdir /w/discs && if [ -f /w/other.so ]; then set -- /w/other.so; fi &&
/w/check /w/core.so /w/discs "$@"'
DONE=1
