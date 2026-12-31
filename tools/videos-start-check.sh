#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The videos at a start (DESIGN.md 11.93), through the real launcher, headless
# on this machine: its own loop, not a shot, since Videos/ is read after the
# first frame, by the saved library's check.
#
#   1. no kept list: Videos/ is read for the shelf, and the list written;
#   2. a start from the list: the shelf has its videos, Videos/ is not read
#      for it, and the read after the frame finds nothing new;
#   3. a film and an episode added between starts: the shelf comes up with the
#      list's, and is built again with the new ones;
#   4. the next start has them at once;
#   5. Videos/ taken away: the shelf still comes up with the list's, which is
#      what says that the folder was not read, and then they go. MP4 stays on
#      Home with nothing in it (docs/guide.md, MP4), so the read that finds
#      none is followed by an empty shelf;
#   6. Videos/ back, the list empty: read for the shelf, so that a card with
#      videos never shows none.
#
# The private card tree has no network, user files or real videos.
set -u

D=build-native/videos-start
BIN=build-native/zyperos

if ! pkg-config --exists sdl2 SDL2_image SDL2_ttf 2>/dev/null; then
	echo "skipped: no SDL2 here to build the launcher with"
	exit 0
fi
if [ ! -x "$BIN" ]; then
	echo "FAIL no $BIN: make native first" >&2
	exit 1
fi

rm -rf "$D"
mkdir -p "$D/root" "$D/Roms/NES" "$D/userdata" "$D/shared" "$D/Videos/TV/Night Ferry/Season 1" || exit 1
cp config/systems.cfg "$D/root/systems.cfg" || exit 1
: > "$D/Roms/NES/Contra.nes"
: > "$D/Videos/Paper Boats.mp4"
: > "$D/Videos/TV/Night Ferry/Season 1/Night Ferry - S01E01 - Low Tide.mp4"

run_env() {
	ZYPEROS_HEADLESS=1 SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software \
	ZYPEROS_ROOT="$D/root" ZYPEROS_CARD="$D" ZYPEROS_ROMS="$D/Roms" \
	ZYPEROS_USERDATA="$D/userdata" ZYPEROS_SHARED="$D/shared" ZYPEROS_WEB="$D" \
	ZYPEROS_FONT=design/fonts/menu.ttf "$@"
}

# The tutorial would wait for buttons before the shelf
run_env "$BIN" --set tour.done=1 > "$D/set.log" 2>&1 || { echo "FAIL --set tour.done"; cat "$D/set.log"; exit 1; }

fails=0
ok() { echo "  ok: $1"; }
bad() { echo "  FAIL $1 (see $D/start$n.log)"; fails=$((fails + 1)); }
say() { if [ "$1" -eq 0 ]; then ok "$2"; else bad "$2"; fi; }

# One start, until the check has said the last line it has to say (or 20 s),
# then a SIGTERM, as launch.sh's stop is
start() { # NUMBER, the line that ends it
	n=$1
	run_env "$BIN" > "$D/start$n.log" 2>&1 &
	pid=$!
	t=0
	while [ $t -lt 200 ] && ! grep -q "$2" "$D/start$n.log"; do
		kill -0 $pid 2>/dev/null || break
		sleep 0.1
		t=$((t + 1))
	done
	kill -TERM $pid 2>/dev/null
	wait $pid 2>/dev/null
}

has() { grep -q "$1" "$D/start$n.log"; }
# What each scan of the start said of MP4's shelf, in order: "2 videos, 2 tracks"
shelves() { sed -n 's/^scan: MP4 .* books, \(.*\)$/\1/p; s/^scan: MP4 .* no music.*/none/p' "$D/start$n.log" | tr '\n' ';'; }
is() { [ "$(shelves)" = "$1" ]; r=$?; say $r "$2"; [ $r -eq 0 ] || echo "       the shelves: $(shelves)"; }

SAME="saved library: the card is as the shelves show it"
STILL="saved library: still on"

echo "a start with no list"
start 1 "$SAME"
has "videos: Videos/ read for the shelf in "; say $? "Videos/ is read for the shelf"
is "2 videos, 2 tracks;" "a film and a show"
[ -s "$D/userdata/saved-videos" ]; say $? "the list is written"

echo "a start from the list"
start 2 "$SAME"
has "videos: 2 from the last read, Videos/ not read"; say $? "the shelf is the list's"
is "2 videos, 2 tracks;" "the same two, built once"
has "videos: Videos/ read after the first frame in .* as the shelf shows them"; say $? "and read after the first frame"

echo "a film and an episode added"
: > "$D/Videos/Quiet Harbor.mp4"
: > "$D/Videos/TV/Night Ferry/Season 1/Night Ferry - S01E02 - The Rope Locker.mp4"
start 3 "$STILL"
has "saved library: the card changed (Videos)"; say $? "the read finds them"
is "2 videos, 2 tracks;3 videos, 4 tracks;" "the list's first, and then with the new ones"

start 4 "$SAME"
is "3 videos, 4 tracks;" "the next start has them at once"

echo "Videos/ taken away"
mv "$D/Videos" "$D/away" || exit 1
start 5 "$STILL"
is "3 videos, 4 tracks;none;0 videos, 0 tracks;" "the list's first, with no folder to read, and then an empty shelf"

echo "Videos/ back, with the list empty"
mv "$D/away" "$D/Videos" || exit 1
start 6 "$SAME"
is "3 videos, 4 tracks;" "a filled folder never shows as empty"

if [ $fails -ne 0 ]; then
	echo "videos-start: $fails failed"
	exit 1
fi
rm -rf "$D"
echo "videos-start: ok"
