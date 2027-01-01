#!/bin/sh
# The R36S's quick loader without a handheld (plastron's package/quickload and
# board/r36s/bootloader): what the image puts where, and quickload itself on a
# made-up card. It may write two sectors, 16384 and 18432, only on the chip and
# memory it was built for, only over a loader area that is whole, and nothing from 24576 on. QUICKLOAD=FILE tries another
# quickload, for a red run; FIRST=1 stops at the first fault.
set -u
cd "$(dirname "$0")/.."
B=plastron/buildroot/board/r36s
Q=${QUICKLOAD:-plastron/buildroot/package/quickload/src/quickload.sh}
fails=0 rows=0
ok() { echo "  ok   $1"; rows=$((rows + 1)); }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); [ -z "${FIRST:-}" ] || exit 1; }
is() { if eval "$2"; then ok "$1"; else bad "$1"; fi; }
T=$(mktemp -d "${TMPDIR:-/tmp}/quickload-check.XXXXXX") || exit 1
trap 'rm -rf "$T"' EXIT
# The made-up cards have to be what they are said to be: a copy or a write of the check's own that fails (a full disk) ends it, from a pipe too
trap 'echo "quickload: STOP: a copy or a write of the check itself failed after $rows rows"; exit 2' TERM
cp() { command cp "$@" || kill -TERM $$; }
dd() { command dd "$@" || case "$*" in *of=*) kill -TERM $$ ;; esac; }
mkdir -p "$T/bin" "$T/lib"
printf '#!/bin/sh\ncat "%s/reg.$1" 2> /dev/null\n' "$T" > "$T/bin/devmem"
printf '#!/bin/sh\n[ ! -e "%s/busy" ]\n' "$T" > "$T/bin/flock"
for p in usleep sync; do printf '#!/bin/sh\n' > "$T/bin/$p"; done
printf '#!/bin/sh\necho "zyquick $*" >> "%s/said"\n' "$T" > "$T/lib/zyquick"
printf '#!/bin/sh\necho "write $1" >> "%s/said"\n' "$T" > "$T/lib/zyquick-write"
chmod +x "$T/bin/"* "$T/lib/"*
cp $B/bootloader/quick.sums "$T/lib/"
# The card's first 16 MiB as post-image.sh makes them
dd if=/dev/zero of="$T/whole" bs=512 count=32768 2> /dev/null
dd if=plastron/buildroot/board/px2/bootloader/u-boot-px2.bin of="$T/whole" bs=512 seek=64 conv=notrunc 2> /dev/null
is "the place at 25600 is empty in today's file" '[ "$(dd if="$T/whole" bs=512 skip=25600 count=3072 2> /dev/null | tr -d "\\0" | wc -c)" -eq 0 ]'
dd if=$B/bootloader/quick.bin of="$T/whole" bs=512 seek=26624 conv=notrunc 2> /dev/null
# A card keeps its loader when System Update brings a newer system, so the record's form is a promise: another form, another magic word
is "the record's form is the one of its magic word" 'grep -q "^$(sed -n "s/^#define ZYQ_MAGIC[^\"]*\"\([A-Z0-9]*\)\".*/\1/p" $B/u-boot/quick/zyquick.h) $(sha256sum < $B/u-boot/quick/zyquick.h | cut -c1-64)\$" $B/bootloader/quick.forms'
# The loader's program ends in zeros that quick.bin leaves out: the image and the switch look at the whole 1 MiB, those sectors too
P=$B/post-image.sh
# A program of its own, as the build runs it: inside a condition of this one, set -e would be off and nothing would stop it
{ echo 'set -eu'; sed -n '/u-boot-r36s.bin"$/,/^done/p' "${POSTIMAGE:-$P}"; echo 'echo whole'; } > "$T/part.sh"
part() { mkdir -p "$T/img"; cp "$T/px2" "$T/img/u-boot-px2.bin"; BOARD_DIR=$B BINARIES_DIR=$T/img sh "$T/part.sh" > "$T/part.log" 2>&1; }
cp plastron/buildroot/board/px2/bootloader/u-boot-px2.bin "$T/px2"
is "post-image.sh puts it into the image" 'part && [ "$(dd if="$T/whole" bs=512 skip=64 2> /dev/null | head -c "$(wc -c < "$T/px2")" | sha256sum)" = "$(sha256sum < "$T/img/u-boot-r36s.bin")" ]'
for a in 25600 26624 27700 28000 28671; do
	cp plastron/buildroot/board/px2/bootloader/u-boot-px2.bin "$T/px2"; printf x | dd of="$T/px2" bs=512 seek=$((a - 64)) conv=notrunc 2> /dev/null
	is "post-image.sh stops when something lies at $a" '! part && ! grep -q whole "$T/part.log"'
