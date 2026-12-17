#!/bin/sh
# Every handheld whose image has Flash Drive (plastron's usbdrive) has task
# I/O accounting in its kernel: CONFIG_TASKSTATS, CONFIG_TASK_XACCT and
# CONFIG_TASK_IO_ACCOUNTING. usbdrive counts what the computer writes to
# the card from the gadget's file-storage thread's /proc/PID/io as each
# USB command is served (its drivestat.h). A kernel without it has no such
# file, and usbdrive falls back to the partition's /sys stat, which counts
# a write only once the page cache reaches the card, up to 30 s later: the
# Brick's and the Smart Pro's until their patches 0065 and 0012.
#
# Every handheld in config/handhelds, its image's Buildroot config read
# for usbdrive (its flavor's DEFCONFIG and FRAGMENTS, the last word on
# BR2_PACKAGE_USBDRIVE), and its kernel's config read as check-sysrq reads
# it (tools/kernelcfg.sh). A handheld whose image has Flash Drive and whose
# kernel config is not found that way fails.
set -u
cd "$(dirname "$0")/.."
PLASTRON_BOARDS=plastron/buildroot/board
. plastron/scripts/flavor.sh
. tools/kernelcfg.sh
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
OPTS="TASKSTATS TASK_XACCT TASK_IO_ACCOUNTING"

# has_usbdrive DEVICE: its image's Buildroot config says usbdrive is in it
has_usbdrive() {
	_img=$(handheld_image "$1")
	_fl=$(flavor_of_device "${_img:-$1}")
	[ "$(printf '%s\n' "$_fl" | grep -c .)" = 1 ] || return 2
	_files=$KB/configs/$(flavor_get "$_fl" DEFCONFIG)
	for _f in $(flavor_get "$_fl" FRAGMENTS); do _files="$_files $KB/board/$_f"; done
	# shellcheck disable=SC2086 # plastron's paths, no spaces
	[ "$(cat $_files | grep -E '^(BR2_PACKAGE_USBDRIVE=|# BR2_PACKAGE_USBDRIVE is not set)' | tail -n 1)" = \
		BR2_PACKAGE_USBDRIVE=y ]
}

# 1. Each handheld with Flash Drive
n=0
for d in $(kernel_handhelds); do
	has_usbdrive "$d"
	case $? in
	0) ;;
	2) bad "$d (config/handhelds): not one plastron flavor for its image"; continue ;;
	*) ok "$d's image has no Flash Drive (no usbdrive): not read"; continue ;;
	esac
	n=$((n + 1))
	if ! kernel_configs "$d" "$T"; then
		bad "$d (config/handhelds): $KWHY"
		continue
	fi
	# shellcheck disable=SC2086 # plastron's paths, no spaces
	miss=$(kernel_unset $OPTS -- $KCFG)
	if [ -z "$miss" ]; then
		ok "$d's kernel ($KWHAT) has task I/O accounting"
	else
		bad "$d's kernel ($KWHAT) lacks:$miss"
	fi
done
[ "$n" -gt 0 ] || bad "no handheld in config/handhelds has Flash Drive: this check read no kernel"

# 2. The Brick's kernel before its patch 0065 fails here
if f=$(kernel_a133 brick "$T/before" 0065-) && [ -n "$(kernel_unset $OPTS -- "$f")" ]; then
	ok "the Brick's kernel before task I/O accounting (its patches before 0065) fails"
else
	bad "the Brick's kernel before its patch 0065 has task I/O accounting: this check holds the wrong thing"
fi

# 3. usbdrive counts from the file-storage thread's /proc/PID/io
U=plastron/buildroot/package/usbdrive/src/usbdrive.c
grep -q '"/proc/%d/io"' "$U" && grep -q '"file-storage"' "$U" &&
	ok "usbdrive reads the file-storage thread's /proc/PID/io" ||
	bad "$U no longer reads file-storage's /proc/PID/io: this check holds the wrong thing"

echo "taskio: $fails failed"
[ "$fails" = 0 ]
