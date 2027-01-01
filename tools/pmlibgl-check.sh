#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-pmlibgl: which OpenGL a port gets from
# res/portmaster/libgl_ZyperOS.txt, on each handheld that runs ports.
#
# A port script goes to its folder, sources control.txt (which sources the
# handheld's device.txt, sd/<id>/portmaster.txt) and then libgl_ZyperOS.txt.
# Here the same two files are sourced in bash, in a folder named as the
# port's with a gl4es and a libs folder in it, and what is left in the
# environment is read: gl4es is LIBGL_ES, LIBGL_GL and LIBGL_FB set and the
# gl4es folder on LD_LIBRARY_PATH, the driver's is none of them. Then what one
# port gets besides (res/portmaster/stardew-light).
set -u
cd "$(dirname "$0")/.."
GL=$PWD/res/portmaster/libgl_ZyperOS.txt
command -v bash > /dev/null || { echo "check-pmlibgl: bash is needed (the ports' shell)"; exit 1; }
[ -f "$GL" ] || { echo "check-pmlibgl: no $GL"; exit 1; }

T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
fails=0
ok() { echo "  ok   $1"; }
fail() { echo "  FAIL $1"; fails=$((fails + 1)); }

mkdir -p "$T/stardewvalley/gl4es" "$T/stardewvalley/libs" "$T/another/gl4es" "$T/another/libs"
# the file until 1.1.2: gl4es for every port
cat > "$T/libgl-112.txt" << 'EOF'
export LIBGL_ES=2
export LIBGL_GL=21
export LIBGL_FB=0
export LD_LIBRARY_PATH="$PWD/gl4es:$LD_LIBRARY_PATH"
export LD_LIBRARY_PATH="$PWD/libs:$LD_LIBRARY_PATH"
EOF

# The system's desktop OpenGL library, there and not there
: > "$T/libOpenGL.so.0"
HAS=$T/libOpenGL.so.0

# run IMAGE PORT FILE [LIBRARY]: gl4es, driver, or what is mixed up
run() {
	( cd "$T/$2" && env -u LIBGL_ES -u LIBGL_GL -u LIBGL_FB DEVICE_ARCH=aarch64 LD_LIBRARY_PATH=/usr/lib \
		PM_DESKTOP_GL_LIB="${4:-$HAS}" bash -c '
		source "$1" > /dev/null 2>&1
		source "$2"
		set="${LIBGL_ES-}/${LIBGL_GL-}/${LIBGL_FB-}"
		case $set:$LD_LIBRARY_PATH in
		"2/21/0:$PWD/libs:$PWD/gl4es:/usr/lib") echo gl4es ;;
		"//:$PWD/libs:/usr/lib") echo driver ;;
		*) echo "$set $LD_LIBRARY_PATH" ;;
		esac' run "$OLDPWD/sd/$1/portmaster.txt" "$3" )
}

echo "check-pmlibgl: $GL"
for f in sd/*/portmaster.txt; do
	id=${f#sd/}; id=${id%/*}
	# the images on Mesa, whose libglvnd gives desktop OpenGL
	case $id in pixel2 | r36s | g350) want=driver ;; *) want=gl4es ;; esac
	got=$(run "$id" stardewvalley "$GL")
	[ "$got" = "$want" ] && ok "$id: Stardew Valley gets $want" || fail "$id: Stardew Valley gets $got, not $want"
	got=$(run "$id" another "$GL")
	[ "$got" = gl4es ] && ok "$id: a port not on the list gets gl4es" || fail "$id: a port not on the list gets $got"
done
# gl4es tries the GPU as it is loaded, on EGL's default display. ARM's driver
# has none, and gl4es then knows of no vertex data to send: black frames
# (Doom II RPG on a Smart Pro S). There it is told not to try, and on no
# other handheld, where the test tells it what the GPU can do
blind() {
	( cd "$T/another" && env -u LIBGL_NOTEST DEVICE_ARCH=aarch64 LD_LIBRARY_PATH=/usr/lib bash -c '
		source "$1" > /dev/null 2>&1
		source "$2"
		env | sed -n "s/^LIBGL_NOTEST=//p"' run "$OLDPWD/sd/$1/portmaster.txt" "$GL" )
}
for f in sd/*/portmaster.txt; do
	id=${f#sd/}; id=${id%/*}
	case $id in smartpros) want=1 ;; *) want= ;; esac
	got=$(blind "$id")
	[ "$got" = "$want" ] && ok "$id: LIBGL_NOTEST is ${want:-not set}" ||
		fail "$id: LIBGL_NOTEST is \"$got\", not \"$want\""
done
# a new folder over a system from before the library: gl4es, as before
for id in pixel2 r36s g350; do
	got=$(run "$id" stardewvalley "$GL" "$T/no-such-library")
	[ "$got" = gl4es ] && ok "$id on a system without libOpenGL.so.0: Stardew Valley gets gl4es" ||
		fail "$id on a system without libOpenGL.so.0: Stardew Valley gets $got, not gl4es"
done
[ "$(run pixel2 stardewvalley "$T/libgl-112.txt")" = driver ] &&
	fail "1.1.2's file: passed, and it must not" || ok "1.1.2's file: gl4es on the Pixel 2, fails"