done
is "the quick loader ends before BL31's second copy" '[ "$(wc -c < $B/bootloader/quick.bin)" -le 1048576 ]'

fresh() {
	rm -rf "$T/boot" "$T/proc"; mkdir -p "$T/boot" "$T/proc/device-tree/chosen"
	rm -f "$T/said" "$T/busy" "$T/began"; : > "$T/said"
	cp "$T/whole" "$T/card"; cp "$T/card" "$T/was"
	printf 'Game Console R36S\0' > "$T/proc/device-tree/model"
	echo "zyperos.slot=a zyperos.trial=0" > "$T/proc/cmdline"
	echo "zy_board_id=v21" > "$T/boot/r36s-boot.txt"
	echo 0x4000 > "$T/reg.0xff630004"; echo 0x7fff > "$T/reg.0xff010208"; echo 0x30000001 > "$T/reg.0xff01020c"; echo 4194304 > "$T/unit"
}
S=$Q
go() { PATH="$T/bin:$PATH" CARD="$T/card" LIB="$T/lib" BOOTMNT="$T/boot" PROC="$T/proc" DROP=/dev/null LOCK="$T/lock" RUN="$T/began" UNIT="$T/unit" sh "$S" "$@" > "$T/log" 2>&1; }
begin() { rm -f "$T/began"; go begin; }
same='cmp -s "$T/card" "$T/was"'
# The card with one of its sectors as the whole card has it, or empty, or with the trial's word
whole() { dd if="$T/whole" of="$1" bs=512 skip="$2" seek="$2" count=1 conv=notrunc 2> /dev/null; }
blank() { dd if=/dev/zero of="$1" bs=512 seek="$2" count=1 conv=notrunc 2> /dev/null; }
word() { printf ZYQTRIAL | dd of="$1" bs=512 seek=16384 count=1 conv=sync,notrunc 2> /dev/null; }
# What the card has to be, made from the whole one: on trial, on
cp "$T/whole" "$T/trial"; blank "$T/trial" 18432; word "$T/trial"
cp "$T/whole" "$T/on"; blank "$T/on" 18432; blank "$T/on" 16384
trial='cmp -s "$T/card" "$T/trial"'
now() { cat "$T/boot/quick.txt"; }
# The quick loader's own part of a trial (zyquick.c, q_trial), and that it runs
tried() { whole "$T/card" 18432; whole "$T/card" 16384; : > "$T/proc/device-tree/chosen/zyperos,quick"; }

