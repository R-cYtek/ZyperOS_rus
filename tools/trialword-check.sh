#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-trialword: the launcher's word that a version started, and whose
# ZyperOS folder a card ends with when a new system does not.
#
# A new system puts its own folder on the card at its first start, on trial
# (ZyperOS/.trial), and the launcher takes it off trial once its home has been
# up for ten seconds (src/sysupdate.c, su_trial_word). When U-Boot goes back
# from that system before then, the folder has to go back with it. The system
# before is an old one and stays as it shipped, so the last word is the new
# launcher's: it leaves the folder on trial where another system runs.
#
# Starts from U-Boot to the home on a scratch card with two slots, every part
# the real one: bootstate.cmd's count, zyperos.init with its paths moved,
# update/apply.sh, and for the system before the one of that version's image
# (fixtures/update-apply), and the launcher's word (tools/trialword.c).
set -u

ROOT=$(cd "$(dirname "$0")/.." && pwd)
INIT=$ROOT/plastron/buildroot/package/zyperos/zyperos.init
BOOT=$ROOT/plastron/buildroot/board/zyperos/bootstate.cmd
OLD_APPLY=$ROOT/tools/fixtures/update-apply
WORD=$ROOT/build-native/trialword
D=$ROOT/build-native/trialword-check
CARD=$D/card
STATE=$D/bootstate.txt
NEW=1.1.3-rc.3
fails=0
ok() { echo "  ok   $*"; }
expect() { # expect WHAT ACTUAL WANTED
	if [ "$2" = "$3" ]; then ok "$1"; else echo "  FAIL $1: got '$2', wanted '$3'"; fails=$((fails + 1)); fi
}

rm -rf "${D:?}"
mkdir -p "$D/bin" || exit 1
echo "/dev/data $CARD exfat rw 0 0" > "$D/mounts"
export ZYPEROS_MOUNTS="$D/mounts" REAL_PATH="$PATH" CUT_COPY="$D/cut-copy"
# The scratch card is no card: a sync here would wait for the computer's disk
printf '#!/bin/sh\n' > "$D/bin/sync"
printf '#!/bin/sh\necho "Filesystem 1K-blocks Used Available Use%% Mounted on"\necho "card 1 1 9000000 1%% /"\n' > "$D/bin/df"
# The power goes in the copy of the image's folder, where CUT_COPY is there
cat > "$D/bin/cp" <<'S'
#!/bin/sh
PATH=$REAL_PATH
if [ -e "$CUT_COPY" ]; then
	for to; do :; done
	case $to in */ZyperOS.next) mkdir -p "$to"; echo half > "$to/launch.sh"; kill -9 $PPID; exit 1 ;; esac
fi
exec cp "$@"
S
chmod +x "$D/bin/sync" "$D/bin/df" "$D/bin/cp"

eval "$(sed -n '/^version_of()/,/^}/p' "$INIT")"
# bootstate.cmd up to its write of bootstate.txt: the rest is the boot screen's
sed -n '1,/fatwrite .*bootstate.txt/p' "$BOOT" > "$D/boot.cmd"
echo fi >> "$D/boot.cmd"
grep -q 'fatwrite .*bootstate.txt' "$D/boot.cmd" || { echo "FAIL no write of bootstate.txt in $BOOT"; exit 1; }

folder() { # folder DIR VERSION: a ZyperOS folder, whose launch.sh says that it ran
	mkdir -p "$1/res"
	echo "$2" > "$1/VERSION"
	echo 1.1.1-rc.11 > "$1/MIN-SYSTEM"
	echo "launcher $2" > "$1/zyperos.elf"
	echo "systems $2" > "$1/systems.cfg"
	echo "echo ran > '$D/ran'" > "$1/launch.sh"
}
# image SLOT SYSTEM APPLY [FOLDER]: the system in a slot, its folder's version
# FOLDER when that is another
image() {
	i=$D/slot-$1
	rm -rf "${i:?}"
	mkdir -p "$i/lib" "$i/seed/Licenses"
	folder "$i/seed/ZyperOS" "${4:-$2}"
	cp "$3" "$i/lib/update-apply.sh"
	printf 'version %s\nupdate 1\ndevice pixel2\n' "$2" > "$i/system"
	version_of "$i/seed/ZyperOS/VERSION" || exit 1
	# /tmp first: the scratch folder may be in it
	sed -e "s|/tmp/|$D/tmp/|g" -e "s|^CARD=.*|CARD=$CARD|" -e "s|^SEED=.*|SEED=$i/seed|" -e "s|^SEED_V=.*|SEED_V=$v|" \
		-e "s|/usr/lib/zyperos/|$i/lib/|g" -e "s|/dev/kmsg|$D/kmsg|g" \
		-e "s|/usr/sbin/|$D/none/|g" -e "s|/etc/default/|$D/none/|g" -e "s|/run/|$D/tmp/|g" \
		"$INIT" > "$i/init"
}
# update OLD: a card that runs OLD in slot a, and a new system in slot b
update() {
	rm -rf "${CARD:?}"
	mkdir -p "$CARD/.userdata/pixel2/update" "$CARD/Saves/GB"
	echo test > "$CARD/.userdata/pixel2/update/update_channel"
	echo "a save" > "$CARD/Saves/GB/game.srm"
	folder "$CARD/ZyperOS" "$1"
	arm "$1"
}
arm() { printf 'slot=b\ntrial=1\ntry=0\nfell=-\na=%s\nb=%s\n' "$1" "$NEW" > "$STATE"; }

