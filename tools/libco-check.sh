#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-libco: the libco the cothread cores are built with keeps d8-d15
# across co_switch on aarch64 (tools/libco-check.c says why that matters).
#
# ScummVM, Mupen64Plus-Next and ParallelN64 run their emulation on a libco
# cothread, each from its own copy of libretro-common, whose libco/aarch64.c
# lost d8-d15 at every switch. mk/libco-aarch64.sh puts the fixed file,
# the side after of mk/patches/libco-aarch64-fpregs.patch, over each copy.
# Here, with no network:
#
# - the cores mk/core-stamp.sh's SHARED names for the patch are the ones
#   whose build scripts run mk/libco-aarch64.sh install, no more, no fewer;
# - the patch's side before is libretro-common 879c8d5's own file (its
#   sha256), and the first of the old files install takes;
# - install writes the side after over an old file, leaves the fixed one as
#   it is, and refuses a file it does not know;
# - tools/libco-check.c built with each side: the side before must fail,
#   which shows the check sees the fault the shipped cores had, and the side
#   after must pass;
# - mk/libco-aarch64.sh scan, which mk/payload.sh and tools/release.sh run
#   over every core, finds the old co_switch in the first program and not in
#   the second.
#
# The code under test is aarch64's, so it runs on an aarch64 computer (a Mac
# with Apple silicon, CI's macOS job), or elsewhere with aarch64-linux-gnu-gcc
# and qemu-aarch64; without either those parts say they skipped.
set -u
cd "$(dirname "$0")/.."

L=mk/libco-aarch64.sh
# libretro/libretro-common 879c8d5's libco/aarch64.c, the patch's side before
PIN=879c8d507b0b52e77e27d759239c2b5df1e26dfd
PIN_FILE_SHA=7b4cfb0a272788005451106e2b005b383070ec2b0eaf6ccb5adef9814206b4c8
D=build-native/libco-check
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
sha() {
	if command -v sha256sum > /dev/null 2>&1; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1
}
short=${PIN%"${PIN#???????}"}

rm -rf "$D"
mkdir -p "$D" || exit 1

# The cores built with it: SHARED's libco- line against the build scripts
# that run install (each core's script is its line in CORES)
shared=$(sed -n "s/^SHARED='libco- \(.*\)'$/\1/p" mk/core-stamp.sh)
[ -n "$shared" ] || bad "mk/core-stamp.sh's SHARED has no libco- line"
for n in $shared; do
	b=$(sed -n "/^CORES='/,/'$/p" mk/core-stamp.sh | tr -d "'" | awk -v n="$n" '$1 == n || $1 == "CORES=" n { print $NF }')
	if [ -z "$b" ]; then
		bad "$n is in SHARED but not in mk/core-stamp.sh's CORES"
	elif grep -q 'mk/libco-aarch64.sh" install ' "mk/$b"; then
		ok "$n: mk/$b installs the fixed libco"
	else
		bad "$n: mk/$b does not run mk/libco-aarch64.sh install"
	fi
done
for b in mk/build-*.sh; do
	grep -q 'mk/libco-aarch64.sh" install ' "$b" || continue
	listed=
	for n in $shared; do
		sed -n "/^CORES='/,/'$/p" mk/core-stamp.sh | tr -d "'" |
			awk -v n="$n" -v b="${b#mk/}" '($1 == n || $1 == "CORES=" n) && $NF == b { f = 1 } END { exit !f }' &&
			listed=1
	done
	[ -n "$listed" ] || bad "$b installs the fixed libco, and its core is not in SHARED's libco- line (its stamp would not name the patch)"
done

# The patch's two sides
if sh $L sides "$D" > "$D/sides.out" 2>&1; then
	ok "the patch is one hunk with both files whole"
else
	bad "$(cat "$D/sides.out")"
fi
[ "$(sha "$D/before/aarch64.c")" = "$PIN_FILE_SHA" ] &&
	ok "its side before is libretro-common $short's libco/aarch64.c" ||
	bad "its side before is not libretro-common's libco/aarch64.c at $PIN"
[ "$(sh $L old | head -1 | cut -d' ' -f1)" = "$PIN_FILE_SHA" ] &&
	ok "and the first of the old files $L installs over" ||
	bad "$L's OLD does not start with libretro-common $short's file"

