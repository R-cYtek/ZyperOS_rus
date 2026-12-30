#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# A port's sound let go for a save state and taken back (plastron's zyperos-eq,
# zyrelay.c, in the chain sd/zyperos/eq-port.sh writes with ZYPEROS_RELAY),
# on this computer's alsa-lib over a stand-in for the Pixel 2's dmix that
# plays by the clock and holds what a dmix holds (tools/pcm-dmixlike.c):
#  - the chain with the relay opens at every rate and channel count a program
#    asks, with the periods and buffers it gets without the relay
#    (tools/eqchain-try.c, as tools/eqchain-check.sh asks it);
#  - a port that plays in each way programs play, let go three times, holds
#    nothing and plays nothing, and taken back plays at its rate, one
#    underrun a time (tools/portrelay-try.c);
#  - with no ZY_STATE_FDS the relay registers with nobody;
#  - and without ZYPEROS_RELAY the config has no relay in it.
#
#     sh tools/portrelay-check.sh          (check-portrelay)
#
# Needs Linux and alsa-lib's headers (pkg-config alsa); skips without them.
set -eu
REPO=$(cd "$(dirname "$0")/.." && pwd)
CC=${CC:-cc}
ALSA_CONF=${ALSA_CONF:-/usr/share/alsa/alsa.conf}
[ "$(uname -s)" = Linux ] || { echo "portrelay: skipped, no ALSA on this computer"; exit 0; }
pkg-config --exists alsa 2> /dev/null || { echo "portrelay: skipped, no alsa-lib headers (pkg-config alsa)"; exit 0; }
[ -f "$ALSA_CONF" ] || { echo "portrelay: skipped, no $ALSA_CONF"; exit 0; }
W=$(mktemp -d)
# Ends 1 unless it reached DONE=1, also where bash 3.2 ends 0 (tools/exit-trap-check.py)
on_exit() {
	exit_rc=$?
	rm -rf "$W"
	[ "$exit_rc" != 0 ] || [ "${DONE-}" = 1 ] || { echo "$0: stopped before its end" >&2; exit_rc=1; }
	exit "$exit_rc"
}
trap on_exit EXIT
P=$REPO/plastron/buildroot/package/zyperos-eq/src
eval "set -- $(sed -n 's/^ZYPEROS_EQ_RELAY_FLAGS = //p' "$P/../zyperos-eq.mk")"
$CC "$@" -Werror -o "$W/zyrelay.so" "$P/zyrelay.c" -lasound -ldl -lpthread
$CC -O2 -fPIC -shared -Wall -Wextra -I"$REPO/src" -o "$W/zyperos_eq.so" "$P/zyperos_eq.c" -lm
$CC -O2 -fPIC -DPIC -shared -Wall -Wextra -Werror -o "$W/dmixlike.so" "$REPO/tools/pcm-dmixlike.c" -lasound
$CC -O2 -Wall -Wextra -o "$W/chain" "$REPO/tools/eqchain-try.c" -lasound
$CC -O2 -Wall -Wextra -Werror -D_GNU_SOURCE -rdynamic -o "$W/try" "$REPO/tools/portrelay-try.c" -lasound -lm -lpthread
mkdir -p "$W/xdg/alsa"
cat > "$W/xdg/alsa/asoundrc" <<CONF
pcm_type.dmixlike { lib "$W/dmixlike.so" }
pcm.!default { type plug; slave.pcm "mixed" }
pcm.mixed { type dmixlike }
CONF
fails=0
fail() { echo "  FAIL $*"; fails=$((fails + 1)); }
sh "$REPO/sd/zyperos/eq-port.sh" mixed "$W/zyperos_eq.so" > "$W/plain.conf"
! grep -q relay "$W/plain.conf" || fail "a port with no save states has the relay in its chain"
ZYPEROS_RELAY=$W/zyrelay.so sh "$REPO/sd/zyperos/eq-port.sh" mixed "$W/zyperos_eq.so" > "$W/port.conf"
for c in plain port; do sh "$REPO/sd/zyperos/eq-port.sh" --after "$W/$c.conf" > "$W/$c.hook"; done
run() { # CHAIN PROGRAM...
	hook=$W/$1.hook; shift
	XDG_CONFIG_HOME=$W/xdg HOME=$W ZYPEROS_EQ_FILE=$W/none DMIXLIKE_CARD=$W/card \
		ALSA_CONFIG_PATH=$ALSA_CONF:$hook "$@" 2>> "$W/err"
}
echo "portrelay: the chain at the rates programs ask, without the relay and with it:"
run plain "$W/chain" chain > "$W/a" || fail "without it"
run port "$W/chain" chain > "$W/b" || fail "with it"
cat "$W/b"
cmp "$W/a" "$W/b" || fail "not the same with the relay"
echo "portrelay: let go and taken back:"
ZY_STATE_FDS=0,1 run port "$W/try" "$W/card" write sdl openal poll never || fails=$((fails + 1))
if run port "$W/try" "$W/card" write | grep -q "^    0 parts registered"; then
	echo "  PASS no ZY_STATE_FDS, nothing registered"
else
	fail "with no ZY_STATE_FDS it registered with the gate"
fi
if [ "$fails" != 0 ]; then
	sort "$W/err" | uniq -c | sort -rn | head -n 10 | sed 's/^/  said: /'
	echo "portrelay: FAILED"
	exit 1
fi
echo "ok: a port's sound lets go of the card for a save state and comes back"
sh "$REPO/tools/mixpcm-check.sh" "$W"
sh "$REPO/tools/freej2me-sound-check.sh"
DONE=1