# uboot [charger]: which slot starts, and the kernel's line
uboot() {
	(
		devtype=mmc devnum=0 distro_bootpart=1 scriptaddr=0 zy_charge=0 filesize=0
		[ "${1:-}" != charger ] || zy_charge=1
		setenv() { k=$1; shift; eval "$k=\$*"; }
		setexpr() { [ "$1" = zy_state ] || eval "$1=\$(($2 $3 $4))"; }
		itest() { test "$@"; }
		load() { [ -f "$STATE" ]; }
		env() {
			case $1 in
			import) while IFS='=' read -r k x; do eval "$k=\$x"; done < "$STATE" ;;
			export) shift 3; for k in "$@"; do eval "echo \"$k=\$$k\""; done > "$D/state.new" ;;
			esac
		}
		fatwrite() { cp "$D/state.new" "$STATE"; }
		zy_state=state
		. "$D/boot.cmd"
		echo "$slot" > "$D/slot"
		echo "root=/dev/x zyperos.slot=$slot zyperos.trial=$trial$([ $zy_charge = 0 ] || echo " zycharge=1")" > "$D/cmdline"
	)
	read -r slot < "$D/slot"
}
# start [charger]: to the launcher's first frame, no word yet
start() {
	uboot "$@"
	rm -rf "${D:?}/tmp"
	mkdir -p "$D/tmp"
	rm -f "$D/ran"
	: > "$D/kmsg"
	# The braces: a start that is cut is a line of the shell's own
	{
		ZYPEROS_UPDATE_SYSTEM=$D/slot-$slot/system ZYPEROS_UPDATE_CMDLINE=$D/cmdline PATH="$D/bin:$PATH" \
			sh "$D/slot-$slot/init" start
	} > /dev/null 2>&1
	[ ! -e "$CUT_COPY" ] || { rm -f "$CUT_COPY"; return; }
	for i in 1 2 3 4 5 6 7 8 9 10; do [ -e "$D/ran" ] && break; sleep 0.1; done
	[ -e "$D/ran" ] || { echo "  FAIL no launcher started"; fails=$((fails + 1)); }
}
# home: ten seconds of it. The launcher's word, and zyperos-update confirm's,
# which keeps the system that runs (held by check-update)
home() {
	word=$("$WORD" "$CARD/ZyperOS" "$D/slot-$slot/system" "$D/cmdline" 2>> "$D/log")
	sed -i.bak -e 's/^trial=.*/trial=0/' -e 's/^try=.*/try=0/' -e 's/^fell=.*/fell=-/' "$STATE"
}
card() { # SYSTEM THAT RAN/ITS FOLDER/COUNT/THE ONE BEFORE
	echo "$(sed -n 's/^version //p' "$D/slot-$slot/system")/$(cat "$CARD/ZyperOS/VERSION")/$(cat "$CARD/ZyperOS/.trial" 2> /dev/null)/$(cat "$CARD/ZyperOS.prev/VERSION" 2> /dev/null)"
}
# stays WHAT WANTED: the same after four more starts, one of them a charger's
stays() {
	for n in "" charger "" ""; do
		start $n; home
		[ "$(card)" = "$2" ] || break
	done
	expect "$1" "$(card)" "$2"
}
no_prev() { rm -rf "${CARD:?}/ZyperOS.prev"; }