is "the loader's word is quickload's" '[ "$(sed -n "s/^#define ZYQ_TRIAL.*\"\(.*\)\".*/\1/p" $B/u-boot/quick/zyquick.c)" = ZYQTRIAL ] && [ "$(dd if="$T/trial" bs=512 skip=16384 count=1 2> /dev/null | sha256sum | cut -c1-64)" = "$(sed -n "s/^trial //p" $B/bootloader/quick.sums)" ]'
fresh; begin; begin
is "two starts: nothing written" "$same"
is "two starts: counted" '[ "$(now)" = "starts 2" ]'
begin
is "the third start: copy 2 empty, the trial's word at copy 1, nothing else" "$trial"
is "and the word is trial" '[ "$(now)" = trial ]'
: > "$T/said"; go; is "no record before the trial" '[ ! -s "$T/said" ]'
tried; go; is "nor from the trial's own end, when the launcher was not up long enough" '[ "$(cat "$T/said")" = "write clear" ]'
is "an early end of the trial: counted again, the card as it was" "$same && [ \"\$(now)\" = 'starts 0' ]"
rm "$T/proc/device-tree/chosen/zyperos,quick"; begin; begin; is "two starts of today's loader after it: nothing written" "$same"
begin; is "the third one: the trial again" "$trial"
: > "$T/proc/device-tree/chosen/zyperos,quick"; go; is "an end with the trial's word still there (the charging screen): the trial waits" "$trial && [ \"\$(now)\" = trial ]"
rm "$T/proc/device-tree/chosen/zyperos,quick"; whole "$T/card" 18432; whole "$T/card" 16384; go; is "an end of today's loader's start says nothing about the trial" "$same && [ \"\$(now)\" = trial ]"
begin; is "a trial that hung is never tried again" 'now | grep -q "^never: "'
fresh; begin; begin; begin; tried; : > "$T/said"; begin
is "the trial came home: both empty, nothing else" 'cmp -s "$T/card" "$T/on"'
is "the word is on" '[ "$(now)" = on ]'
is "and its start is told" '[ "$(cat "$T/said")" = "zyquick begin" ]'
third() { fresh; begin; begin; begin; }
third; whole "$T/card" 18432; whole "$T/card" 16384; begin
is "the trial did not come home, today's loader runs: the card as it was" "$same"
is "and never again" 'now | grep -q "^never: "'
begin; begin; begin; is "and nothing is written after it" "$same"
third; : > "$T/proc/device-tree/chosen/zyperos,quick"; : > "$T/said"; begin
is "a start with the word still there (the charging screen): nothing written, the trial waits" "$trial && [ \"\$(now)\" = trial ] && [ ! -s \"\$T/said\" ]"
for l in zy_quick=0 zy_pmicrst=0; do
	third; echo "$l" >> "$T/boot/r36s-boot.txt"; tried; begin; is "$l in the trial: today's loader is back" "$same"; is "$l in the trial: said" '[ "$(now)" = "starts 0" ]'
	third; echo "$l" >> "$T/boot/r36s-boot.txt"; : > "$T/proc/device-tree/chosen/zyperos,quick"; begin; is "$l with the word still there: today's loader is back" "$same"
done
for a in 16400 18500 20500 22600 24600 26700 27700 28700; do
	third; tried; printf x | dd of="$T/card" bs=512 seek=$a conv=notrunc 2> /dev/null; begin
	is "a changed byte at $a in the trial: copy 1 stays" '[ "$(dd if="$T/card" bs=512 skip=16384 count=1 2> /dev/null | sha256sum)" = "$(dd if="$T/whole" bs=512 skip=16384 count=1 2> /dev/null | sha256sum)" ] && ! now | grep -q "^on"'
done
third; whole "$T/card" 18432; begin
is "a cut between the switch's two writes, copy 2 starts today's loader: the card as it was" "$same"
is "and never again" 'now | grep -q "^never: "'
fresh; echo on > "$T/boot/quick.txt"; blank "$T/card" 18432; begin
is "copy 1 a loader again with \"on\" (a cut before the clearing): copy 2 comes back, no second try" "$same"
begin; is "and it stays so" "$same"

fresh; go begin; go begin; go begin
is "a launcher that starts again in one start counts once" '[ "$(cat "$T/boot/quick.txt")" = "starts 1" ]'

never() { # WHAT: three starts write nothing on the card
	begin; begin; begin; is "$1" "$same"; }
why() { # WHAT WORDS: the log said in one line why the card is not switched on
	is "$1: the log says why, in one line" '[ "$(grep -c "^quickload: not switched on: " "$T/log")" = 1 ] && grep -q "^quickload: not switched on: .*'"$2"'" "$T/log"'; }
# Every board of the family, by its own lines in the image's own file and with its tree's own name, is switched on and comes home
file() { cp $B/r36s-boot.txt "$T/boot/r36s-boot.txt"; for l in "$@"; do echo "$l" >> "$T/boot/r36s-boot.txt"; done; }
model() { sed -n 's/^[[:space:]]*model = "\(.*\)";.*/\1/p' "$B/$1" | head -n 1; }
every() { # NAME TREE HANDHELD LINES
	fresh; m=$(model "$2"); [ -n "$m" ] || bad "$1: no model in $2"; printf '%s\0' "$m" > "$T/proc/device-tree/model"; h=$3; n=$1; shift 3; file "$@"
	[ -z "$h" ] || echo "zyperos.slot=a zyperos.trial=0 zyperos.handheld=$h" > "$T/proc/cmdline"
	begin; begin; begin; is "$n ($m): the third start switches" "$trial"
	tried; begin; is "$n: its trial comes home" 'cmp -s "$T/card" "$T/on"'
	: > "$T/said"; go; is "$n: its session ends with a record" '[ "$(cat "$T/said")" = "zyquick " ]'; }
