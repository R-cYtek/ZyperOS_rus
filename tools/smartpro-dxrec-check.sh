#!/bin/sh
# make check-smartpro-dxrec: the Smart Pro's DX delays found once per unit
# and kept on its card, as TrimUI's boot0 keeps its own (boot loader patch
# 0003, docs/devices/smartpro.md, "The scan, once per unit"). Its record
# code, dram_sun50i_a133_dxrec.h as the patch adds it, runs on the host with
# a made-up unit and card (tools/smartpro-dxrec-check.c), and again changed
# so it scans at every start, takes another unit's record, or does not scan
# again when the saved values fail the check, which has to fail. The card's
# driver has memory that early, in the patch and in the committed boot loader.
# The patch, the defconfig and the card's layout: the record on, only
# from the card, in a sector of the gap between the boot loader and the boot
# partition that the installer's update writes with the image's zeros, and
# none of it in the Brick's boot loader.
set -u
cd "$(dirname "$0")/.."
B=plastron/buildroot/board
P=$B/smartpro/u-boot/patches/0003-a133-dram-dx-record.patch
H=arch/arm/mach-sunxi/dram_sun50i_a133_dxrec.h
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
T=$(mktemp -d "${TMPDIR:-/tmp}/smartpro-dxrec.XXXXXX")
trap 'rm -rf "$T"' EXIT
CC=${CC:-cc}

# The new file's lines, as patch 0003 adds it
newfile() {
	awk -v f="$2" '
		$0 == "+++ b/" f { on = 1; next }
		on && /^@@ / { next }
		on && /^--- a\// { exit }
		on && /^\+/ { print substr($0, 2); next }
		on && /^$/ { print ""; next }
		on { exit }' "$1"
}

if [ ! -f "$P" ]; then
	bad "no boot loader patch 0003 (the DX record): $P"
	echo "smartpro-dxrec: $fails failed"
	exit 1
fi

# 1. The record's code on a made-up unit and card
mkdir -p "$T/rec"
newfile "$P" "$H" > "$T/rec/dram_sun50i_a133_dxrec.h"
if ! grep -q '^static unsigned long mctl_dx_init_saved' "$T/rec/dram_sun50i_a133_dxrec.h"; then
	bad "patch 0003 adds no $H with mctl_dx_init_saved()"
elif $CC -std=gnu11 -Wall -Wextra -Werror -O1 -g -I"$T/rec" -o "$T/check" tools/smartpro-dxrec-check.c 2> "$T/cc" &&
	"$T/check" > "$T/out"; then
	ok "the record: its format, and a scan on the first start only, saved values after ($(tail -1 "$T/out"))"
else
	bad "the record's code on the host:"; cat "$T/cc" "$T/out" 2> /dev/null | sed 's/^/       /'
fi

# 2. The check fails on a start that scans every time (patch 0002 alone), on
# a record that is not the unit's, on saved values that fail the check with
# no new scan (the configured values instead, as before my choice), and
# on a new scan that starts from the saved values, not the configured ones
mutate() {
	python3 - "$T/rec/dram_sun50i_a133_dxrec.h" "$1/dram_sun50i_a133_dxrec.h" "$2" "$3" <<'EOF'
import sys
src, dst, a, b = sys.argv[1:]
s = open(src).read()
if s.count(a) != 1:
    sys.exit(1)
open(dst, "w").write(s.replace(a, b))
EOF
}
for m in scan unit rescan from; do
	mkdir -p "$T/$m"
	case $m in
	scan) what='scans every time'
		mutate "$T/$m" 'if (state == DXREC_OK) {' 'if (0) {' ;;
	unit) what="takes another unit's record"
		mutate "$T/$m" 'return DXREC_UNIT;' ';' ;;
	rescan) what='does not scan again when the saved values fail the check'
		mutate "$T/$m" 'state = DXREC_FAILED;' \
			'return mctl_dx_init_configured(config, "the saved values failed the check");' ;;
	from) what='scans again from the saved values'
		mutate "$T/$m" '		p = para;
		*config = ranks;' '' ;;
	esac || { bad "the $m change does not apply to the record's code"; continue; }
	if $CC -std=gnu11 -w -O1 -I"$T/$m" -o "$T/check-$m" tools/smartpro-dxrec-check.c 2> /dev/null &&
		! "$T/check-$m" > /dev/null; then
		ok "the check fails on a start that $what"
	else
		bad "the check passes a start that $what"
	fi
