#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-appslevel: no handheld starts apps on a kernel that does not
# state it may (src/zyrun.h, "What a kernel states about apps").
#
# Nothing here is a list by hand. For each handheld in config/handhelds, by
# the image it runs:
#
#   the kernel's word   what its own build puts into the kernel's version text
#                       is worked out by that build's own lines: plastron's
#                       board/zyperos/apps-level.mk over the image's Buildroot
#                       config, or the lines of the TrimUI kernels' scripts
#                       that set KBUILD_BUILD_VERSION, run as they stand. The
#                       text is cut where Linux cuts it, and read by zyrun's
#                       own reader. It must be the number in the board's
#                       linux/apps-level; with no such file, no level.
#   the handheld's line APPS_KERNEL in its device.sh, as the shell that runs
#                       it reads it: that same number.
#   what it promises    each option of board/zyperos/apps-level.needs, over the files the kernel's config is made
#                       from; what they leave to Kconfig is said, and the
#                       build holds the made .config to all of it.
#   whether it is open  APPS_OPEN there: 1, or nothing on a new handheld.
#
# So a word that is written otherwise, a number raised on one side alone or a
# line that is gone turns this red. Then the three ways a kernel or a line can
# fail to say it, on each handheld that has the tools for apps: a kernel with
# no word, a kernel one level under the line, a device.sh with no line. zyrun
# must refuse each (launch.sh's side of the same three is check-app-run's).
#
# sh tools/appslevel-check.sh --closed ID...: one line for each image that
# ships with apps closed, and why, for a release's notes (tools/release.sh).
set -u
cd "$(dirname "$0")/.." || exit 1
PLASTRON_BOARDS=plastron/buildroot/board
. plastron/scripts/flavor.sh
. tools/kernelcfg.sh
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }

# line IMAGE NAME: what NAME is once launch.sh has read sd/IMAGE/device.sh, on
# a handheld whose system says it is IMAGE. Its assignments alone are run,
# with the case around them where a file is two handhelds': nothing else of it
line() {
	{
		echo "DEVICE_ID=$1 APPS_KERNEL= APPS_OPEN= HAS_APPS="
		awk -v name="$2" '
			/^case \$DEVICE_ID in$/ { held = $0; inside = 1; next }
			inside { held = held "\n" $0; if ($0 == "esac") { if (index(held, name "=")) print held; inside = 0 } ; next }
			index($0, name "=") == 1 { print }' "sd/$1/device.sh"
		echo "printf '%s' \"\$$2\""
	} | sh 2> /dev/null
}

if [ "${1:-}" = --closed ]; then
	shift
	for img in "$@"; do
		if [ "$(line "$img" HAS_APPS)" != 1 ]; then
			echo "$img: no tools for apps in its image"
		elif [ "$(line "$img" APPS_OPEN)" != 1 ]; then
			echo "$img: not open for apps in a release (APPS_OPEN)"
		fi
	done
	exit 0
fi

