#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-loopback: every handheld's image brings the loopback up at its
# start, 127.0.0.1, where Sync's Syncthing serves its API to ZyperOS alone
# (src/syncd.c: STGUIADDRESS=http://127.0.0.1:...). Buildroot's own
# S40network does it (ifup -a; ifupdown-scripts' /etc/network/interfaces,
# "auto lo"), which rcS runs. The inittab an image's overlays end with runs
# rcS, or runs S40network itself before ZyperOS starts (the Brick's, the
# Smart Pro's and the Smart Pro S's, which run no rcS): without either, lo
# stays down and Syncthing quits at every start ("listen tcp 127.0.0.1:8384:
# bind: cannot assign requested address", a Brick Hammer on 1.1.2-rc.2).
# And no defconfig turns ifupdown-scripts off, which would take S40network
# and its lo with it.
set -u
cd "$(dirname "$0")/.."
PLASTRON_BOARDS=plastron/buildroot/board
. plastron/scripts/flavor.sh
. tools/kernelcfg.sh
P=plastron/buildroot
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }

# The last value a list of Buildroot configs gives KEY
last_of() {
	_k=$1
	shift
	cat "$@" | sed -n "s/^$_k=\"\(.*\)\"$/\1/p" | tail -n 1 | sed "s#\$(BR2_EXTERNAL_PX2_PATH)#$P#g"
}

echo "each handheld's image brings the loopback up before ZyperOS starts Sync"
seen=
for name in $(kernel_handhelds); do
	img=$(handheld_image "$name")
	case " $seen " in *" $img "*) continue ;; esac
	seen="$seen $img"
	fl=$(flavor_of_device "$img")
	[ "$(printf '%s\n' "$fl" | grep -c .)" = 1 ] || { bad "$img: not one flavor says DEVICE=$img"; continue; }
	configs=$P/configs/$(flavor_get "$fl" DEFCONFIG)
	for f in $(flavor_get "$fl" FRAGMENTS); do configs="$configs $P/board/$f"; done
	# shellcheck disable=SC2086
	if cat $configs | grep -q -E '^(# BR2_PACKAGE_IFUPDOWN_SCRIPTS is not set|BR2_PACKAGE_IFUPDOWN_SCRIPTS=n)'; then
		bad "$img's configs turn ifupdown-scripts off: no S40network, no lo"
		continue
	fi
	# shellcheck disable=SC2086
	overlays=$(last_of BR2_ROOTFS_OVERLAY $configs)
	tab=
	for o in $overlays; do
		[ -f "$o/etc/inittab" ] && tab=$o/etc/inittab
	done
	if [ -z "$tab" ]; then
		bad "$img: none of its overlays ($overlays) has an inittab"
	elif grep -q '^::sysinit:/etc/init.d/rcS$' "$tab"; then
		ok "$img's inittab (${tab#"$P"/}) runs rcS, and S40network with it"
	elif awk '$0 == "::sysinit:/etc/init.d/S40network start" && !z { s = NR }
	          $0 == "::sysinit:/etc/init.d/zyperos start" { z = NR }
	          END { exit !(s && (!z || s < z)) }' "$tab"; then
		ok "$img's inittab (${tab#"$P"/}) runs no rcS, and S40network before ZyperOS"
	else
		bad "$img's inittab (${tab#"$P"/}) runs no rcS and no /etc/init.d/S40network start before /etc/init.d/zyperos start: lo stays down"
	fi
done
[ -n "$seen" ] || bad "no handheld found"

if [ "$fails" -gt 0 ]; then
	echo "loopback-check: $fails failed"
	exit 1
fi
echo "loopback-check: all held"
