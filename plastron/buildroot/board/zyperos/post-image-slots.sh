#!/bin/sh
# The A/B card (ZyperOS's docs/updates.md, layer 2), for every board's
# post-image.sh: boot.scr from the board's prelude, bootstate.cmd (which slot
# boots, the same on every board) and the board's own load and boot (TAIL,
# boot-slots.cmd's by default: the Pixel 2's and QEMU's), the first
# bootstate.txt (slot a, the image's system version), then genimage, the
# boot partition's room for both slots and the image's closed files
# (boot-room.py), then on an MBR table root B moved to partition 4.
#
#   post-image-slots.sh BOARD_DIR [TAIL [ROOT]]
#
# ROOT is genimage.cfg's name for root A's partition (rootfs), whose size is
# the slot's. On MBR, genimage numbers partitions in the order they are
# written, so root B, the third it writes, is moved to the table's fourth
# entry afterwards: the games partition the first boot adds
# (/etc/init.d/datapart) stays partition 3, as every card before the slots has
# it, and starts after root B. A GPT board (the Brick) writes root B fourth,
# after its state partition, and leaves the games partition the fifth.
set -eu
BOARD_DIR=$1
TAIL=${2:-$(dirname "$0")/boot-slots.cmd}
ROOT=${3:-rootfs}
COMMON=$(dirname "$0")

# Made here on every build, never kept from an earlier one: the output folder
# is shared, and a boot.scr left by a build of another layout (this one's in
# a build without slots, or the other way round) boots nothing (2026-11-06:
# a Pixel hung at boot on exactly that)
rm -f "$BINARIES_DIR/boot.cmd" "$BINARIES_DIR/boot.scr"
# A slot that does not start is tried again, then the other slot, then the
# handheld turns off (the prelude's zy_off): the board's part goes into the
# loop of start-tries.cmd and start-refused.cmd
grep -q '^setenv zy_off ' "$BOARD_DIR/boot-prelude.cmd" || {
	echo "post-image-slots: $BOARD_DIR/boot-prelude.cmd does not say how the handheld turns off (zy_off)" >&2
	exit 1
}
cat "$BOARD_DIR/boot-prelude.cmd" "$COMMON/bootstate.cmd" "$COMMON/start-tries.cmd" "$TAIL" \
	"$COMMON/start-refused.cmd" > "$BINARIES_DIR/boot.cmd"
"$HOST_DIR/bin/mkimage" -A arm64 -O linux -T script -C none -n "ZyperOS A/B" \
	-d "$BINARIES_DIR/boot.cmd" "$BINARIES_DIR/boot.scr" > /dev/null

# The root against its slot, before anything is written: the slot's size is
# genimage.cfg's for the rootfs partition, and a card keeps the size it was
# laid out with, so a root that outgrows it needs a decision (a bigger slot
# means a fresh install), not a build that fails deep in genimage
SLOT=$(awk -v p="$ROOT" '$1 == "partition" && $2 == p { in_root = 1 } in_root && /size *=/ { print $3; exit }' \
	"$BOARD_DIR/genimage.cfg")
case $SLOT in
*M) SLOT_BYTES=$(( ${SLOT%M} * 1048576 )) ;;
*) echo "post-image-slots: no size for the $ROOT partition in $BOARD_DIR/genimage.cfg" >&2; exit 1 ;;
esac
ROOT_BYTES=$(stat -c %s "$BINARIES_DIR/rootfs.squashfs")
if [ "$ROOT_BYTES" -gt "$SLOT_BYTES" ]; then
	echo "post-image-slots: rootfs.squashfs is $(( ROOT_BYTES / 1048576 )) MB, and a system slot holds" \
		"$SLOT ($BOARD_DIR/genimage.cfg). Make the root smaller, or the slots bigger, which every" \
		"card then needs a fresh install for (ZyperOS's docs/updates.md)" >&2
	exit 1
fi
echo "post-image-slots: rootfs.squashfs $(( ROOT_BYTES / 1048576 )) MB of the $SLOT slot" \
	"($(( ROOT_BYTES * 100 / SLOT_BYTES ))%)"