mkdir -p build-native
L=build-native/zyrun-level
${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -O1 -g -Isrc -o "$L" tools/zyrun-level.c src/zyrun.c ||
	{ echo "appslevel: tools/zyrun-level.c does not build"; exit 1; }
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

# A Buildroot kernel: the words of its environment that board/zyperos's
# apps-level.mk adds, over the config files the image is made from
cat > "$T/buildroot.mk" << 'MK'
qstrip = $(strip $(subst ",,$(1)))
BR2_EXTERNAL_PX2_PATH := plastron/buildroot
include $(CONFIGS)
include plastron/buildroot/board/zyperos/apps-level.mk
said: ; @$(LINUX_MAKE_ENV) sh -c 'printf "%s" "$$KBUILD_BUILD_VERSION"'
MK

# stated FLAVOR-FILE: KBUILD_BUILD_VERSION as that image's kernel build has it
stated() {
	_b=${1%/*}
	_b=${_b##*/}
	case $(flavor_get "$1" SOC) in
	a133) _s=plastron/scripts/build-brick-kernel.sh ;;
	a523) _s=plastron/scripts/build-smartpros-kernel.sh ;;
	*)
		_c=plastron/buildroot/configs/$(flavor_get "$1" DEFCONFIG)
		for _f in $(flavor_get "$1" FRAGMENTS); do _c="$_c plastron/buildroot/board/$_f"; done
		env -u KBUILD_BUILD_VERSION make -s -f "$T/buildroot.mk" CONFIGS="$_c" said
		return ;;
	esac
	# From where the script reads the level to where it exports the version,
	# or that one line where it reads none
	{
		sed -n '/^APPS_LEVEL=/,/^export KBUILD_BUILD_VERSION=/p' "$_s" | grep . || grep '^export KBUILD_BUILD_VERSION=' "$_s"
	} | sed 's#/src/#plastron/#g' > "$T/slice.sh"
	echo 'printf "%s" "$KBUILD_BUILD_VERSION"' >> "$T/slice.sh"
	env -u KBUILD_BUILD_VERSION DEV="$_b" sh "$T/slice.sh"
}
# text KBUILD: the version text Linux makes of it (scripts/mkcompile_h, and
# init/Makefile since 6.1), cut at 64 characters as there
text() { printf '#%s SMP PREEMPT Thu Dec 24 00:00:00 UTC 2026' "$1" | cut -b -64; }

# promise IMAGE FILE: the kernel's config, as its sources say it, has what the
# level in FILE promises. The Simulator is no handheld of config/handhelds.
promise() {
	if [ "$1" = simulator ]; then
		_q=$PLASTRON_BOARDS/qemu/qemu.flavor
		# shellcheck disable=SC2046 # the fragments, one a word
		KCFG=$(kernel_buildroot "$(flavor_get "$_q" DEFCONFIG)" $(flavor_get "$_q" FRAGMENTS)) ||
			{ bad "simulator: no kernel config is found from $_q"; return; }
	else
		kernel_configs "$1" "$T" || { bad "$1 states a level, and $KWHY"; return; }
	fi
	# shellcheck disable=SC2086 # paths of plastron's, no spaces
	if _p=$(sh plastron/scripts/apps-level.sh --sources "$2" $KCFG 2> "$T/lacks"); then
		case $_p in
		*" "*) ok "$1's kernel config has what level ${_p%% *} promises, as far as it says (left to Kconfig, and to the build's own look: ${_p#* })" ;;
		*) ok "$1's kernel config has all that level $_p promises" ;;
		esac
	else
		bad "$1's kernel states a level its config does not keep, so its image does not build: $(sed 's/^apps-level: //' "$T/lacks" | tr '\n' ';')"
	fi
}