# install
cp "$D/before/aarch64.c" "$D/i-old.c"
sh $L install "$D/i-old.c" > /dev/null 2>&1 && cmp -s "$D/i-old.c" "$D/after/aarch64.c" &&
	ok "install writes the fixed file over libretro-common $short's" ||
	bad "install over libretro-common $short's file did not give the side after"
cp "$D/after/aarch64.c" "$D/i-new.c"
sh $L install "$D/i-new.c" > /dev/null 2>&1 && cmp -s "$D/i-new.c" "$D/after/aarch64.c" &&
	ok "and takes the fixed one as it is" || bad "install refused or changed the fixed file"
{ cat "$D/before/aarch64.c"; echo "/* another libco */"; } > "$D/i-unknown.c"
if sh $L install "$D/i-unknown.c" > "$D/i-unknown.out" 2>&1; then
	bad "install took a libco/aarch64.c it does not know"
else
	grep -q 'is not a libco/aarch64.c read here' "$D/i-unknown.out" &&
		ok "and refuses one it does not know, saying what to do" ||
		bad "install's refusal: $(cat "$D/i-unknown.out")"
fi

# How to build and run aarch64 code here, if at all
case $(uname -m) in
arm64|aarch64) CC=${CC:-cc}; RUN= ;;
*)
	if command -v aarch64-linux-gnu-gcc > /dev/null 2>&1 && command -v qemu-aarch64 > /dev/null 2>&1; then
		CC="aarch64-linux-gnu-gcc -static"; RUN=qemu-aarch64
	elif command -v aarch64-linux-gnu-gcc > /dev/null 2>&1 && command -v qemu-aarch64-static > /dev/null 2>&1; then
		CC="aarch64-linux-gnu-gcc -static"; RUN=qemu-aarch64-static
	else
		echo "  skipped running co_switch and scan: not an aarch64 computer, and no aarch64-linux-gnu-gcc with qemu-aarch64"
		[ "$fails" = 0 ] || { echo "check-libco: $fails failed"; exit 1; }
		echo "check-libco: ok"
		exit 0
	fi ;;
esac

# libco.h's interface as libretro-common declares it, without its
# retro_common_api.h; LIBCO_C is set by aarch64.c itself
for side in before after; do
	cat > "$D/$side/libco.h" <<'EOF'
#ifndef LIBCO_H
#define LIBCO_H
#ifdef LIBCO_C
#define thread_local
#endif
typedef void *cothread_t;
cothread_t co_active(void);
cothread_t co_create(unsigned int, void (*)(void));
void co_delete(cothread_t);
void co_switch(cothread_t);
#endif
EOF
	# HAVE_POSIX_MEMALIGN: the file's other way, memalign, is not on a Mac
	$CC -O2 -DHAVE_POSIX_MEMALIGN=1 -I"$D/$side" -o "$D/$side/libco-check" \
		tools/libco-check.c "$D/$side/aarch64.c" > "$D/$side/cc.log" 2>&1 \
		|| { cat "$D/$side/cc.log"; bad "tools/libco-check.c with the $side file does not build"; }
done

if [ -x "$D/before/libco-check" ]; then
	if $RUN "$D/before/libco-check"; then
		bad "libretro-common $short's co_switch passed: the check no longer sees the fault the shipped cores had"
	else
		ok "libretro-common $short's co_switch loses d8-d15, as the cores built with it did"
	fi
	if sh $L scan "$D/before/libco-check" > "$D/scan-before.out" 2>&1; then
		bad "scan passed a program with libretro-common $short's co_switch"
	else
		grep -q "libco's old co_switch at 0x" "$D/scan-before.out" &&
			ok "scan finds that co_switch in the program built with it" ||
			bad "scan's message: $(cat "$D/scan-before.out")"
	fi
fi
if [ -x "$D/after/libco-check" ]; then
	$RUN "$D/after/libco-check" \
		&& ok "the fixed co_switch keeps d8-d15, the file $L installs" \
		|| bad "the fixed co_switch loses d8-d15"
	sh $L scan "$D/after/libco-check" > "$D/scan-after.out" 2>&1 &&
		grep -q ' no old co_switch in 1 file(s); 1 with the one that keeps d8-d15' "$D/scan-after.out" &&
		ok "and scan passes the program built with it, seeing its co_switch" ||
		bad "scan on the fixed program: $(cat "$D/scan-after.out")"
fi

[ "$fails" = 0 ] || { echo "check-libco: $fails failed"; exit 1; }
echo "check-libco: ok"