own=dts/rk3326-gameconsole-r36s.dts
every "a card that names no board" $own ""
every "a V12" $own "" zy_panel=4 zy_board_id=v12-panel4
every "a V21" $own "" zy_panel=4v22 zy_light=green zy_board_id=v21
every "a V22" $own "" zy_panel=4v22 zy_board_id=v22
every "a V30" $own "" zy_panel=4v22 zy_light=blue zy_board_id=v30
every "a panel of the owner's own" $own "" zy_panel=mine
every "a motor added" $own "" zy_panel=4v22 zy_board=motor zy_board_id=v21
every "an R36S Plus" $own r36splus zy_panel=plus
every "an R36H" $own r36h zy_panel=4v22 zy_handheld=r36h
every "an RGB20S" overlays/board-rgb20s.dts rgb20s zy_panel=rgb20s zy_board=rgb20s
every "an R36XX" overlays/board-r36xx.dts r36xx zy_panel=4v22 zy_board=r36xx zy_board_id=r36xx-v21
every "an R46H V20" overlays/board-r46h.dts r46h zy_panel=r46h zy_board=r46h zy_handheld=r46h
every "an R46H V22" overlays/board-r46hv22.dts r46h zy_panel=r46hv22 zy_board=r46hv22 zy_handheld=r46h
every "an R36H Pro Max" overlays/board-r45hv22.dts r36hpromax zy_panel=r45hv22 zy_board=r45hv22 zy_handheld=r36hpromax
for o in $B/overlays/clone-*.dts; do
	o=${o##*/}; o=${o%.dts}; id=${o#clone-}
	h=$(awk -v id="$id" '$1 !~ /^#/ { for (i = 2; i <= NF; i++) if ($i == id && $1 != "r36s") print $1 }' config/family-boards)
	every "a clone, $id" "overlays/$o.dts" "$h" "zy_clone=$id"
done
# Held off by its owner's line, or by a file that cannot be asked
for l in zy_quick=0 " zy_quick=0" "zy_quick= 0" zy_pmicrst=0 zy_dtb=rk3326-gameconsole-r36s.dtb zy_overlay=overlays/mine.dtbo; do
	fresh; file zy_board_id=v21 "$l"; never "\"$l\""; why "\"$l\"" "r36s-boot.txt says.*zy_"
	fresh; printf '#zy_board_id=v21\r\n%s\r\nzy_panel=4\r\n' "$l" > "$T/boot/r36s-boot.txt"; never "\"$l\" in a file of Windows's"
	fresh; file; printf '%s' "$l" >> "$T/boot/r36s-boot.txt"; never "\"$l\" with no end of line"
done
fresh; file zy_quick=0 zy_quick=1; never "zy_quick=0 with another zy_quick line below it"
for l in zy_quick= zy_quick=1 zy_pmicrst=1 zy_dtb= zy_overlay= "zy_board_id=" "zy_board_id=not-sure" "#zy_quick=0"; do
	fresh; file "$l"; begin; begin; begin; is "\"$l\" holds nothing off" "$trial"
done
fresh; rm "$T/boot/r36s-boot.txt"; never "no r36s-boot.txt"; why "no r36s-boot.txt" "did not read"
fresh; : > "$T/boot/r36s-boot.txt"; never "an empty r36s-boot.txt"; why "an empty r36s-boot.txt" "not whole"
fresh; file zy_quick=0; head -c 3000 "$T/boot/r36s-boot.txt" > "$T/cut"; cp "$T/cut" "$T/boot/r36s-boot.txt"; never "a cut r36s-boot.txt"; why "a cut r36s-boot.txt" "not whole"
fresh; rm "$T/boot/r36s-boot.txt"; mkdir "$T/boot/r36s-boot.txt"; never "an r36s-boot.txt that does not read"; why "one that does not read" "did not read"
is "the board's name is the last line of the image's r36s-boot.txt, so a cut file has none" '[ "$(tail -n 1 $B/r36s-boot.txt)" = "#zy_board_id=v21" ] && [ "$(grep -c "^#*zy_board_id=" $B/r36s-boot.txt)" = 1 ]'
is "and the line that holds it off is in it, commented out" 'grep -q "^#zy_quick=0\$" $B/r36s-boot.txt'
# BOARDS, the one line that says for which boards: all, or their names. The names are asked of the kernel's line, as Report a Bug has them
line() { echo "zyperos.slot=a zyperos.trial=0${1:+ zyperos.board=$1}" > "$T/proc/cmdline"; }
is "BOARDS is one line, and it is all or a list of names" '[ "$(grep -c "BOARDS=" "$Q")" = 1 ] && grep -q "^NEED=3 BOARDS=\"\(all\|[a-z0-9:-]*\( [a-z0-9:-]*\)*\)\"\$" "$Q"'
listed() { sed 's/^NEED=3 BOARDS=.*/NEED=3 BOARDS="v21 clone:v2p1 panel:plus none"/' "$Q" > "$T/listed"; S=$T/listed; }
for b in v21 clone:v2p1 panel:plus ""; do
	fresh; listed; line "$b"; begin; begin; begin; S=$Q; is "a list with \"${b:-none}\" in it: the third start switches" "$trial"
done
for b in v2 v22 clone:v2p1a clone:v2 panel:4 v21-2537 "*" all; do
	fresh; listed; line "$b"; never "a list without \"$b\""; S=$Q; why "a list without \"$b\"" "does not have it for the board"
done
fresh; : > "$T/proc/device-tree/chosen/zyperos,quick"; echo on > "$T/boot/quick.txt"; cp "$T/on" "$T/card"; listed; line v30; begin; S=$Q
is "a board that the next version's list leaves out: today's loader is back" 'cmp -s "$T/card" "$T/whole"'; is "and the word is \"starts 0\"" '[ "$(now)" = "starts 0" ]'
fresh; echo "zyperos.slot=b zyperos.trial=1" > "$T/proc/cmdline"; never "a start on trial"
fresh; echo "zyperos.slot=b zyperos.once=1" > "$T/proc/cmdline"; never "a start for one time"
fresh; echo 0xc000 > "$T/reg.0xff630004"; never "another chip"; why "another chip" "RK3326 with DDR3.*0xc000"
fresh; echo 0xdfff > "$T/reg.0xff010208"; never "LPDDR3, as the R36 Ultra X has it"; why "LPDDR3" "RK3326 with DDR3"
fresh; echo 0xffff > "$T/reg.0xff010208"; never "another memory"
fresh; rm "$T/reg.0xff01020c"; never "a register that does not answer"
for u in 8388608 67108864 0 ""; do fresh; echo "$u" > "$T/unit"; never "a write unit of \"$u\""; done
fresh; rm "$T/unit"; never "a card that does not say its write unit"
fresh; echo on > "$T/boot/quick.txt"; never "\"on\" with today's loader: no second try"
fresh; echo "never x" > "$T/boot/quick.txt"; never "a card that says never"
is "and it still says it" '[ "$(cat "$T/boot/quick.txt")" = "never x" ]'
fresh; : > "$T/busy"; never "the boot partition in use"
for a in 16385 16400 18432 18500 20500 22600 24600 26700 27700 28671 28700; do
	fresh; printf x | dd of="$T/card" bs=512 seek=$a conv=notrunc 2> /dev/null; cp "$T/card" "$T/was"; never "a changed byte at $a"
	begin	# the start after the look: counting again would show here
	is "and this version looks no more" 'grep -q "^other $(sha256sum < "$T/lib/quick.sums" | cut -c1-16)\$" "$T/boot/quick.txt"'
done
fresh; echo "other 0123456789abcdef" > "$T/boot/quick.txt"; begin; begin; begin
is "another version's \"other\": this one looks itself" "$trial"
# A write that spoils another place of the card (dd that breaks one byte there), at the switch and at the end of the trial
spoil() { # WRITE PLACE
	printf '#!/bin/sh\nPATH="%s"\ndd "$@"; r=$?\ncase "$*" in *of=*seek=%s*) printf x | dd of="%s" bs=512 seek=%s conv=notrunc 2> /dev/null ;; esac\nexit $r\n' "$PATH" "$1" "$T/card" "$2" > "$T/bin/dd"; chmod +x "$T/bin/dd"; }
one='[ "$(dd if="$T/card" bs=512 skip=16384 count=2048 2> /dev/null | sha256sum)" = "$(dd if="$T/whole" bs=512 skip=16384 count=2048 2> /dev/null | sha256sum)" ]'
for w in 18432 16384; do for a in 20500 22600 24600 26700; do
	fresh; spoil $w $a; begin; begin; begin; rm "$T/bin/dd"
	is "the write at $w spoils $a: copy 1 is there" "$one"; is "and the word is never" 'now | grep -q "^never: "'
	cp "$T/card" "$T/was"; begin; begin; begin; is "and nothing is written again" "$same"
done; done
fresh; spoil 16384 16500; begin; begin; begin; rm "$T/bin/dd"; is "the write at 16384 spoils copy 1 itself: it says never" 'now | grep -q "^never"'
is "and copy 2 is there" '[ "$(dd if="$T/card" bs=512 skip=18432 count=2048 2> /dev/null | sha256sum)" = "$(dd if="$T/whole" bs=512 skip=18432 count=2048 2> /dev/null | sha256sum)" ]'
third; tried; spoil 16384 26700; begin; rm "$T/bin/dd"; is "the last clearing spoils the quick loader: copy 1 is back" "$one"; is "and it says never" 'now | grep -q "^never: "'
first2='[ "$(dd if="$T/card" bs=512 skip=18432 count=1 2> /dev/null | head -c 6)" = LOADER ]'
fresh; spoil 16384 18500; begin; begin; begin; rm "$T/bin/dd"; is "the write at 16384 spoils copy 2: that one keeps its first sector" "$first2"; is "and copy 1 is back" "$one"; is "and it says never" 'now | grep -q "^never: "'
fresh; spoil 18432 18500; begin; begin; begin; rm "$T/bin/dd"; is "the write at 18432 spoils copy 2: copy 1 is back" "$one"; is "and it says never" 'now | grep -q "^never: "'
# The order of the writes: one of today's copies, or the trial's word, stands before the quick loader at every cut
order() { : > "$T/order"; printf '#!/bin/sh\nPATH="%s"\ncase "$*" in *of=*seek=*) a="$*"; a=${a#*seek=}; echo "${a%%%% *}" >> "%s" ;; esac\nexec dd "$@"\n' "$PATH" "$T/order" > "$T/bin/dd"; chmod +x "$T/bin/dd"; }
wrote() { rm "$T/bin/dd"; tr '\n' ' ' < "$T/order"; }
fresh; order; begin; begin; begin; is "the switch writes copy 1, then copy 2" '[ "$(wrote)" = "16384 18432 " ]'
third; tried; order; begin; is "the trial's end writes copy 2, then copy 1" '[ "$(wrote)" = "18432 16384 " ]'
third; tried; printf x | dd of="$T/card" bs=512 seek=20500 conv=notrunc 2> /dev/null; order; begin; is "a trial's end that is not as wanted writes nothing" '[ -z "$(wrote)" ]'
for a in 16384 18432; do
	third; tried; printf x | dd of="$T/card" bs=512 seek=$a conv=notrunc 2> /dev/null; order; begin
	is "nor with the first sector at $a not today's" '[ -z "$(wrote)" ] && grep -q "^quickload: not as wanted after the trial$" "$T/log"'
done
third; whole "$T/card" 16384; begin; is "a trial's word, copy 1 back and copy 2 not: copy 2 comes back" "$same"
fresh; blank "$T/card" 16384; cp "$T/card" "$T/was"; never "copy 1 empty before the switch: nothing written"; is "and it is no area of this version" 'now | grep -q "^other "'

# With the quick loader running: copy 1 cleared, "on"
quick() { fresh; : > "$T/proc/device-tree/chosen/zyperos,quick"; echo on > "$T/boot/quick.txt"; cp "$T/on" "$T/card"; cp "$T/card" "$T/was"; }
fresh; go; is "no quick loader: no record" '[ ! -s "$T/said" ]'
quick; begin; is "its start is told" '[ "$(cat "$T/said")" = "zyquick begin" ]'; is "nothing else is written" "$same"
is "the log says who started it: the quick loader, without a record" 'grep -q "^quickload: started by the quick loader, the normal way\$" "$T/log"'
quick; echo "zyperos.slot=a zyperos.trial=0 zyperos.quick=1" > "$T/proc/cmdline"; begin; is "and by its record" 'grep -q "^quickload: started by the quick loader, by its record\$" "$T/log"'
fresh; begin; is "and nothing of it with today's loader" '! grep -q "started by" "$T/log"'
quick; go; is "its record at the end" '[ "$(cat "$T/said")" = "zyquick " ]'
# A card with "on", copied whole to one of a larger write unit: no record there, and no loader write
for u in 8388608 67108864 0 ""; do
	quick; echo "$u" > "$T/unit"; begin; is "a copy on a card with a write unit of \"$u\": its start is not told" '[ ! -s "$T/said" ]'
	go; is "and it gets no record" '[ "$(cat "$T/said")" = "write clear" ]'; is "and no loader is written" "$same"
done
quick; echo 8388608 > "$T/unit"; echo zy_quick=0 >> "$T/boot/r36s-boot.txt"; begin; is "zy_quick=0 works on such a copy too" 'cmp -s "$T/card" "$T/whole"'
for w in "never: x" "starts 0" "starts 2" "other 0123456789abcdef" ""; do
	quick; echo "$w" > "$T/boot/quick.txt"; go; is "\"$w\": the record goes" '[ "$(cat "$T/said")" = "write clear" ]'; is "\"$w\": no loader write at the end of a session" "$same"
	: > "$T/said"; begin; is "\"$w\": the start is not told" '[ ! -s "$T/said" ]'; is "\"$w\": today's loader is back" 'cmp -s "$T/card" "$T/whole"'
	case $w in never*) v=$w ;; *) v="starts 0" ;; esac; is "\"$w\": the word is \"$v\"" '[ "$(cat "$T/boot/quick.txt")" = "$v" ]'