echo "what each kernel states, and what its handheld asks"
seen=0 tools=
done_img=" "
for name in $(kernel_handhelds); do
	img=$(handheld_image "$name")
	case $done_img in *" $img "*) continue ;; esac
	done_img="$done_img$img "
	seen=$((seen + 1))
	fl=$(flavor_of_device "$img")
	[ -f "$fl" ] || { bad "$img: no one flavor of plastron's builds it"; continue; }
	board=${fl%/*}
	file=$board/linux/apps-level
	has=$(line "$img" HAS_APPS) asks=$(line "$img" APPS_KERNEL) open=$(line "$img" APPS_OPEN)
	said=$(stated "$fl") || { bad "$img: its kernel's build stops at its level for apps ($file)"; continue; }
	is=$("$L" "$(text "$said")" 1 2> /dev/null)
	if [ -f "$file" ]; then
		want=$(sh plastron/scripts/apps-level.sh "$file") || { bad "$img: $file has no number from 1 to 9999"; continue; }
		[ "$is" = "$want" ] &&
			ok "$img's kernel states level $is as its build writes it (\"$(text "$said")\"), the number in $file" ||
			bad "$img: $file says $want, and zyrun reads level $is in the version text its kernel's build makes: \"$(text "$said")\""
		[ "$asks" = "$want" ] &&
			ok "and its device.sh asks for that level" ||
			bad "$img: its kernel states level $want, and sd/$img/device.sh asks for \"$asks\" (APPS_KERNEL): one change raises both"
		promise "$img" "$file"
	else
		[ "$is" = 0 ] || bad "$img's kernel states level $is with no $file"
		if [ "$has" = 1 ]; then
			bad "$img has the tools for apps, and its kernel states no level (no $file): no app would ever start there"
		else
			ok "$img's kernel states no level for apps yet, and its image has no tools for them"
		fi
	fi
	case $open in
	'')
		if [ "$has" = 1 ]; then
			ok "$img: not open yet (APPS_OPEN is empty), so a release has no apps there"
		fi ;;
	1)
		if [ "$has" = 1 ]; then
			ok "$img: open, every app of the store, in a release too"
		else
			bad "$img: APPS_OPEN is 1 in sd/$img/device.sh, and its image has no tools for apps"
		fi ;;
	*) bad "$img: APPS_OPEN is \"$open\" in sd/$img/device.sh, not 1 and not empty" ;;
	esac
	if [ "$has" = 1 ]; then
		tools="$tools $img"
		grep -q '^APPS_OPEN=' "sd/$img/device.sh" || bad "$img has the tools for apps and no APPS_OPEN line in its device.sh"
	fi
done
[ "$seen" -gt 0 ] || bad "no handheld in config/handhelds: this check read no kernel"
[ -n "$tools" ] || bad "no handheld has the tools for apps: this check tried none"

# The Simulator: its own kernel under the Pixel 2's device.sh
fl=$PLASTRON_BOARDS/qemu/qemu.flavor
said=$(stated "$fl")
"$L" "$(text "$said")" "$(line pixel2 APPS_KERNEL)" > /dev/null 2>&1 &&
	ok "the Simulator's kernel states what the Pixel 2's device.sh asks (\"$(text "$said")\")" ||
	bad "the Simulator's kernel states less than the Pixel 2's device.sh asks (board/qemu/linux/apps-level): \"$(text "$said")\""

promise simulator plastron/buildroot/board/qemu/linux/apps-level

echo "a kernel that states a level and lacks what it promises: its build stops"
# The builds' own look, on .configs made here: one with every option on the
# list as it must be, then the same with each in turn left out, off or, for
# one that must be built in, a module
N=plastron/buildroot/board/zyperos/apps-level.needs
A=plastron/scripts/apps-level.sh
echo 1 > "$T/level"
whole() {
	echo '# Automatically generated file; DO NOT EDIT.'
	sed -n -e 's/^\([A-Z0-9_]*\)=y.*/CONFIG_\1=y/p' -e 's/^\([A-Z0-9_]*\)=n$/# CONFIG_\1 is not set/p' "$N"
}
whole > "$T/made"
[ "$(sh "$A" "$T/level" "$T/made" 2>&1)" = 1 ] &&
	ok "a config with all $(grep -c '^[A-Z]' "$N") options of the list: built" ||
	bad "a config with every option of the list stops the build: $(sh "$A" "$T/level" "$T/made" 2>&1)"
n=0 was=$fails
for need in $(sed -n 's/^\([A-Z0-9_]*=[yn]\).*/\1/p' "$N"); do
	o=${need%=*}
	case $need in
	*=y) ways="gone # =m" ;;
	*) ways="=y =m" ;;
	esac
	for way in $ways; do
		grep -v "CONFIG_${o}[= ]" "$T/made" > "$T/short"
		case $way in
		=?) echo "CONFIG_$o$way" >> "$T/short" ;;
		'#') echo "# CONFIG_$o is not set" >> "$T/short" ;;
		esac
		n=$((n + 1))
		said=$(sh "$A" "$T/level" "$T/short" 2>&1) && bad "a config with CONFIG_$need wrong ($way) is built"
		[ "$(printf '%s\n' "$said" | grep -c "needs CONFIG_$need,")" = 1 ] && [ "$(printf '%s\n' "$said" | wc -l | tr -d ' ')" = 1 ] ||
			bad "a config with CONFIG_$need wrong ($way) is stopped with other words: $said"
	done