# Stardew Valley's own file (res/portmaster/stardew-light): where the driver's
# OpenGL is used, the port's MonoGame gets the light patch, which is told the
# port's own. Everywhere else, and when anything is not as the port has it, the
# port's own word stays. As on the card: the two files in one folder
LIGHT=res/portmaster/stardew-light
mkdir -p "$T/ports" "$T/bare" "$T/stardewvalley/dlls" "$T/another/dlls"
cp $LIGHT/stardewvalley.txt $LIGHT/StardewLight.dll "$T/ports/"
cp $LIGHT/stardewvalley.txt "$T/bare/"
: > "$T/stardewvalley/dlls/StardewPatches.dll"
: > "$T/another/dlls/StardewPatches.dll"
# The card: payload.sh's own lines fill its folder, and the hook looks there by
# the name it has in the image, with the card in the place of /mnt/SDCARD
mkdir -p "$T/card/ZyperOS"
P="$T/card/ZyperOS" ROOT="$PWD" sh -ec "$(sed -n '/What libgl_ZyperOS.txt reads for one port/,/"$P\/portmaster\/ports\/"$/p' mk/payload.sh)"
sed "s#/mnt/SDCARD#$T/card#g" "$GL" > "$T/card.txt"
# patch IMAGE PORT FOLDER PATCH [LIBRARY]: what the game is told, and what is
# left in the script's shell of the hook's own. FOLDER - is the card
patch() {
	hook=$GL own=$T/$3
	[ "$3" != - ] || { hook=$T/card.txt; own=; }
	( cd "$T/$2" && env -u LIBGL_ES DEVICE_ARCH=aarch64 PM_OWN_DIR="$own" MONOGAME_PATCH="$PWD/$4" USERDATA_PATH=/data \
		PM_DESKTOP_GL_LIB="${5:-$HAS}" bash -c '
		source "$1" > /dev/null 2>&1
		source "$2" || printf "the hook was not read "
		for v in ZYPEROS_LIGHT_MARK ZYPEROS_PORT_PATCH MONOGAME_PATCH; do printenv $v; done | tr "\n" " "
		compgen -v pm_' run "$OLDPWD/sd/$1/portmaster.txt" "$hook" |
		sed "s#$PWD/##g; s#$T/##g" )
}
ours="/data/stardew-light dlls/StardewPatches.dll ports/StardewLight.dll "
own="dlls/StardewPatches.dll "
for f in sd/*/portmaster.txt; do
	id=${f#sd/}; id=${id%/*}
	case $id in pixel2 | r36s | g350) want=$ours ;; *) want=$own ;; esac
	got=$(patch "$id" stardewvalley ports dlls/StardewPatches.dll)
	[ "$got" = "$want" ] && ok "$id: Stardew Valley's patch: $want" || fail "$id: Stardew Valley's patch: $got, not $want"
done
got=$(patch r36s stardewvalley - dlls/StardewPatches.dll)
[ "$got" = "/data/stardew-light dlls/StardewPatches.dll card/ZyperOS/portmaster/ports/StardewLight.dll " ] &&
	ok "on the card as payload.sh fills it: the light patch" || fail "on the card as payload.sh fills it: $got"
keeps() { [ "$2" = "$own" ] && ok "$1: the port's own patch" || fail "$1: $2, not the port's own patch"; }
keeps "without StardewLight.dll" "$(patch r36s stardewvalley bare dlls/StardewPatches.dll)"
keeps "without the folder (a card from before it)" "$(patch r36s stardewvalley none dlls/StardewPatches.dll)"
keeps "another port with a patch of that name" "$(patch r36s another ports dlls/StardewPatches.dll)"
keeps "a system without libOpenGL.so.0" "$(patch r36s stardewvalley ports dlls/StardewPatches.dll "$T/no-such-library")"
: > "$T/stardewvalley/dlls/Mine.dll"
got=$(patch r36s stardewvalley ports dlls/Mine.dll)
[ "$got" = "dlls/Mine.dll " ] && ok "a player's own patch stays" || fail "a player's own patch: $got"
rm "$T/stardewvalley/dlls/StardewPatches.dll"
keeps "a port without that file" "$(patch r36s stardewvalley ports dlls/StardewPatches.dll)"

# StardewLight.dll is built by hand from the source beside it: the file has the
# source's sum in it (build.sh), and StardewLight.sums has both files' sums
built() { ( cd "$1" && sha256sum -c StardewLight.sums > /dev/null 2>&1 && grep -qa "source $(sha256sum < StardewLight.cs | cut -d' ' -f1)" StardewLight.dll ); }
built $LIGHT && ok "StardewLight.dll is the one built from StardewLight.cs" ||
	fail "StardewLight.cs or StardewLight.dll changed and the other did not: build it ($LIGHT/build.sh)"
# red WHAT COMMAND: a copy of the folder after COMMAND in it
red() {
	rm -rf "$T/made"; cp -r $LIGHT "$T/made"; ( cd "$T/made" && eval "$2" )
	built "$T/made" && fail "$1: passed, and it must not" || ok "$1: fails"
}
red "only the source changed" 'echo >> StardewLight.cs'
red "only the file changed" 'echo >> StardewLight.dll'
red "the source changed and the sums were made again without a build" 'echo >> StardewLight.cs; sha256sum StardewLight.cs StardewLight.dll > StardewLight.sums'
red "another file with its own sums" 'echo x > StardewLight.dll; sha256sum StardewLight.cs StardewLight.dll > StardewLight.sums'

[ "$fails" -eq 0 ] && { echo "check-pmlibgl: ok"; exit 0; }
echo "check-pmlibgl: $fails failure(s)"
exit 1