done
quick; echo "never again: x" > "$T/boot/quick.txt"; begin; is "a write back that failed is not tried again" "$same"
quick; rm "$T/boot/quick.txt"; begin; is "no quick.txt: today's loader is back" 'cmp -s "$T/card" "$T/whole"'
quick; printf '#!/bin/sh\nPATH="%s"\ncase "$*" in *skip=20480*seek=16384*) exit 0 ;; esac\nexec dd "$@"\n' "$PATH" > "$T/bin/dd"; chmod +x "$T/bin/dd"; echo zy_quick=0 >> "$T/boot/r36s-boot.txt"; begin; rm "$T/bin/dd"
is "the card does not take the write back: said, and no second try" 'grep -q "^never again" "$T/boot/quick.txt"'
quick; echo 0xc000 > "$T/reg.0xff630004"; begin; go; is "another chip: no record" '[ ! -s "$T/said" ]'
for l in zy_quick=0 zy_pmicrst=0; do
	quick; echo "$l" >> "$T/boot/r36s-boot.txt"; go; is "$l: the record goes" '[ "$(cat "$T/said")" = "write clear" ]'; is "$l: no loader write at the end of a session" "$same"
	begin; is "$l: today's loader is back, byte for byte" 'cmp -s "$T/card" "$T/whole"'; is "$l: said" '[ "$(cat "$T/boot/quick.txt")" = "starts 0" ]'
