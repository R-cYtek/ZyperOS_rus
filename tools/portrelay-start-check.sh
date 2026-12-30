#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# A port with save states asks for the relay in its sound (sd/zyperos/launch.sh's
# run_port, ZYPEROS_RELAY for eq-port.sh and bt-alsa.sh), and no other port does:
# the lines that read the launcher's hand-over, cut out and run over a stand-in
# for the image's helper, and their place, before any sound is chosen.
#
#     sh tools/portrelay-start-check.sh [LAUNCH.SH]          (check-portstates)
set -eu
L=${1:-$(cd "$(dirname "$0")/.." && pwd)/sd/zyperos/launch.sh}
W=$(mktemp -d)
# Ends 1 unless it reached DONE=1, also where bash 3.2 ends 0 (tools/exit-trap-check.py)
on_exit() {
	exit_rc=$?
	rm -rf "$W"
	[ "$exit_rc" != 0 ] || [ "${DONE-}" = 1 ] || { echo "$0: stopped before its end" >&2; exit_rc=1; }
	exit "$exit_rc"
}
trap on_exit EXIT
fails=0
fail() { echo "  FAIL $*"; fails=$((fails + 1)); }
at() { grep -n "$1" "$L" | head -n 1 | cut -d: -f1; }
from=$(at '^	local stem= resume= taken= back=$'); to=$(at 'export ZYPEROS_RELAY=1$')
[ -n "$from" ] && [ -n "$to" ] && [ "$from" -lt "$to" ] || { echo "  FAIL run_port asks for no relay"; exit 1; }
for use in 'if bt_port_sound "\$7"' 'if port_chain "\$into"'; do
	n=$(at "$use")
	[ -n "$n" ] && [ "$to" -lt "$n" ] || fail "the sound is chosen before the relay is asked for: $use"
done
{
	echo 'PORT_STATES_FILE=$W/hand; f() {'
	sed -n "${from},${to}p" "$L" | sed "s,/usr/lib/zyperos/portstate,\$W/helper,g; s,/run/zyperos,\$W/run,g"
	echo 'sh -c "echo \"\${ZYPEROS_RELAY:-none}\""; }; f "$@"; [ -z "${ZYPEROS_RELAY:-}" ] || echo "left behind"'
} > "$W/f.sh"
ask() { # WHAT WANT ARGS...: the hand-over and the helper as they are now
	what=$1 want=$2; shift 2
	said=$(W=$W sh -eu "$W/f.sh" "$@")
	[ "$said" = "$want" ] && echo "  ok: $what: $said" || fail "$what: \"$said\", not \"$want\""
}
hand() { printf '%s\n\n\n\n\n' "$W/states/Port" > "$W/hand"; }
hand; ask "a hand-over, and an image with no helper" none /card/Port.sh ""
printf '#!/bin/sh\n' > "$W/helper"; chmod 755 "$W/helper"
ask "a port with no save states" none /card/Port.sh ""
hand; ask "an emulator's game" none /card/emu.sh /card/game
hand; ask "a port with save states" 1 /card/Port.sh ""
[ "$fails" = 0 ] || { echo "portrelay-start: FAILED"; exit 1; }
echo "ok: a port with save states, and no other, plays through the relay"
DONE=1
