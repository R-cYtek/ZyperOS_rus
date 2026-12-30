#!/bin/sh
# zyquick [begin]: the quick record for the next start, from the start that runs now.
#   begin   once the home is up: what the tree and the line of this start were made of (boot.scr, the panel's file, its parts, the slot's folder)
#   (none)  at a power-off, after the last write to the boot partition: those are as they were? then the record, else none
# Nothing without a loader that reads it.
[ -e /proc/device-tree/chosen/zyperos,quick ] || exit 0
# The lists below have the files' times in them. begin comes from the launcher, which has the player's time zone set, and the end from init,
# which has none: one zone for both, or the two never agree and no record is written
TZ=UTC0; export TZ
W=${ZYQ_WRITE:-/usr/lib/zyperos/zyquick-write} M=/run/zyquick D=/dev/mmcblk0 WAS=/run/zyquick.was
S=$(cat /sys/class/block/mmcblk0p1/start) || exit 1
slot=$(sed -n 's/.*zyperos\.slot=\([ab]\).*/\1/p' /proc/cmdline)
# This start came by the record (zyquick.h, ZYQ_ARRIVED): the count of those that did not begins again
arrived=; case " $(cat /proc/cmdline) " in *" zyperos.quick=1 "*) arrived=arrived ;; esac
none() { $W clear $D $arrived; exit 1; }
[ "$1" != begin ] || rm -f $WAS
# It arrived: said on the card at once, so a start that later ends with no clean power-off is not counted as one that did not
[ "$1$arrived" != beginarrived ] || $W clear $D arrived
# One user of the boot partition at a time (src/bootlock.h), for the whole run, reading too: a read-only mount here would refuse another's
# read-write one. busybox's flock has no -w. No lock: no list at the begin, no record at the end
exec 9> /run/zyperos-boot.lock || none
i=0; while ! flock -n 9; do i=$((i + 1)); if [ $i -ge 25 ]; then [ "$1" = begin ] && exit 1; none; fi; usleep 200000; done
made_of() {
	[ -s $M/boot.scr ] || return 1
	ls -lR --full-time $M/$slot > /run/zyquick.ls || return 1
	if [ -d $M/overlays ]; then ls -lR --full-time $M/overlays >> /run/zyquick.ls || return 1; fi
	if [ -e $M/r36s-boot.txt ]; then cat $M/r36s-boot.txt >> /run/zyquick.ls || return 1; fi
	cat $M/boot.scr >> /run/zyquick.ls || return 1
	# What the tree is made of by its bytes too: FAT keeps a file's time in steps of 2 s, and a change in place within one step shows in no list
	for f in $M/overlays/*.dtbo $M/$slot/*.dtb; do [ ! -e "$f" ] || cksum < "$f" >> /run/zyquick.ls || return 1; done
	cksum < /run/zyquick.ls
}
[ -n "$slot" ] || none
mkdir -p $M; mount -t vfat -o ro,noatime /dev/mmcblk0p1 $M || none
if [ "$1" = begin ]; then was=$(made_of) && echo "$was" > $WAS; umount $M; exit 0; fi
# A changed panel, kernel or boot script, or a board that wants the chip's reset line left alone: the script
now=$(made_of) && [ -s $WAS ] && [ "$now" = "$(cat $WAS)" ] && ! grep -q '^zy_pmicrst=0' $M/r36s-boot.txt 2>/dev/null &&
	$W tree /sys/firmware/fdt /tmp/zyquick.dtb || { umount $M; none; }
if ! cmp -s /tmp/zyquick.dtb $M/zyquick.dtb; then
	mount -o remount,rw,noatime $M && { cp /tmp/zyquick.dtb $M/zyquick.new && sync && mv $M/zyquick.new $M/zyquick.dtb || rm -f $M/zyquick.new; sync; }
	cmp -s /tmp/zyquick.dtb $M/zyquick.dtb || { umount $M; none; }
fi
# Of this start's line: not the player's words, which may be newer; not what was for this one start (an update's trial, a start on the other
# slot for one time, a charger's, a test's). The record is for a plain start; the writer demands trial=0
line=$(tr ' ' '\n' < /proc/cmdline | grep -v -E '^(zytheme|zyzone|zylang|zybright|zycharge|zyreset|zytest|zyperos\.trial|zyperos\.once|zyperos\.quick)=' | tr -s '\n' ' ')
# The player's words as the boot script has them: the last one of a name counts, "-" for one that is not there
words=
for w in zytheme zyzone zylang zybright; do
	v=$(tr -d '\r' < $M/theme.txt 2>/dev/null | sed -n "s/^$w=\([A-Za-z0-9_+\/.-]*\)\$/\1/p" | tail -n 1)
	words="$words $w=${v:--}"
done
umount $M; sync; echo 1 > /proc/sys/vm/drop_caches
$W record $D "$S" "$slot" zyquick.dtb "$(echo $line zyperos.trial=0 $words zyperos.quick=1)" $arrived