done
# Copy 3 or copy 4 alone is good: copy 1 comes from that one. Neither: nothing is written
back1='[ "$(dd if="$T/card" bs=512 skip=16384 count=4096 2> /dev/null | sha256sum)" = "$(dd if="$T/whole" bs=512 skip=16384 count=4096 2> /dev/null | sha256sum)" ]'
for a in 20480 20500 22528 22600; do
	quick; echo zy_quick=0 >> "$T/boot/r36s-boot.txt"; printf x | dd of="$T/card" bs=512 seek=$a conv=notrunc 2> /dev/null; begin; is "off with a changed byte at $a: copies 1 and 2 come from the other one" "$back1"
done
quick; echo zy_quick=0 >> "$T/boot/r36s-boot.txt"; for a in 20500 22600; do printf x | dd of="$T/card" bs=512 seek=$a conv=notrunc 2> /dev/null; done; cp "$T/card" "$T/was"; begin; is "off with copies 3 and 4 both changed: nothing written" "$same"
quick; sed 's/^today .*/today 0/; s/^today-rest .*/today-rest 0/' "$T/lib/quick.sums" > "$T/lib/n"; cp "$T/lib/quick.sums" "$T/lib/k"; mv "$T/lib/n" "$T/lib/quick.sums"; echo zy_quick=0 >> "$T/boot/r36s-boot.txt"; begin; mv "$T/lib/k" "$T/lib/quick.sums"; is "off by a system with other sums: copies 3 and 4 are the same, so today's loader is back" 'cmp -s "$T/card" "$T/whole"'
for a in 16384 16400; do
	quick; echo zy_quick=0 >> "$T/boot/r36s-boot.txt"; printf x | dd of="$T/card" bs=512 seek=$a conv=notrunc 2> /dev/null; cp "$T/card" "$T/was"; whole "$T/was" 18432; begin; is "off with a changed byte at $a: copy 2 is back and nothing else" "$same"
