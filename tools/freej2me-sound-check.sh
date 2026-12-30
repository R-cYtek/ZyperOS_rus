#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Substitute only device discovery. No host speaker or sound server.
set -eu
cd "$(dirname "$0")/.."
if ! command -v javac >/dev/null || ! command -v java >/dev/null; then
	echo 'freej2me-sound: skipped, no JDK'
	exit 0
fi
W=$(mktemp -d)
on_exit() {
	exit_rc=$?
	rm -rf "$W"
	[ "$exit_rc" != 0 ] || [ "${DONE-}" = 1 ] || { echo "$0: stopped before its end" >&2; exit_rc=1; }
	exit "$exit_rc"
}
trap on_exit EXIT
awk '/^diff --git / { take=0 }
     /^\+\+\+ b\/src\/org\/recompile\/mobile\/SoundRelay.java/ { take=1; next }
     take && /^\+/ && !/^\+import javax.sound.sampled.AudioSystem;/ { print substr($0, 2) }' \
     mk/patches/freej2me-plus-states.patch > "$W/SoundRelay.java"
javac -J-Djava.awt.headless=true -d "$W" "$W/SoundRelay.java" tools/freej2me-sound-check/RelayProbe.java
java -Djava.awt.headless=true -cp "$W" org.recompile.mobile.RelayProbe
DONE=1
