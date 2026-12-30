#!/bin/sh
# Two checks of the Doom core, with Freedoom:
#   - A save state of a level goes on in the level, also when it is loaded
#     before the first frame, as Resume does (tools/prboom-state-check.c). The
#     core built before mk/patches/prboom-state-title.patch fails it: the
#     title covers the level.
#   - What the core leaves in Diatom after a game: ten starts of the first
#     demo (mk/core-init-leak-check.sh). The core built before
#     mk/patches/prboom-draw-tables.patch fails it: 2 MB a start.
#
#   sh mk/prboom-check.sh core.so
#
# mk/build-small-cores.sh runs it on the core it builds. The game is DOOM_WAD,
# or the freedoom1.wad of vendor/starter; with neither it says so and passes,
# since the script has already held the core to its sha256.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SO=${1:?usage: $0 core.so}
WAD=${DOOM_WAD:-$ROOT/vendor/starter/Doom/freedoom1.wad}
IMAGE=zyperos-flycast2021
[ -f "$WAD" ] || { echo "  prboom: no WAD to play (DOOM_WAD), its states and what it leaves are not checked"; exit 0; }
sh "$ROOT/mk/core-init-leak-check.sh" "$SO" "$WAD"

W=$(mktemp -d "${TMPDIR:-/tmp}/prboom-check.XXXXXX")
# Ends 1 unless it reached DONE=1, also where bash 3.2 ends 0 (tools/exit-trap-check.py)
on_exit() {
	exit_rc=$?
	rm -rf "$W"
	[ "$exit_rc" != 0 ] || [ "${DONE-}" = 1 ] || { echo "$0: stopped before its end" >&2; exit_rc=1; }
	exit "$exit_rc"
}
trap on_exit EXIT
cp "$SO" "$W/core.so"
cp "$WAD" "$W/game.wad"
echo "a save state of $(basename "$SO") loaded at a game's start"
docker run --rm --platform linux/arm64 -v "$ROOT:/src:ro" -v "$W:/w" $IMAGE bash -c '
gcc -std=gnu11 -O1 -Wall -Wextra -Werror -I/src/diatom/src -o /w/check /src/tools/prboom-state-check.c -ldl &&
mkdir /w/out && /w/check /w/core.so /w/game.wad /w/out'
DONE=1