done
for a in 18432 18500; do
	quick; echo zy_quick=0 >> "$T/boot/r36s-boot.txt"; printf x | dd of="$T/card" bs=512 seek=$a conv=notrunc 2> /dev/null; cp "$T/card" "$T/was"; whole "$T/was" 16384; begin; is "off with a changed byte at $a: copy 1 is back and nothing else" "$same"
done
quick; echo zy_quick=0 >> "$T/boot/r36s-boot.txt"; echo "zyperos.slot=b zyperos.trial=1" > "$T/proc/cmdline"; begin; is "off waits for a start that is no trial" "$same"

# The record's own script (zyquick) on a made-up boot partition: the launcher runs its begin with the player's time zone set, and the end of a
# session runs it with none, which is UTC there. Both have to come to the same list of what the start was made of, or no record is ever written
Z=$T/zone; mkdir -p "$Z/proc/device-tree/chosen" "$Z/proc/sys/vm" "$Z/run/zyquick/a" "$Z/run/zyquick/overlays" "$Z/sys/class/block/mmcblk0p1" "$Z/sys/firmware" "$Z/tmp" "$Z/bin"
: > "$Z/proc/device-tree/chosen/zyperos,quick"; echo "root=x zyperos.slot=a zyperos.trial=0" > "$Z/proc/cmdline"; echo 32768 > "$Z/sys/class/block/mmcblk0p1/start"
for f in boot.scr a/Image a/x.dtb overlays/y.dtbo; do echo "$f" > "$Z/run/zyquick/$f"; done
for p in mount umount flock usleep sync; do printf '#!/bin/sh\n' > "$Z/bin/$p"; done
# busybox's ls -l --full-time gives a file's time in the caller's zone
printf '#!/bin/sh\nfor d; do :; done\nfor f in "$d"/*; do echo "$(date -r "$f" "+%%Y-%%m-%%d %%H:%%M:%%S %%z") ${f##*/}"; done\n' > "$Z/bin/ls"
printf '#!/bin/sh\necho "$1" >> "%s/said"\n[ "$1" != tree ] || echo tree > "$3"\n' "$Z" > "$Z/bin/write"
chmod +x "$Z/bin/"*
# Its folders are the made-up ones: in one pass, as the made-up place may lie under /tmp itself
sed -E "s#(^|[^A-Za-z0-9_.])/(proc|run|sys|tmp)/#\\1$Z/\\2/#g" "${ZYQUICK:-$(dirname "$Q")/zyquick.sh}" > "$Z/zyquick"
zone() { : > "$Z/said"; (unset TZ; [ -z "$1" ] || export TZ="$1"; PATH="$Z/bin:$PATH" ZYQ_WRITE="$Z/bin/write" sh "$Z/zyquick" begin) 2> /dev/null; (export TZ=UTC0; PATH="$Z/bin:$PATH" ZYQ_WRITE="$Z/bin/write" sh "$Z/zyquick") 2> /dev/null; }
for z in "" America/Sao_Paulo Asia/Tokyo Asia/Kolkata; do
	zone "$z"; is "the session's end writes the record, the launcher's zone ${z:-not set}" '[ "$(tr "\n" " " < "$Z/said")" = "tree record " ]'
done
( export TZ=UTC0; PATH="$Z/bin:$PATH" ZYQ_WRITE="$Z/bin/write" sh "$Z/zyquick" begin ) 2> /dev/null; echo other >> "$Z/run/zyquick/a/x.dtb"; : > "$Z/said"
( export TZ=UTC0; PATH="$Z/bin:$PATH" ZYQ_WRITE="$Z/bin/write" sh "$Z/zyquick" ) 2> /dev/null
is "and none after a change to the device tree" '[ "$(cat "$Z/said")" = clear ]'

[ $fails -eq 0 ] || { echo "quickload: $fails failed"; exit 1; }
echo "quickload: all fine, $rows rows"