image b "$NEW" "$ROOT/update/apply.sh"
for old in 1.1.2 1.1.3-rc.2; do
	echo "$old to $NEW"
	# The file is that image's, byte for byte, where its tag is here
	if git -C "$ROOT" show "v$old:update/apply.sh" > "$D/tag" 2> /dev/null; then
		cmp -s "$D/tag" "$OLD_APPLY/$old.sh" && ok "fixtures/update-apply/$old.sh is $old's" ||
			expect "fixtures/update-apply/$old.sh" "another file" "$old's"
	fi
	image a "$old" "$OLD_APPLY/$old.sh"

	update "$old"; start; home
	expect "a good update: off trial after its first home" "$word $(card)" "off $NEW/$NEW//$old"
	stays "  ...and it stays" "$NEW/$NEW//$old"
	update "$old"; start charger
	expect "a good update, its first start a charger's: on trial" "$(card)" "$NEW/$NEW/0/$old"
	home
	expect "  ...POWER on the charging screen, and the home: off trial" "$word $(card)" "off $NEW/$NEW//$old"
	stays "  ...and it stays" "$NEW/$NEW//$old"

	# Roll Back, as zyperos-update asks for it: the slot and the folder
	sed -i.bak -e 's/^slot=.*/slot=a/' "$STATE"
	echo "$old $old" > "$CARD/.userdata/pixel2/update/rollback"
	start; home
	expect "Roll Back after it" "$word $(card)" "off $old/$old//$NEW"
	stays "  ...and it stays" "$old/$old//$NEW"

	update "$old"; start; start; start; home
	expect "the new system fails twice: U-Boot and the folder go back" "$word $(card)" "off $old/$old//"
	stays "  ...and it stays" "$old/$old//"

	# The third start writes the fall back down, and the power goes before the
	# system is there
	update "$old"; start; start; uboot; start charger; home
	expect "the power goes as U-Boot goes back, then a charger's start and its home: still on trial" \
		"$word $(card)" "stays $old/$NEW/2/$old"
	start; home
	expect "  ...the next start takes the folder back" "$word $(card)" "off $old/$old//"
	stays "  ...and it stays" "$old/$old//"

	# One start of the new system is spent in the copy of its folder
	update "$old"; : > "$CUT_COPY"; start
	expect "the new system's first start is cut in the copy" "$(card)" "$NEW/$old//"
	start; start; home; start; home
	expect "  ...its second one fails: the folder goes back with the system" "$word $(card)" "off $old/$old//"
	stays "  ...and it stays" "$old/$old//"
	expect "  ...went back once" "$(grep -c 'went back to' "$CARD/.userdata/pixel2/update/log")" 1
	expect "  ...the player's save as it was" "$(cat "$CARD/Saves/GB/game.srm")" "a save"
	arm "$old"; start; home
	expect "  ...and the same update again, a good one" "$word $(card)" "off $NEW/$NEW//$old"

	# Nothing to go back to: the count ends by itself
	update "$old"; start; start; no_prev; start; home; start; home; start; home
	expect "no folder to go back to: it is kept, and off trial in the end" "$word $(card)" "off $old/$NEW//"
done

echo "a later system falls back to this one"
image a 1.1.3-rc.3 "$ROOT/update/apply.sh"
NEW=1.1.3
image b "$NEW" "$ROOT/update/apply.sh"
update 1.1.3-rc.3; start; start; uboot; start charger
expect "the charger's start takes the folder back before the home" "$(card)" "1.1.3-rc.3/1.1.3-rc.3//"
home; stays "  ...and it stays" "1.1.3-rc.3/1.1.3-rc.3//"
update 1.1.3-rc.3; start; start; uboot; no_prev; start charger
expect "  ...with no folder to go back to, it is not counted" "$(card)" "1.1.3-rc.3/$NEW/2/"

echo "images and folders made by hand"
# A test image whose system and folder have different names
NEW=1.1.3-dev.7
image a 1.1.3-rc.2 "$OLD_APPLY/1.1.3-rc.2.sh"
image b "$NEW" "$ROOT/update/apply.sh" 1.1.4
update 1.1.3-rc.2; start; home
expect "a folder with another name than its system: off trial" "$word $(card)" "off $NEW/1.1.4//1.1.3-rc.2"
stays "  ...and it stays" "$NEW/1.1.4//1.1.3-rc.2"
# word WHAT WANTED TRIAL SYSTEM-OF-THE-FOLDER [CMDLINE [SYSTEM-FILE]]: on the
# system 1.1.3, "-" for a file that is not there
printf 'version 1.1.3\nupdate 1\n' > "$D/system"
word() {
	rm -rf "${D:?}/f"
	folder "$D/f" 1.1.3-mine
	[ "$3" = - ] || echo "$3" > "$D/f/.trial"
	[ "$4" = - ] || echo "$4" > "$D/f/.system"
	echo "${5:-zyperos.slot=a zyperos.trial=0}" > "$D/cmdline"
	expect "$1" "$("$WORD" "$D/f" "${6:-$D/system}" "$D/cmdline" 2> /dev/null) $(cat "$D/f/.trial" 2> /dev/null || echo -)" "$2"
}
word "a folder that does not say its system (.system): off trial, as ever" "off -" 1 -
word "  ...one that says nothing in it" "off -" 1 ""
word "  ...the system's own" "off -" 0 1.1.3
word "  ...another system's" "stays 1" 1 1.1.4
word "  ...another candidate's" "stays 0" 0 1.1.3-rc.3
word "no system file, as in the Simulator on a computer" "off -" 1 1.1.4 "" "$D/none"
word "kept already, on the system before: not put on trial again" "off -" - 1.1.4
word "a start for one time says nothing" "stays 1" 1 1.1.3 "zyperos.slot=a zyperos.once=1"

[ "$fails" = 0 ] || { echo "check-trialword: $fails failed"; exit 1; }
echo "check-trialword: all passed"
