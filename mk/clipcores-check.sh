#!/bin/sh
# Whether a built core plays a clip as the game was played: tools/clipcore.c
# plays 40 seconds of GAME in it, takes the last 30 as X in a rewind does, and
# runs them again in the core opened anew. diatom/src/clipcores.h has what came
# of each core that ships, by its file's sum; Diatom makes no clip in a core
# that is not in it (DESIGN.md 11.68).
#
#   sh mk/clipcores-check.sh CORE.so GAME [BIOS [PICTURES]]
#
# GAME is one that moves without a player too, two or three of them where
# there are as many: the free games of vendor/starter, or any other. BIOS is
# the folder of the machine's own files where the core wants them (copied, as
# some cores write there). PICTURES keeps one picture of the game and the same
# one of the clip. CLIPCORE_START=60 in front of it plays that many seconds
# first, 5 without it: a disc's logos and films move, and are not the game. The
# last line is the core's row for clipcores.h.
#
# After a core's pin moves, check-clipcores is red until this has been run on
# the new file and its row is the new one. Compiled and run in the checks' own
# Ubuntu (tools/merge-train.py's image), with no network: libretro's cores need
# a newer glibc than the images the others are built in. About 10 seconds.
set -e

ROOT=$(cd "$(dirname "$0")/.." && pwd)
SO=$1 GAME=$2 BIOS=${3:-} PICS=${4:-}

[ -f "$SO" ] && [ -f "$GAME" ] || { sed -n 's/^#   //p' "$0" >&2; exit 2; }
command -v docker >/dev/null || { echo "need docker" >&2; exit 1; }
IMAGE=$(cd "$ROOT" && python3 -c '
import runpy, pathlib
print(runpy.run_path("tools/merge-train.py")["ubuntu_image"](pathlib.Path(".")))' | tail -n 1)

W=$(mktemp -d "${TMPDIR:-/tmp}/clipcores-check.XXXXXX")
# Ends 1 unless it reached DONE=1, also where bash 3.2 ends 0 (tools/exit-trap-check.py)
on_exit() {
	exit_rc=$?
	rm -rf "$W"
	[ "$exit_rc" != 0 ] || [ "${DONE-}" = 1 ] || { echo "$0: stopped before its end" >&2; exit_rc=1; }
	exit "$exit_rc"
}
trap on_exit EXIT
NAME=$(basename "$SO" _libretro.so)
FILE=$(basename "$GAME")
mkdir -p "$W/sys" "$W/save" "$W/pics" "$W/game"
cp "$SO" "$W/${NAME}_libretro.so"
cp "$GAME" "$W/game/$FILE"
[ -z "$BIOS" ] || cp -R "$BIOS/." "$W/sys"
RC=0
docker run --rm --network none -e CLIPCORE_START -v "$ROOT:/src:ro" -v "$W:/w" -w /w $IMAGE sh -c '
gcc -std=gnu11 -O2 -Wall -Wextra -Werror -I/src/diatom/src -I/src/diatom/vendor/lz4 \
	-o /w/check /src/tools/clipcore.c /src/diatom/src/rewind.c /src/diatom/vendor/lz4/lz4.c -lpthread -ldl || exit 3
timeout 600 /w/check "/w/$1_libretro.so" "/w/game/$2" /w/sys /w/save /w/pics' sh "$NAME" "$FILE" || RC=$?
[ -z "$PICS" ] || { mkdir -p "$PICS" && cp "$W/pics/"* "$PICS/" 2>/dev/null || true; }
case $RC in
0 | 1) printf '\t{ "%s", "%s", %s },\n' "$NAME" "$(shasum -a 256 "$SO" | cut -d' ' -f1)" "$([ $RC = 0 ] && echo true || echo false)" ;;
esac
DONE=1
exit $RC
