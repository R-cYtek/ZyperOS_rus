#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-xferway: File Transfer's way in and heading (src/xfer_screen.c,
# xs_way_set and hare_head; DESIGN.md 11.35): over the USB cable zyperos.local
# first and the address under it or beside the PIN, over Wi-Fi the other way
# round. The address is never missing over the cable: Windows does not always
# resolve the name there (Discord, 2026-11-23), while the address works on
# every computer.
#
# Read off the real launcher's shots (--hare-steps) through the lines it
# says it drew ("fit: drawn: ...", the host build's I18N_PSEUDO): the one is
# drawn right after the other, but for the single digits and marks a tabular
# address is drawn in. The way in writes the cable's name with
# http://, the heading bare, as Wi-Fi's. With no name the address is alone.
# The name is zyperos.local on both, never the handheld's own
# (pixel2-4f2a.local, src/mdns.h). The cable's address is the handheld's own
# (src/cableid.h), desk mode's from its test serial: a Pixel 2 at 10.42.99.45
# (tools/cableid-check.c holds the scheme).
# And no Flash Drive in the legend, B "Close" alone: on a port that is a host
# by default File Transfer asks Web Portal or Flash Drive in the way in's
# place once the computer has the link (src/usbport.h, usbport_xfer_ask;
# make check-usbmode walks it as the R36S), where a Y key used to offer it.
# Needs the launcher built, which needs SDL2, and skips cleanly without it.
set -u
CABLE=10.42.99.45
OWN=pixel2-4f2a.local
NAME=zyperos.local

BIN=build-native/zyperos
D=build-native/xferway-card

if ! pkg-config --exists sdl2 SDL2_image SDL2_ttf 2>/dev/null; then
	echo "skipped: no SDL2 here to build the launcher with"
	exit 0
fi
if [ ! -x "$BIN" ]; then
	echo "FAIL no $BIN: make native first" >&2
	exit 1
fi
rm -rf "$D"
mkdir -p "$D/root" "$D/Roms" "$D/userdata" "$D/shared" || exit 1
cp config/systems.cfg "$D/root/systems.cfg" || exit 1

drawn() {
	ZYPEROS_HEADLESS=1 SDL_VIDEODRIVER=dummy SDL_RENDER_DRIVER=software \
	ZYPEROS_ROOT="$D/root" ZYPEROS_CARD="$D" ZYPEROS_ROMS="$D/Roms" \
	ZYPEROS_USERDATA="$D/userdata" ZYPEROS_SHARED="$D/shared" ZYPEROS_WEB="$D" \
	ZYPEROS_FONT=design/fonts/menu.ttf "$BIN" --device pixel2 --shot "$D/shot.png" --hare-steps "$@" 2>&1 |
		sed -n 's/^fit: drawn: //p' | grep -v '^.$'
}

fails=0
# want WHAT FIRST SECOND WAY STATE [noname]: FIRST is drawn, then SECOND right
# after it (empty: nothing of the name drawn at all)
want() {
	what=$1
	first=$2
	second=$3
	shift 3
	lines=$(drawn "$@")
	a=$(printf '%s\n' "$lines" | grep -n -F -x "$first" | head -n 1 | cut -d: -f1)
	if [ -z "$a" ]; then
		echo "  FAIL $what: \"$first\" never drawn"
		fails=$((fails + 1))
		return
	fi
	if [ -n "$second" ]; then
		got=$(printf '%s\n' "$lines" | sed -n "$((a + 1))p")
		if [ "$got" != "$second" ]; then
			echo "  FAIL $what: after \"$first\" came \"$got\", not \"$second\""
			fails=$((fails + 1))
			return
		fi
	elif printf '%s\n' "$lines" | grep -q -F "$NAME"; then
		echo "  FAIL $what: the name drawn with no name to show"
		fails=$((fails + 1))
		return
	fi
	if printf '%s\n' "$lines" | grep -q -F "$OWN"; then
		echo "  FAIL $what: the own name drawn"
		fails=$((fails + 1))
		return
	fi
	echo "  ok   $what"
}