done
[ "$n" -gt 0 ] || bad "no way to break a config was tried: $N"
[ "$fails" != "$was" ] || ok "the same with one of them left out, off or a module, $n ways: stopped each time, with that option's name"
sed 1d "$T/made" > "$T/short"
! sh "$A" "$T/level" "$T/short" > /dev/null 2>&1 &&
	ok "a file that is no made .config, as a defconfig: stopped" || bad "a defconfig passes for the config a kernel was made with"
# A level that went up for a patch, on one board: no line of the list is its
echo 7 > "$T/high"
[ "$(sh "$A" "$T/high" "$T/made" 2>&1)" = 7 ] && ! sh "$A" "$T/high" "$T/short" > /dev/null 2>&1 &&
	ok "a level raised for a repair no option shows: built, and held to the same options" || bad "a raised level: $(sh "$A" "$T/high" "$T/made" 2>&1)"
# A list with nothing on it, or a line that is none, stops every build
mkdir -p "$T/s/scripts" "$T/s/buildroot/board/zyperos"
cp "$A" "$T/s/scripts/"
for line in "" "# a note" "CGROUPS" "CGROUPS=m" "1 CGROUPS=y"; do
	printf '%s\n' "$line" > "$T/s/buildroot/board/zyperos/apps-level.needs"
	! sh "$T/s/scripts/apps-level.sh" "$T/level" "$T/made" > /dev/null 2>&1 || bad "a list of \"$line\" passes a kernel"
done
# Sources that do not name an option Kconfig leaves off
for o in $(sed -n 's/^\([A-Z0-9_]*\)=y named$/\1/p' "$N"); do
	grep -v -e "CONFIG_$o=" -e '^# Auto' "$T/made" > "$T/short"
	! sh "$A" --sources "$T/level" "$T/short" > /dev/null 2>&1 || bad "sources that do not name CONFIG_$o are green"
done
for o in CGROUPS CGROUP_PIDS; do grep -qx "$o=y named" "$N" || bad "$o is not \"named\" on the list"; done
# The TrimUI images take a kernel another command built: it is held to the
# list and to this tree's level again, with the config left beside it
kernel() { printf 'junk\0Linux version 5.15.147 (plastron@plastron) (gcc) %s\0more\n' "$1" > "$T/Image"; }
took() { sh "$A" --image "$T/Image" "${2:-$T/made}" "$1" > /dev/null 2>&1; }
sed 's/^CONFIG_CGROUP_PIDS=y/# CONFIG_CGROUP_PIDS is not set/' "$T/made" > "$T/short"
kernel '#1 zyapps=1 SMP PREEMPT Thu Dec 24 00:00:00 UTC 2026'
took "$T/level" || bad "an image does not take its own tree's kernel"
! took "$T/level" "$T/short" || bad "an image takes a kernel made without the process limit"
! took "$T/level" "$T/none" || bad "an image takes a kernel with no config beside it"
! took "$T/high" || bad "an image of a tree with level 7 takes a kernel that states 1"
! took "$T/none" || bad "an image of a tree with no level takes a kernel that states one"
kernel '#1 SMP PREEMPT Thu Dec 24 00:00:00 UTC 2026'
! took "$T/level" || bad "an image of a tree with level 1 takes a kernel that states none"
took "$T/none" "$T/none" || bad "an image of a tree with no level does not take a kernel that states none"
grep -q '^sh "\$BR2_EXTERNAL_PX2_PATH/\.\./scripts/apps-level\.sh" --image "\$KERNEL/Image" "\$KERNEL/config" "\$BOARD/linux/apps-level" ||$' plastron/buildroot/board/brick/post-image.sh ||
	bad "board/brick/post-image.sh does not look at the kernel it takes"