done

# 3. The patch: on for the Smart Pro, needs the scan and SPL's legacy card
# driver, the start through mctl_dx_init_saved(), only from the card's
# 128 KiB, the card's own sector
grep -qx '+CONFIG_DRAM_SUNXI_A133_DX_RECORD=y' "$P" && grep -qx '+CONFIG_DRAM_SUNXI_A133_DX_RECORD_SECTOR=8191' "$P" &&
	grep -qx '+	depends on DRAM_SUNXI_A133_DX_SCAN && SPL_MMC && !SPL_DM_MMC' "$P" &&
	grep -qx '+	select SPL_MMC_WRITE' "$P" && grep -qx '+	select SPL_CRC32' "$P" &&
	ok "the defconfig turns the record on, on the scan and SPL's card driver with writes" ||
	bad "the Smart Pro's defconfig or Kconfig does not have the record as the scan's, sector 8191"
grep -q '^+	return mctl_dx_init_saved(&config);' "$P" &&
	grep -q '^+	    readb(&egon->boot_media) != SUNXI_BOOTED_FROM_MMC0_HIGH)' "$P" &&
	grep -q '^+	ulong lba = CONFIG_DRAM_SUNXI_A133_DX_RECORD_SECTOR;' "$P" &&
	grep -q '^+#include "dram_sun50i_a133_dxrec.h"' "$P" &&
	ok "SPL starts through the record, only from the card's 128 KiB, on the configured sector" ||
	bad "the DRAM driver does not start through mctl_dx_init_saved() from the card's 128 KiB"

# 3b. The card's driver has memory: dxrec_card() as the patch adds it, on
# SPL's own early allocator (common/malloc_simple.c: gd's malloc_base, limit
# and ptr) as spl_init() leaves it with SPL_STACK_R and
# SPL_SYS_MALLOC_SIMPLE, its limit 0, which mmc_create()'s calloc() fails on.
# Called twice, as a start that scans and saves does
mkdir -p "$T/card"
sed -n 's/^+//p' "$P" | awk '/^static void \*dxrec_card\(void\)/ { on = 1 } on { print } on && /^}/ { exit }' > "$T/card/dxrec_card.h"
cat > "$T/card/card.c" <<'EOF'
#include <stdio.h>
#include <string.h>
#define CONFIG_VAL(x) 0x2000
static struct { unsigned long malloc_base; unsigned int malloc_limit, malloc_ptr; } gdata, *gd = &gdata;
static char pool[0x2000], __bss_start[0x1c0], *const __bss_end = __bss_start + sizeof __bss_start;
struct mmc { char blk[0x218]; };
static struct mmc *card;
static void *spl_calloc(unsigned int n)
{
	unsigned int at = gd->malloc_ptr;

	if (at + n > gd->malloc_limit) return NULL;
	gd->malloc_ptr = (at + n + 7) & ~7u;
	return memset((char *)gd->malloc_base + at, 0, n);
}
static int mmc_initialize(void *bis) { (void)bis; card = spl_calloc(sizeof *card); return 0; }
static struct mmc *find_mmc_device(int n) { (void)n; return card; }
static int mmc_init(struct mmc *m) { (void)m; return 0; }
static void *mmc_get_blk_desc(struct mmc *m) { return m->blk; }
#include "dxrec_card.h"
int main(void)
{
	int i;

	gd->malloc_base = (unsigned long)pool;
	for (i = 0; i < 40; i++)
		if (dxrec_card() != (void *)pool) {
			printf("time %d: no card\n", i + 1);
			return 1;
		}
	return 0;
}
EOF
if $CC -std=gnu11 -w -I"$T/card" -o "$T/card/card" "$T/card/card.c" 2> "$T/cc" && "$T/card/card" > "$T/out"; then
	ok "the card's driver gets its memory before DRAM is set up: SPL's early pool has its size, empty each time"
