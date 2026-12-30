#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-loadertime: what a log pack says about the time before the
# kernel. The RG35XX SP's launcher writes the line the TrimUI handhelds'
# sincereset writes (src/device/startmarks.h, run here); the Brick's start
# script, which the Smart Pro runs and the Smart Pro S reads, prints U-Boot's
# own times (bootstage) and what the Smart Pro's card holds of its saved DX
# delays (dram_record), on a made-up card and device tree.
set -u
cd "$(dirname "$0")/.."
I=$PWD/plastron/buildroot/board/brick/rootfs-overlay/etc/init.d/brick
S=$PWD/plastron/buildroot/board/smartpros/rootfs-overlay/etc/init.d/smartpros
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
is() { [ "$2" = "$3" ] && ok "$1" || bad "$1: \"$2\", not \"$3\""; }
T=$(mktemp -d "${TMPDIR:-/tmp}/loadertime.XXXXXX")
trap 'rm -rf "$T"' EXIT

# 1. The RG35XX SP: 72 million ticks at 24 MHz are 3 s, 1 s of them Linux's
cat > "$T/m.c" <<'EOC'
#include "startmarks.h"
int main(int c, char **v) { (void)c; startmarks_write(v[1], 72000000ULL, 24000000ULL, 1.0); startmarks_write(v[2], 1, 0, 1.0); return 0; }
EOC
if ${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -Isrc/device -o "$T/m" "$T/m.c" 2> "$T/cc" && "$T/m" "$T/marks" "$T/none"; then
	is "the RG35XX SP's line is sincereset's, and the first frame" "$(tr '\n' '|' < "$T/marks")" \
		"timer 3.000 s since reset (24000000 Hz), kernel up 1.000 s, before the kernel 2.000 s|1.00 first frame|"
	is "a counter with no rate says no time before the kernel" "$(cat "$T/none")" "1.00 first frame"
else
	bad "src/device/startmarks.h does not build: $(head -1 "$T/cc")"
fi
grep -q 'printf("timer %.3f s since reset (%llu Hz), kernel up %.3f s, before the kernel %.3f s\\n"' \
	plastron/buildroot/package/brick-tools/src/sincereset.c &&
	ok "sincereset still writes that line" || bad "sincereset's line is another one now: src/device/startmarks.h has to match it"
grep -q 'startmarks_write("/tmp/boot-times", ticks, hz' src/device/rg35xxsp.c &&
	ok "the RG35XX SP writes it into /tmp/boot-times" || bad "src/device/rg35xxsp.c writes no time before the kernel into /tmp/boot-times"

# 2. U-Boot's times, from the Brick's script and from the Smart Pro S's
run() { sh -c 'BRICK_INIT_TEST=1; . "$0"; "$@"' "$I" "$@" 2>&1; }
mkdir -p "$T/bs/0" "$T/bs/1" "$T/bs/2"
printf 'board_init_f\0' > "$T/bs/0/name"; printf '\000\036\204\200' > "$T/bs/0/mark"
printf 'start_kernel\0' > "$T/bs/1/name"; printf '\000\045\221\021' > "$T/bs/1/mark"
printf 'dm_f\0' > "$T/bs/2/name"; printf '\000\000\000\011' > "$T/bs/2/accum"
is "U-Boot's stages in seconds from reset" "$(run bootstage "$T/bs" | tr '\n' '|')" \
	"uboot board_init_f 2.000000|uboot start_kernel 2.461969|"
is "no stages, no lines" "$(run bootstage "$T/no")" ""
grep -q '^	bootstage >> /tmp/boot-times$' "$S" && ! grep -q '^bootstage()' "$S" &&
	ok "the Smart Pro S's script uses the same one" || bad "the Smart Pro S's script has its own bootstage, or does not write it"
# After the splash has gone, never in the start's own way
late=$(awk '/mark "governor: ondemand"/ { on = 1 } on && /^	\) &$/ { exit } on { print }' "$I")
echo "$late" | grep -q 'bootstage >> /tmp/boot-times' && echo "$late" | grep -q 'dram_record /dev/mmcblk0 /proc/device-tree/dram >> /tmp/boot-times' &&
	ok "the Brick's script writes both after the first frame" || bad "the Brick's script does not write U-Boot's times and the DRAM record after the first frame"

# The most there can be: every record U-Boot has room for, its name longer
# than any, between the start's other lines. The log pack's report has the
# last line, which the marks' room (src/hwreport.h) once cut
most=$(cat plastron/buildroot/board/*/u-boot/patches/*.patch | sed -n 's/^+CONFIG_BOOTSTAGE_RECORD_COUNT=//p' | sort -n | tail -1)
is "U-Boot's records, at most" "$most" 60
i=0
while [ $i -lt 60 ]; do
	mkdir -p "$T/all/$i"
	printf 'a_stage_with_a_name_longer_than_any_there_is\0' > "$T/all/$i/name"; printf '\377\377\377\377' > "$T/all/$i/mark"
	i=$((i + 1))
done
{
	# The start's own marks, one of each line the scripts write, a panel's
	# name and a DRAM record as long as they come
	cat "$T/marks"
	grep -h -o 'mark ["a-z][^&|;]*' "$I" "$S" "${I%/*}/datapart" "${I%/*}/usbgadget" | sed 's/^mark /1234.56 /; s/\$panel/the longest name of a panel there is/; s/\$dram/1234 MHz, dram_tpr11 0x12345678, dram_tpr12 0x12345678/'
	echo "dram record: another boot loader's, not in use (dram_tpr11 0x1a141118, dram_tpr12 0x13141313)"
	run bootstage "$T/all"
	echo "1234.56 the last line"
} > "$T/full"
cat > "$T/r.c" <<'EOC'
#include "hwreport.h"
#include <stdio.h>
int main(int c, char **v)
{
	static hw_facts f; static char out[HWREPORT_ROOM];
	FILE *t = fopen(v[c - 1], "r");
	/* as src/device/hwfacts.h's hwf_text reads it */
	f.boot_times[fread(f.boot_times, 1, sizeof f.boot_times - 1, t)] = 0;
	f.closed_total = -1;
	hwreport_build(&f, out, sizeof out);
	fputs(out, stdout);
	return 0;
}
EOC
if ${CC:-cc} -std=gnu11 -D_GNU_SOURCE -Isrc -o "$T/r" "$T/r.c" src/hwreport.c src/klog.c 2> "$T/cc" && "$T/r" "$T/full" > "$T/report"; then
	is "a start with all of them is in the report to its last line, of $(wc -c < "$T/full" | tr -d ' ') bytes" "$(tail -1 "$T/report")" "  1234.56 the last line"
	is "  ...every one of U-Boot's" "$(grep -c '^  uboot a_stage_with_a_name_longer_than [0-9.]*$' "$T/report")" 60
else
	bad "src/hwreport.c does not build: $(grep -m1 -i 'error\|undefined' "$T/cc")"
fi

# 3. The Smart Pro's record: a card with a boot loader and sector 8191
mkdir -p "$T/dram"
printf '\000\000\003\030' > "$T/dram/dram_clk"
printf '\033\024\021\030' > "$T/dram/dram_tpr11"
printf '\023\024\023\023' > "$T/dram/dram_tpr12"
card() { # RECORD'S LOADER, TPR11, or MAGIC alone
	python3 -I - "$T/card" "$@" <<'EOP'
import struct, sys
out, magic, spl, tpr11 = sys.argv[1], *(int(x, 16) for x in sys.argv[2:])
b = bytearray(4 << 20)
struct.pack_into("<I", b, 131072 + 12, 0x11223344)
if magic:
    struct.pack_into("<13I", b, 8191 * 512, magic, 1, 1, 2, 3, 4, spl, 5, 792, tpr11, 0x13141313, 1024, 0)
open(out, "wb").write(b)
EOP
}
rec() { run dram_record "$T/card" "$T/dram"; }
card 0 0 0; is "an empty sector" "$(rec)" "dram record: none, this start scanned"
card 5844595a 11223344 1b141118; is "this loader's record with the values in use" "$(rec)" "dram record: this boot loader's, in use"
card 5844595a 55667788 1a141118; is "another loader's" "$(rec)" "dram record: another boot loader's, not in use (dram_tpr11 0x1a141118, dram_tpr12 0x13141313)"
card 12345678 0 0; is "a sector that is not ours" "$(rec)" "dram record: the sector is not a record (12345678)"
is "a card that does not read" "$(run dram_record "$T/nocard" "$T/dram")" "dram record: the card did not read"

echo "loadertime: $fails failed"
[ "$fails" = 0 ]