for c in brick smartpro smartpros; do
	grep -q '^BR2_ROOTFS_POST_IMAGE_SCRIPT=.*/board/brick/post-image.sh"$' "plastron/buildroot/configs/${c}_defconfig" ||
		bad "$c's image is not made by board/brick/post-image.sh, which looks at the kernel it takes"
done
for s in brick smartpros; do
	awk '/^rm -f "\$IMAGES\/Image" "\$IMAGES\/config"$/ { gone = NR }
		/^plastron_lock/ { locked = NR }
		/^[^#]*(wget|sha256sum|patch -p1|tar -C|_defconfig$)/ && !work { work = NR }
		/apps-level\.sh "\$f" "\$OUT\/\.config"/ { look = NR }
		/^cp "\$OUT\/\.config" "\$IMAGES\/config"$/ { kept = NR }
		END { exit !(locked && gone > locked && work > gone && look > gone && kept > look) }' "plastron/scripts/build-$s-kernel.sh" ||
		bad "scripts/build-$s-kernel.sh leaves an earlier build's kernel where its own look can stop it, or no config beside its own"
done
[ "$fails" != "$was" ] || ok "an empty list, sources without a named option, and a TrimUI image over another build's kernel: each refused"
# Every build that can put the word into a kernel looks at its .config
grep -q '^	sh \$(BR2_EXTERNAL_PX2_PATH)/\.\./scripts/apps-level\.sh \$(PLASTRON_APPS_LEVEL_FILE) \$(@D)/\.config > /dev/null$' \
	plastron/buildroot/board/zyperos/apps-level.mk ||
	bad "board/zyperos/apps-level.mk does not hold the kernel's .config to the level"
for s in brick smartpros r36s g350; do
	awk '/^k .*(_defconfig|olddefconfig)$/ { made = NR }
		/apps-level\.sh "\$f" "\$OUT\/\.config" > \/dev\/null \|\| exit 1$/ { look = NR }
		/^k .*Image/ { image = NR }
		END { exit !(made && look > made && image > look) }' "plastron/scripts/build-$s-kernel.sh" ||
		bad "scripts/build-$s-kernel.sh does not hold the made .config to the level before it builds the kernel"
done
# And no option the box's own programs name is off the list
for o in $(grep -oh 'CONFIG_[A-Z0-9_]*' src/zyrun.c src/zyrun.h tools/zyrun.c tools/zyapp.c | sort -u); do
	grep -q "^${o#CONFIG_}=[yn]" "$N" || bad "$o is named by the box's program and is not on $N"
done
for o in $(sed -n 's/^NEEDS="\(.*\)"$/\1/p' tools/appkernel-check.sh); do
	grep -q "^$o=y" "$N" || bad "$o is asked by make check-appkernel and is not on $N"
done

echo "a kernel or a line that does not say it"
# no HANDHELD WHAT VERSION [LEVEL]: zyrun refuses, with its status for it
no() {
	_who=$1 _what=$2
	shift 2
	why=$("$L" "$@" 2>&1 > /dev/null)
	rc=$?
	[ "$rc" = "$LACK" ] && ok "$_who, $_what: refused (${why#*system: })" || bad "$_who, $_what: status $rc, \"$why\""
}
LACK=$("$L" "" > /dev/null 2>&1; echo $?)
[ "$LACK" != 0 ] && [ "$LACK" != 125 ] || bad "no word and no line is status $LACK"
for img in $tools; do
	asks=$(line "$img" APPS_KERNEL)
	said=$(stated "$(flavor_of_device "$img")")
	"$L" "$(text "$said")" "$asks" > /dev/null 2>&1 &&
		ok "$img as it is built: its kernel states what its line asks" ||
		bad "$img as it is built: zyrun refuses its own kernel"
	no "$img" "a kernel with no word" "$(text 1)" "$asks"
	no "$img" "a kernel one level under the line" "$(text "$said")" $((asks + 1))
	no "$img" "a device.sh with no line" "$(text "$said")" ""
	no "$img" "nobody asking for a level" "$(text "$said")"
done

echo "appslevel: $fails failed"
[ "$fails" = 0 ]