echo "the way in"
want "USB: http://$NAME, then its own address" "http://$NAME" "$CABLE" usb browser
want "USB, a browser with the page: the same" "http://$NAME" "$CABLE" usb pin
want "USB with no name: the address alone" "$CABLE" "" usb browser noname
want "Wi-Fi: the address, then $NAME" "192.168.1.42" "$NAME" wifi browser
want "Wi-Fi, a browser with the page: the same" "192.168.1.42" "$NAME" wifi pin
want "Wi-Fi with no name: the address alone" "192.168.1.42" "" wifi browser noname
want "Wi-Fi with Private Network keeps the name" "192.168.1.42" "$NAME" wifi browser --hare-away 100.124.255.248
lines=$(drawn wifi browser --hare-away 100.124.255.248)
if ! printf '%s\n' "$lines" | grep -F '100.124.255.248' >/dev/null; then
	echo "  FAIL Private Network lost its address"
	fails=$((fails + 1))
fi
echo "the heading, while a step stalls"
want "USB: $NAME over the PIN and the address" "$NAME" "PIN 4071 · $CABLE" usb noaddress
want "Wi-Fi: the address over the PIN and $NAME" "192.168.1.42" "PIN 4071 · $NAME" wifi noaddress

# says WHAT YES NO WAY STATE: the line YES is drawn, and NO is not
says() {
	what=$1
	yes=$2
	no=$3
	shift 3
	lines=$(drawn "$@")
	if ! printf '%s\n' "$lines" | grep -q -F -x "$yes"; then
		echo "  FAIL $what: \"$yes\" never drawn"
		fails=$((fails + 1))
	elif printf '%s\n' "$lines" | grep -q -F "$no"; then
		echo "  FAIL $what: \"$no\" drawn"
		fails=$((fails + 1))
	else
		echo "  ok   $what"
	fi
}

echo "what the page says"
says "Wi-Fi just gone: no code to wait at" "Wi-Fi went away" "Waiting for your phone" wifi gone
says "Wi-Fi gone: nothing to scan" "Connect to Wi-Fi first." "Scan the code" wifi unplugged
says "Wi-Fi gone: no address of another network" "Wi-Fi went away" "100.124" wifi gone --hare-away 100.124.255.248
says "a phone's cable just out" "Cable unplugged" "Waiting for your phone" phone gone
says "a phone's cable out: no browser to go to" "Cable unplugged" "in the phone's browser" phone unplugged
says "a phone's cable out: nothing to scan" "Cable unplugged" "Scan the code" phone unplugged
says "a browser with the page: its PIN is waited for" "PIN · Waiting" "Waiting for your phone" wifi pin
says "a phone's browser with the page: the same" "PIN · Waiting" "Waiting for your phone" phone pin

# key WHAT 1|0 WAY STATE [options]: "Flash Drive" drawn (1) and before
# "Close", or not drawn at all (0)
key() {
	what=$1
	want=$2
	shift 2
	lines=$(drawn "$@")
	f=$(printf '%s\n' "$lines" | grep -n -F -x "Flash Drive" | head -n 1 | cut -d: -f1)
	c=$(printf '%s\n' "$lines" | grep -n -F -x "Close" | head -n 1 | cut -d: -f1)
	if [ -z "$c" ]; then
		echo "  FAIL $what: no \"Close\" in the legend"
		fails=$((fails + 1))
	elif [ "$want" = 1 ] && { [ -z "$f" ] || [ "$f" -gt "$c" ]; }; then
		echo "  FAIL $what: \"Flash Drive\" not drawn before \"Close\""
		fails=$((fails + 1))
	elif [ "$want" = 0 ] && [ -n "$f" ]; then
		echo "  FAIL $what: \"Flash Drive\" drawn"
		fails=$((fails + 1))
	else
		echo "  ok   $what"
	fi
}

echo "No Flash Drive key"
key "USB, the loading bar: B Close alone" 0 usb taking
key "USB, the way in: the same" 0 usb browser
key "USB, a stalled step's hint: the same" 0 usb noaddress
key "Wi-Fi: the same" 0 wifi browser

rm -rf "$D"
[ "$fails" = 0 ] && echo "ok: over the cable zyperos.local first and the address second, over Wi-Fi the address first; no Flash Drive key in the legend" && exit 0
exit 1