# Every driver this kernel has as a module, and every one a program or a start
# script loads by name, is in the root, and the kernel is the one they were
# built with (scripts/image-modules-check.py): a root without one says nothing
# until a player plugs the adapter or the headphones in
python3 -I "$COMMON/../../../scripts/image-modules-check.py" --target "$TARGET_DIR" --build "$BUILD_DIR" \
	--images "$BINARIES_DIR" --br-config "$BR2_CONFIG"

# An image that carries the second 32-bit world (gl32 in the place of Mesa,
# package/lib32's BR2_PACKAGE_LIB32_GL32) stops well before its slot is
# full (460 MiB of the 512 MiB): a later release's parts come into this root
# too, and a card keeps its slots' size. The limit is a decision, not a measure: when
# this stops a build, the numbers go to whoever decides, and the limit is
# not raised here. What the 32-bit libraries take is said either way, since
# it is the number that decision needs.
# In MiB (1,048,576 bytes), the unit of genimage.cfg's 512M slot; not decimal MB
GL32_ROOT_MIB=460
ROOT_WARN_MIB=490
if grep -q '^BR2_PACKAGE_LIB32_GL32=y' "${BR2_CONFIG:-/dev/null}" 2> /dev/null; then
	ROOT_WARN_MIB=455
	LIB32_KB=$(du -sk "$TARGET_DIR/usr/lib32" 2> /dev/null | cut -f1)
	echo "post-image-slots: the 32-bit libraries (/usr/lib32) are $(( ${LIB32_KB:-0} / 1024 )) MiB before the root is packed"
	if [ "$ROOT_BYTES" -gt $(( GL32_ROOT_MIB * 1048576 )) ]; then
		echo "post-image-slots: rootfs.squashfs is $(( ROOT_BYTES / 1048576 )) MiB with the 32-bit libraries" \
			"($(( ${LIB32_KB:-0} / 1024 )) MiB unpacked), over the $GL32_ROOT_MIB MiB an image with them may take" \
			"of its $SLOT slot. No image is made: this needs a decision" >&2
		exit 1
	fi
fi

# Some images share a board directory. Read the device from the root.
ROOT_DEVICE=
if [ -f "$TARGET_DIR/etc/zyperos/system" ]; then
	ROOT_DEVICE=$(sed -n 's/^device //p' "$TARGET_DIR/etc/zyperos/system")
fi
# The 1.1.3-rc.2 log gives whole MiB only. Keep the byte count for next time.
PREV_MIB=$(awk -v device="$ROOT_DEVICE" '$1 == device { print $2 }' <<'BASELINES'
r36s 486
pixel2 481
g350 480
rg35xxsp 456
brick 451
smartpro 450
smartpros 452
BASELINES
)
PREV_MIB=${PREV_MIB:-unknown}
CHANGE=unknown
if [ "$PREV_MIB" != unknown ]; then
	CHANGE=$(printf '%+d' "$(( ROOT_BYTES / 1048576 - PREV_MIB ))")
fi
echo "post-image-slots: ${ROOT_DEVICE:-unknown} root $ROOT_BYTES bytes," \
	"1.1.3-rc.2 $PREV_MIB whole MiB, change $CHANGE whole MiB"
if [ "$ROOT_BYTES" -ge $(( ROOT_WARN_MIB * 1048576 )) ]; then
	echo "post-image-slots: warning: ${ROOT_DEVICE:-unknown} root reached the $ROOT_WARN_MIB MiB warning level" >&2
fi

VERSION=$(sed -n 's/^version //p' "$TARGET_DIR/etc/zyperos/system" 2>/dev/null || true)
printf 'slot=a\ntrial=0\ntry=0\nfell=-\na=%s\nb=-\n' "${VERSION:--}" > "$BINARIES_DIR/bootstate.txt"

