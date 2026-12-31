#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-spl-start: each committed boot loader started on this computer,
# its own first stage run one instruction after the other on a made-up
# handheld (tools/spl-start.c says what is made up), until it hands over to the
# trusted firmware with U-Boot in memory. Twice in a row from a freshly written
# card, and on three kinds of DRAM. 1.1.3-rc.2's for the Smart Pro, which did
# not start on a real one, has to fail on all three.
#
# A boot loader that passes here can still fail on a real unit: this comes
# before a start on one from a freshly written card, and never in its place.
set -u
cd "$(dirname "$0")/.."
B=plastron/buildroot/board
# 1.1.3-rc.2's first stage for the Smart Pro, the first 48 KiB of its
# u-boot-sunxi-with-spl.bin: the sources are at the tag v1.1.3-rc.2
OLD=tools/fixtures/spl-start/smartpro-1.1.3-rc.2.spl
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
T=$(mktemp -d "${TMPDIR:-/tmp}/spl-start.XXXXXX")
trap 'rm -rf "$T"' EXIT
CC=${CC:-cc}

if ! $CC -std=gnu11 -Wall -Wextra -Werror -O2 -o "$T/run" tools/spl-start.c 2> "$T/cc"; then
	bad "tools/spl-start.c does not build:"; sed 's/^/       /' "$T/cc"
	echo "spl-start: $fails failed"
	exit 1
fi

kind() {
	case $1 in
	--ideal) echo 'a DRAM that is always right' ;;
	--strict) echo 'a DRAM that is off, and empty after, in each set up' ;;
	*) echo 'a DRAM with good and bad delays' ;;
	esac
}

# 1. Every committed boot loader for an Allwinner chip
ran=0
for f in "$B"/*/bootloader/*.bin; do
	b=${f#"$B"/}; b=${b%%/*}
	[ "$(dd if="$f" bs=1 skip=4 count=8 2> /dev/null | tr -d '\0')" = eGON.BT0 ] || continue
	# The Smart Pro S's A523 is another chip: what check-smartpros-boot reads
	# of its boot loader is all there is
	[ "$b" = smartpros ] && continue
	ran=$((ran + 1))
	for m in '' --ideal --strict; do
		if "$T/run" $m "$f" > "$T/out" 2>&1; then
			ok "$b's boot loader starts from a freshly written card, and again, on $(kind "$m")"
		else
			bad "$b's boot loader does not start on $(kind "$m"):"; sed 's/^/     /' "$T/out"
		fi
	done
	# And not where one lane reads and writes wrong at every delay: the two
	# errors once cancelled, and such a memory looked good
	if "$T/run" --dead-lane 0 "$f" > "$T/out" 2>&1; then
		bad "$b's boot loader starts on a DRAM with a lane where no delay works"
	elif [ "$(grep -c '^  FAIL the .* start' "$T/out")" = 2 ]; then
		ok "$b's does not start on a DRAM with a lane where no delay works"
	else
		bad "$b's boot loader did not run on a DRAM with a dead lane:"; sed 's/^/     /' "$T/out"
	fi
done
[ "$ran" -ge 3 ] || bad "only $ran boot loaders ran: the Brick's, the Smart Pro's and the RG35XX SP's are to"

# 2. The one that did not start, with the U-Boot of today's behind it
SP=$B/smartpro/bootloader/u-boot-sunxi-with-spl.bin
{ cat "$OLD"; tail -c +"$(($(wc -c < "$OLD") + 1))" "$SP"; } > "$T/old.bin"
for m in '' --ideal --strict; do
	if "$T/run" $m "$T/old.bin" > "$T/out" 2>&1; then
		bad "1.1.3-rc.2's boot loader for the Smart Pro starts here on $(kind "$m"), and on a real one it did not"
	elif [ "$(grep -c '^  FAIL the .* start' "$T/out")" = 2 ]; then
		ok "1.1.3-rc.2's for the Smart Pro does not, on $(kind "$m") ($(sed -n 's/.*written card: \(.*\) ([0-9]* million.*/\1/p' "$T/out"))"
	else
		bad "1.1.3-rc.2's for the Smart Pro did not run:"; sed 's/^/     /' "$T/out"
	fi
done

# 3. A good first stage with half of U-Boot on the card is no start either
head -c 300000 "$SP" > "$T/half.bin"
if "$T/run" "$T/half.bin" > "$T/out" 2>&1; then
	bad "a card with half of U-Boot starts here"
elif grep -q 'FAIL the first start' "$T/out"; then
	ok "a card with half of U-Boot does not start"
else
	bad "a card with half of U-Boot did not run:"; sed 's/^/     /' "$T/out"
fi

echo "spl-start: $fails failed"
[ "$fails" = 0 ]
