#!/bin/sh
# When a built DSperate core makes the threads that draw a DS game's 3D:
# tools/dsperate-bands-check.c loads the core as Diatom does and starts a
# card it writes itself, with no 3D, three times on it. The two 3D workers
# must be there once the game has loaded, before its first frame ties the
# emulation thread to one core, and must not be left on that core; none may
# stay after the game. The core built before
# mk/patches/dsperate-lr-band-pool.patch fails it: it made them at the first
# frame with 3D, behind the emulation thread, and a game could stand still
# there.
#
#   sh mk/dsperate-bands-check.sh [core.so]    default vendor/cores/dsperate_libretro.so
#
# mk/build-dsperate.sh runs it on each core it builds, before installing it.
# Compiled and run as mk/dsperate-rtc-check.sh is: the build's own image
# (dsperate-lr-cross) compiles, ubuntu:24.04 for arm64 runs it. A second. It
# wants four processors, as the thread layout does.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SO=${1:-$ROOT/vendor/cores/dsperate_libretro.so}
IMAGE=dsperate-lr-cross

command -v docker >/dev/null || { echo "need docker" >&2; exit 1; }
[ -f "$SO" ] || { echo "no core at $SO" >&2; exit 1; }
docker image inspect $IMAGE >/dev/null 2>&1 ||
	{ echo "no $IMAGE image: mk/build-dsperate.sh builds it" >&2; exit 1; }
W=$(mktemp -d "${TMPDIR:-/tmp}/dsperate-bands.XXXXXX")
# Ends 1 unless it reached DONE=1, also where bash 3.2 ends 0 (tools/exit-trap-check.py)
on_exit() {
	exit_rc=$?
	rm -rf "$W"
	[ "$exit_rc" != 0 ] || [ "${DONE-}" = 1 ] || { echo "$0: stopped before its end" >&2; exit_rc=1; }
	exit "$exit_rc"
}
trap on_exit EXIT
cp "$SO" "$W/core.so"
docker run --rm --platform linux/amd64 -v "$ROOT:/src:ro" -v "$W:/w" $IMAGE \
	aarch64-linux-gnu-gcc -std=gnu11 -O1 -Wall -Wextra -Werror -I/src/diatom/src \
	-o /w/check /src/tools/dsperate-bands-check.c -ldl
docker run --rm --platform linux/arm64 -v "$W:/w" ubuntu:24.04 \
	/w/check /w/core.so /w
DONE=1
