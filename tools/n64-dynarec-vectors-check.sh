#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-n64-dynarec-vectors: mk/patches/parallel-n64-dynarec-vectors.patch
# makes ParallelN64's translator faster and changes nothing in what it makes.
#
# - mk/build-parallel-n64.sh applies the patch (mk/core-stamp.sh stamps the
#   core with every parallel-n64- patch);
# - the patch fits the pinned source after the patches before it;
# - tools/n64-dynarec-vectors-check.c, built with the whole translator as it
#   was and as it is, gives the same code and the same tables for each of the
#   same random programs.
#
# The last two need the pin's source archive (mk/build-parallel-n64.sh
# fetches it to /tmp/zyperos-parallel-n64, or N64_SRC names its folder), and
# the comparison a 64-bit ARM computer. Without them the check says that it
# skipped them: nothing is fetched here.
#
# "time" after the script's name prints the two translators' times instead.
set -u
cd "$(dirname "$0")/.." || exit 1

P=mk/patches/parallel-n64-dynarec-vectors.patch
PIN=334998e6129debe50f7ef9c5cd1e995460ae2da8
TAR_SHA=8fa8b47f718c8f8d003108c22c67b906995c8315aa9dd385eb413bb70b68d7d7
TAR=${N64_SRC:-/tmp/zyperos-parallel-n64}/parallel-n64-$PIN.tar.gz
D=build-native/n64-dynarec-vectors-check
NAME=check-n64-dynarec-vectors
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
done_if_failed() { [ "$fails" = 0 ] || { echo "$NAME: $fails failed"; exit 1; }; }
sha() {
	if command -v sha256sum > /dev/null 2>&1; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1
}

grep -q "patch -s -p1 < \"\$ROOT/$P\"" mk/build-parallel-n64.sh &&
	ok "mk/build-parallel-n64.sh applies it" || bad "mk/build-parallel-n64.sh does not apply $P"
sh mk/core-stamp.sh list | awk '/^parallel_n64 /{f=1; next} /^[^ ]/{f=0} f' | grep -q 'parallel-n64-dynarec-vectors.patch' &&
	ok "mk/core-stamp.sh stamps parallel_n64 with it" || bad "mk/core-stamp.sh's list for parallel_n64 does not name the patch"
done_if_failed

[ -f "$TAR" ] || { echo "$NAME: ok (the fit and the comparison skipped: no $TAR here)"; exit 0; }
[ "$(sha "$TAR")" = "$TAR_SHA" ] || { echo "  FAIL $TAR is not the pin's archive"; echo "$NAME: 1 failed"; exit 1; }

# The pin's source with the build's patches in the build's order, up to this one and then with it
F=mupen64plus-core/src/r4300/new_dynarec
rm -rf "$D"
mkdir -p "$D/src" || exit 1
tar -xzf "$TAR" -C "$D/src" --strip-components 1 || bad "the pin's archive did not unpack"
for p in $(sed -n 's/^ patch -s -p1 < "$ROOT\/\(mk\/patches\/parallel-n64-[a-z0-9-]*\.patch\)".*/\1/p' mk/build-parallel-n64.sh); do
	[ "$fails" = 0 ] || break
	[ "$p" = "$P" ] && cp -R "$D/src/$F" "$D/before"
	(cd "$D/src" && patch -s -p1 < "../../../$p") > "$D/patch.out" 2>&1 || { cat "$D/patch.out"; bad "$p does not fit parallel-n64 334998e"; }
	[ "$p" = "$P" ] && cp -R "$D/src/$F" "$D/after"
done
[ "$fails" = 0 ] && [ ! -d "$D/after" ] && bad "the patch was not applied here"
[ "$fails" = 0 ] && ok "the patch fits parallel-n64 334998e after the patches before it"
done_if_failed

case $(uname -m) in
arm64 | aarch64) ;;
*) echo "$NAME: ok (the comparison skipped: this computer is not a 64-bit ARM one)"; exit 0 ;;
esac