else
	bad "the card is never found: mmc_create() has no memory while SPL's early pool has no size ($(cat "$T/cc" "$T/out" 2> /dev/null | head -1))"
fi

# 3c. The committed boot loader too: in its SPL (the eGON image's length), a
# store to gd's malloc_limit (x18 + 0xe0) beside spl_relocate_stack_gd()'s,
# which writes malloc_base with it (x18 + 0xd8) and comes after the DRAM
if python3 -I - $B/smartpro/bootloader/u-boot-sunxi-with-spl.bin <<'EOF'
import struct, sys
b = open(sys.argv[1], "rb").read()
n = struct.unpack_from("<I", b, 16)[0]
assert b[4:12] == b"eGON.BT0" and 0 < n <= len(b)
gd = 18 << 5
# str w, str x and stp w at [x18, #0xe0], any register stored
stores = ((0xb9000000 | 0xe0 // 4 << 10, 0xffffffe0), (0xf9000000 | 0xe0 // 8 << 10, 0xffffffe0),
          (0x29000000 | 0xe0 // 4 << 15, 0xffff83e0))
words = struct.unpack("<%dI" % (n // 4), b[:n // 4 * 4])
sys.exit(not any(w & m == v | gd for w in words for v, m in stores))
EOF
then
	ok "the committed boot loader gives SPL's early pool its size before DRAM is set up"
else
	bad "the committed boot loader never reads or saves the record, its card driver has no memory: make smartpro-bootloader"
fi

# 4. The sector: past the committed boot loader at 128 KiB, before the boot
# partition at 4 MiB, in the span an update writes (128 KiB to the root)
G=$B/smartpro/genimage.cfg
BIN=$B/smartpro/bootloader/u-boot-sunxi-with-spl.bin
uoff=$(awk '/partition u-boot/ { on = 1 } on && /offset/ { print $3; exit }' "$G")
boff=$(awk '/partition boot /  { on = 1 } on && /offset/ { print $3; exit }' "$G")
bytes() { case $1 in *K) echo $((${1%K} * 1024)) ;; *M) echo $((${1%M} * 1048576)) ;; *) echo "$1" ;; esac; }
end=$(( $(bytes "$uoff") + $(wc -c < "$BIN") ))
sec=8191
# The update's start is the installer's own fact for the Smart Pro, its
# row's boot_loader_at (installer/src-tauri/src/cards.rs), which its card
# layout above holds it to
skip=$(awk '/id: "smartpro",/ { on = 1 } on && /boot_loader_at:/ { print $2, $3, $4; exit }' installer/src-tauri/src/cards.rs)
if [ "$uoff" = 128K ] && [ "$boff" = 4M ] && [ $((sec * 512)) -ge "$end" ] && [ $(((sec + 1) * 512)) -le "$(bytes "$boff")" ] &&
	[ "$skip" = "128 * 1024," ]; then
	ok "sector $sec is in the gap: the boot loader ends at byte $end, the boot partition starts at 4 MiB"
else
	bad "sector $sec is not between the boot loader (128 KiB, $end) and the boot partition ($boff)"
fi

# 5. The Brick's boot loader: none of it
if grep -rq 'DX_RECORD\|dxrec' $B/brick/u-boot/patches/; then
	bad "the Brick's boot loader patches have the DX record"
else
	ok "the Brick's boot loader has no DX record"
fi

echo "smartpro-dxrec: $fails failed"
[ "$fails" = 0 ]
