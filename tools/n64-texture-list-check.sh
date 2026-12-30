#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-n64-texture-list: mk/patches/parallel-n64-texture-list.patch
# makes a new texture in Glide64 cheap however many there are, and changes
# nothing else.
#
# - mk/build-parallel-n64.sh applies the patch (mk/core-stamp.sh stamps the
#   core with every parallel-n64- patch);
# - the patch fits the pinned source after the patches before it, and touches
#   the list of textures in glitch64_textures.c, nothing else;
# - tools/n64-texture-list-check.c, built with the list as it was and as it
#   is, deletes and finds the same textures;
# - no freed entry is used, with the address sanitizer where the compiler has
#   it;
# - a long list makes the old one slow (so the check sees the fault) and does
#   not make the new one slow.
#
# All but the first need the pin's source archive (mk/build-parallel-n64.sh
# fetches it to /tmp/zyperos-parallel-n64, or N64_SRC names its folder).
# Without it the check says that it skipped them: nothing is fetched here.
set -u
cd "$(dirname "$0")/.."

P=mk/patches/parallel-n64-texture-list.patch
PIN=334998e6129debe50f7ef9c5cd1e995460ae2da8
TAR_SHA=8fa8b47f718c8f8d003108c22c67b906995c8315aa9dd385eb413bb70b68d7d7
TAR=${N64_SRC:-/tmp/zyperos-parallel-n64}/parallel-n64-$PIN.tar.gz
D=build-native/n64-texture-list-check
NAME=check-n64-texture-list
F=glide2gl/src/Glitch64/glitch64_textures.c
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
done_if_failed() { [ "$fails" = 0 ] || { echo "$NAME: $fails failed"; exit 1; }; }
sha() {
	if command -v sha256sum > /dev/null 2>&1; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1
}

grep -q 'patch -s -p1 < "$ROOT/mk/patches/parallel-n64-texture-list.patch"' mk/build-parallel-n64.sh &&
	ok "mk/build-parallel-n64.sh applies it" || bad "mk/build-parallel-n64.sh does not apply $P"
sh mk/core-stamp.sh list | awk '/^parallel_n64 /{f=1; next} /^[^ ]/{f=0} f' | grep -q 'parallel-n64-texture-list.patch' &&
	ok "mk/core-stamp.sh stamps parallel_n64 with it" || bad "mk/core-stamp.sh's list for parallel_n64 does not name the patch"
done_if_failed

[ -f "$TAR" ] || { echo "$NAME: ok (the fit and the comparison skipped: no $TAR here)"; exit 0; }
[ "$(sha "$TAR")" = "$TAR_SHA" ] || { echo "  FAIL $TAR is not the pin's archive"; echo "$NAME: 1 failed"; exit 1; }

# The pin's files that the build's patches touch, with those patches in the build's order
rm -rf "$D"
mkdir -p "$D/src" || exit 1
tar -xzf "$TAR" -C "$D/src" --strip-components 1 \
	"parallel-n64-$PIN/glide2gl" "parallel-n64-$PIN/mupen64plus-core/src" \
	"parallel-n64-$PIN/libretro-common" "parallel-n64-$PIN/libretro" || bad "the pin's archive did not unpack"
for p in $(sed -n 's/^ patch -s -p1 < "$ROOT\/\(mk\/patches\/parallel-n64-[a-z0-9-]*\.patch\)".*/\1/p' mk/build-parallel-n64.sh); do
	[ "$fails" = 0 ] || break
	[ "$p" = "$P" ] && cp "$D/src/$F" "$D/before.c"
	(cd "$D/src" && patch -s -p1 < "../../../$p") > "$D/patch.out" 2>&1 || { cat "$D/patch.out"; bad "$p does not fit parallel-n64 334998e"; }
	[ "$p" = "$P" ] && cp "$D/src/$F" "$D/after.c"
done
[ "$fails" = 0 ] && [ ! -f "$D/after.c" ] && bad "the patch was not applied here"
[ "$fails" = 0 ] && ok "the patch fits parallel-n64 334998e after the patches before it"
done_if_failed

# The list: from its struct to the function after free_textures
cut_list() { awk '/^typedef struct _texlist/ { f = 1 } /^uint32_t grTexCalcMemRequired/ { exit } f' "$1"; }
rest() { awk '/^typedef struct _texlist/ { s = 1 } /^uint32_t grTexCalcMemRequired/ { s = 0 } !s' "$1" | grep -v '^#include'; }
for w in before after; do cut_list "$D/$w.c" > "$D/$w.h"; rest "$D/$w.c" > "$D/$w.rest"; done
if [ -s "$D/before.h" ] && [ -s "$D/after.h" ] && ! cmp -s "$D/before.h" "$D/after.h" && cmp -s "$D/before.rest" "$D/after.rest"; then
	ok "only the list of textures changes"
else
	bad "the patch changes more of glitch64_textures.c than the list of textures, or not the list"
fi
for w in before after; do
	${CC:-cc} -O2 -w -I"$D" -I"$D/src/glide2gl/src/Glitch64" "-DLIST=\"$w.h\"" -o "$D/check-$w" tools/n64-texture-list-check.c 2> "$D/cc.out" ||
		{ cat "$D/cc.out"; bad "tools/n64-texture-list-check.c did not build with the list $w the patch"; }
done
done_if_failed
a=$("$D/check-before" same) b=$("$D/check-after" same)
[ -n "$a" ] && [ "$a" = "$b" ] && ok "the same textures deleted and found: $b" || bad "the list is not the same: before $a, after $b"
# The entry looked at last must never be one that is freed: the address
# sanitizer sees that, and a list that keeps it shows that it does
san() { ${CC:-cc} -O1 -g -w -fsanitize=address -I"$D" -I"$D/src/glide2gl/src/Glitch64" "-DLIST=\"$1.h\"" -o "$D/check-$1-san" tools/n64-texture-list-check.c 2> "$D/cc.out"; }
grep -v 'near_tex = above ? above : current->below;' "$D/after.h" > "$D/broken.h"
if ! san after || ! san broken || ! ASAN_OPTIONS=detect_leaks=0 "$D/check-after-san" none > "$D/san.out" 2>&1; then
	echo "  --   no address sanitizer here: a freed entry in use was not looked for"
elif cmp -s "$D/broken.h" "$D/after.h" || (ASAN_OPTIONS=detect_leaks=0 "$D/check-broken-san" same; exit $?) > "$D/san.out" 2>&1 || ! grep -q heap-use-after-free "$D/san.out"; then
	bad "the address sanitizer does not see a list that keeps a freed entry"
elif b=$(ASAN_OPTIONS=detect_leaks=0 "$D/check-after-san" same 2> "$D/san.out") && [ "$b" = "$a" ]; then
	ok "no freed entry is used (address sanitizer), and it sees one in a broken list"
else
	head -20 "$D/san.out"; bad "the address sanitizer stopped the list"
fi
if a=$("$D/check-before" cost); then bad "the check does not see the old list's cost: $a"; else ok "the old list: $a"; fi
if b=$("$D/check-after" cost); then ok "the new list: $b"; else bad "the new list is slow when it is long: $b"; fi

done_if_failed
echo "$NAME: ok"