# Root B's content on a new card: the free games it comes with (ZyperOS's
# mk/starter.sh), which its first start copies onto the games partition
# (zyperos.init). Nothing boots from it, bootstate's b=- says it holds no
# system, and the first System Update writes over it, so no update carries
# the games. Not compressed: the slot has the room, and the released image's
# xz packs plain files better than packed ones.
# Its header still names a compressor, and a kernel refuses the mount for one
# it was built without: LZ4, the root's own (BR2_TARGET_ROOTFS_SQUASHFS4_LZ4),
# which every board's kernel has; mksquashfs's own choice, zlib, QEMU's has
# not.
STARTER=$(mktemp -d)
VENDOR_DIR=${ZYPEROS_VENDOR_DIR:-/zyperos-vendor} sh "${ZYPEROS_SRC_DIR:-/zyperos}/mk/starter.sh" "$STARTER/games"
find "$STARTER/games" -exec touch -h -d "@${SOURCE_DATE_EPOCH:-1791936000}" {} +
rm -f "$BINARIES_DIR/starter.squashfs"
SOURCE_DATE_EPOCH=${SOURCE_DATE_EPOCH:-1791936000} "$HOST_DIR/bin/mksquashfs" "$STARTER/games" \
	"$BINARIES_DIR/starter.squashfs" -noappend -all-root -no-progress -quiet \
	-comp lz4 -noI -noD -noF -noX
rm -r "$STARTER"
echo "post-image-slots: starter.squashfs $(( $(stat -c %s "$BINARIES_DIR/starter.squashfs") / 1048576 )) MB in root B"

support/scripts/genimage.sh -c "$BOARD_DIR/genimage.cfg"

# The boot partition as written: the boot.scr just made, a script for the
# slots, and slot a's kernel where it looks
fail() { echo "post-image-slots: boot.vfat $*" >&2; exit 1; }
"$HOST_DIR/bin/mcopy" -n -o -i "$BINARIES_DIR/boot.vfat" ::boot.scr "$BINARIES_DIR/boot.scr.check" ||
	fail "has no boot.scr"
cmp -s "$BINARIES_DIR/boot.scr" "$BINARIES_DIR/boot.scr.check" || fail "has another boot.scr than this build's"
rm -f "$BINARIES_DIR/boot.scr.check"
tail -c +65 "$BINARIES_DIR/boot.scr" | grep -aq 'load .*/${slot}/Image' || fail "boot.scr does not boot the slots"
"$HOST_DIR/bin/mdir" -i "$BINARIES_DIR/boot.vfat" ::a/Image > /dev/null 2>&1 || fail "has no a/Image"
"$HOST_DIR/bin/mdir" -i "$BINARIES_DIR/boot.vfat" ::bootstate.txt > /dev/null 2>&1 || fail "has no bootstate.txt"
echo "post-image-slots: boot.vfat holds this build's boot.scr, a/Image and bootstate.txt"

# Its room for what System Update puts there over the card's life: both
# slots and the image's closed files, before any card is laid out with it
python3 "$COMMON/boot-room.py" "$BOARD_DIR/genimage.cfg" "$BINARIES_DIR" "$TARGET_DIR/usr/share/zyperos/closed"

if grep -q 'partition-table-type *= *"gpt"' "$BOARD_DIR/genimage.cfg"; then
	echo "post-image-slots: GPT, root B written as partition 4"
	exit 0
fi
python3 - "$BINARIES_DIR/sdcard.img" <<'PY'
import struct, sys
p = sys.argv[1]
with open(p, "r+b") as f:
    mbr = bytearray(f.read(512))
    e = lambda i: 446 + 16 * i
    third, fourth = mbr[e(2):e(2) + 16], mbr[e(3):e(3) + 16]
    if any(fourth) or not any(third):
        sys.exit("post-image-slots: the image's table is not boot, root A, root B")
    mbr[e(3):e(3) + 16] = third
    mbr[e(2):e(2) + 16] = bytes(16)
    f.seek(0)
    f.write(mbr)
    start, size = struct.unpack("<II", third[8:16])
    print("post-image-slots: root B is partition 4, sectors %d to %d" % (start, start + size))
PY