# Every name must have the same address in both, because the code that is made
# holds addresses. What can be named goes first, in one order; the translator
# itself, whose length differs, comes after it.
CC=${CC:-cc}
C=tools/n64-dynarec-vectors-check.c
flags="-O2 -g0 -w -DNDEBUG -DNEW_DYNAREC=4 -DDYNAREC -DM64P_CORE_PROTOTYPES -D__LIBRETRO__ -DHAVE_OPENGLES2 -DNO_ASM -DARM64 -DINLINE=inline -Dexit=translator_exit"
for i in mupen64plus-core/src mupen64plus-core/src/api libretro-common/include libretro mupen64plus-core/src/r4300 custom mupen64plus-core/src/plugin; do
	flags="$flags -I$D/src/$i"
done
{
	$CC -O1 -w -fno-pie -DPARTS -c "$C" -o "$D/parts.o"
	for v in before after; do
		# The code that is made is only read: its memory need not run
		sed 's/PROT_READ | PROT_WRITE | PROT_EXEC/PROT_READ | PROT_WRITE/' "$D/$v/new_dynarec_64.c" | cat - "$C" > "$D/$v/check.c"
		# shellcheck disable=SC2086 # the flags are words
		$CC $flags -fno-pie -ffunction-sections -I"$D/$v" -I"$D/src/$F" -c "$D/$v/check.c" -o "$D/$v.o"
	done
	grep -hoE '\(intptr_t\)&?[a-zA-Z_][a-zA-Z0-9_]*' "$D/before/new_dynarec_64.c" "$D/before/arm64/assem_arm64.c" |
		sed 's/.*)&*//' | sort -u > "$D/named"
	if [ "$(uname -s)" = Darwin ]; then
		nm "$D/before.o" | awk '$2 ~ /[tT]/ { print $3 }' | sed 's/^_//' | grep -Fx -f "$D/named" | sed 's/^/_/' > "$D/first"
		{ nm -n "$D/parts.o" | awk '$2 == "T" { print $3 }'; cat "$D/first"; } > "$D/order"
		for v in before after; do
			$CC -Wl,-no_pie -Wl,-order_file,"$D/order" -Wl,-segaddr,__DATA,0x110000000 "$D/parts.o" "$D/$v.o" -o "$D/$v.run"
		done
	else
		nm "$D/before.o" | awk '$2 ~ /[tT]/ { print $3 }' | grep -Fx -f "$D/named" > "$D/first"
		for v in before after; do
			set --
			while read -r n; do set -- "$@" --rename-section ".text.$n=.named"; done < "$D/first"
			objcopy "$@" "$D/$v.o"
			$CC -no-pie -Wl,--section-start=.named=0x1000000 -Wl,--section-start=.bss=0x2000000 "$D/parts.o" "$D/$v.o" -lm -o "$D/$v.run"
		done
	fi
} > "$D/cc.out" 2>&1
if [ ! -x "$D/before.run" ] || [ ! -x "$D/after.run" ]; then
	cat "$D/cc.out"
	bad "the two translators did not build"
	done_if_failed
fi

if [ "${1:-}" = time ]; then
	for v in before after before after; do echo "$v: $("$D/$v.run" 7 400 time) microseconds an operation"; done
	exit 0
fi

# Some programs end the translator, as no compiler makes them (the .c file says
# how): both must stop at the same ones, and enough others must be left
SEEDS="1 2 3 4 5 6 7 8"
EACH=4000
ENOUGH=24000
for s in $SEEDS; do
	for v in before after; do ("$D/$v.run" "$s" "$EACH" > "$D/$v.$s" 2>&1; echo "status $?" >> "$D/$v.$s") & done
done
wait
same=1
for s in $SEEDS; do
	if ! tail -1 "$D/before.$s" | grep -qx 'status 0' || ! cmp -s "$D/before.$s" "$D/after.$s"; then
		same=0
		diff "$D/before.$s" "$D/after.$s" | head -4
	fi
done
compared=$(cat "$D"/after.[1-8] | grep -c ' bytes, ')
passed=$(cat "$D"/after.[1-8] | grep -c ': passed over$')
if [ "$same" = 0 ]; then
	bad "the translator with the patch does not make what it made without it"
elif [ "$compared" -lt "$ENOUGH" ]; then
	bad "only $compared random programs were compared, and $ENOUGH are needed ($passed ended the translator)"
else
	ok "the same code and tables for $compared random programs, $(cat "$D"/after.[1-8] | awk '$2 == "operations" && NF == 2 { n += $1 } END { print n }') operations ($passed more ended both translators)"
fi
done_if_failed
echo "$NAME: ok"
