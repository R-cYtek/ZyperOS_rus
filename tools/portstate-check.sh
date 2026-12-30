#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-portstate: a port's save states from outside the port
# (tools/portstate.c), as far as a machine without CRIU and a display can
# hold it. The saves and loads themselves run in the Simulator VM, where a
# real port is saved, loaded and resumed.
#
# 1. The image carries it where it saves ports: mk/cross.mk builds
#    it for the helper "ports", plastron's package/zyperos puts it in
#    /usr/lib/zyperos of an image with the SDL2 it needs.
# 2. On Linux, it and the check's two sides (tools/portstate-check.c) build
#    with every warning an error, as the device's build does.
# 3. On Linux: it ends with its script's exit status, with and without a
#    process number space of its own. As root (sudo -n where it may), with a
#    number space: the socket answers "no notlisted" to can and to save for
#    a script that is on no list, "none" to why, "back" to goon with nothing
#    let go, "no failed" to a word it does not know, leaves no state behind,
#    and TERM ends the script with it. A game that runs in its own folder
#    below the port scripts' can be saved; one in any wider folder, in the
#    system's or elsewhere cannot. Elsewhere it says what it skipped.
set -u
cd "$(dirname "$0")/.."
. tools/check-as-root.sh
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
echo "check-portstate: tools/portstate.c"

# 1.
grep -q '^\$(BUILD)/portstate: \$(PORTSTATE_SRC) src/procstates.h src/leftover.h src/safemove.h$' mk/cross.mk &&
	grep -q '\$(if \$(filter ports,\$(ZYDEV_HELPERS)),\$(BUILD)/portstate)' mk/cross.mk &&
	ok "mk/cross.mk builds portstate for the helper \"ports\"" ||
	bad "mk/cross.mk does not build portstate for the helper \"ports\""
Z=plastron/buildroot/package/zyperos/zyperos.mk
grep -q '$(INSTALL) -D -m 0755 $(@D)/$(ZYPEROS_BUILD_DIR)/portstate $(TARGET_DIR)/usr/lib/zyperos/portstate' $Z &&
	grep -q '$(if $(BR2_PACKAGE_SDL2_STATES),$(ZYPEROS_INSTALL_PORTSTATE))' $Z &&
	ok "plastron's package/zyperos puts portstate in /usr/lib/zyperos beside sdl2-states" ||
	bad "plastron's package/zyperos does not put portstate in /usr/lib/zyperos beside sdl2-states"

if [ "$(uname -s)" != Linux ]; then
	echo "  skipped: the build and the runs, portstate is a Linux program (this is $(uname -s))"
	[ "$fails" -eq 0 ] && { echo "check-portstate: ok"; exit 0; }
	echo "check-portstate: $fails failure(s)"; exit 1
fi

# 2.
B=build-native
mkdir -p $B
SRC="tools/portstate.c diatom/src/procfile.c diatom/src/statekey.c diatom/src/statefile.c diatom/vendor/lz4/lz4.c"
${CC:-cc} -O2 -Wall -Wextra -Werror -std=gnu11 -iquote src -iquote diatom/src -iquote diatom/vendor/lz4 -o $B/portstate $SRC &&
	${CC:-cc} -O2 -Wall -Wextra -Werror -std=gnu11 -o $B/portstate-check tools/portstate-check.c &&
	ok "portstate and portstate-check build with no warning" ||
	{ bad "portstate or portstate-check does not build"; echo "check-portstate: $fails failure(s)"; exit 1; }

# 3.
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
printf '#!/bin/bash\nexit 7\n' > "$T/seven.sh"
printf '#!/bin/bash\necho started > "%s/started"\nsleep 30\n' "$T" > "$T/sleeps.sh"
chmod +x "$T/seven.sh" "$T/sleeps.sh"
"$PWD/$B/portstate" run --sock "$T/s.sock" --work "$T/work" -- /bin/bash "$T/seven.sh" 2> "$T/plain.err"
rc=$?
[ "$rc" = 7 ] && ok "its exit status is the script's (7), started as this user" || bad "its exit status was $rc, not the script's 7"

# Back after a power-off (--back): a state that does not load starts nothing, and says why. With no --back the script starts
printf '#!/bin/bash\necho ran > "%s/ran"\nexit 7\n' "$T" > "$T/ran.sh"
"$PWD/$B/portstate" run --resume "$T/No.sh.auto.state" --back "$T/back" --sock "$T/s.sock" --work "$T/work" -- /bin/bash "$T/ran.sh" 2> "$T/back.err"
rc=$?
[ "$rc" = 76 ] && [ ! -e "$T/ran" ] && ok "back into a state that is not there: the script is not started" || bad "back into nothing: exit status $rc, not 76$([ -e "$T/ran" ] && echo ", and the script ran")"
[ -n "$(sed -n 1p "$T/back" 2> /dev/null)" ] && [ "$(sed -n 2p "$T/back")" = "$T/No.sh.auto.state" ] && ok "and why, with the state, is left for the launcher" || bad "back into nothing left \"$(tr '\n' '|' < "$T/back" 2> /dev/null)\""
[ ! -e "$T/s.sock" ] && [ ! -e "$T/s.sock.pid" ] && ok "and no socket stays" || bad "back into nothing left its socket"
rm -f "$T/back"
"$PWD/$B/portstate" run --resume "$T/No.sh.auto.state" --sock "$T/s.sock" --work "$T/work" -- /bin/bash "$T/ran.sh" 2> "$T/back.err"
rc=$?
[ "$rc" = 7 ] && [ -e "$T/ran" ] && [ ! -e "$T/back" ] && ok "the same state from a press of A: the script starts" || bad "a press of A with no state: exit status $rc, not the script's 7"

SUDO=
[ "$(id -u)" = 0 ] || { sudo -n true 2> /dev/null && SUDO="sudo -n"; }
if [ "$(id -u)" != 0 ] && [ -z "$SUDO" ]; then
	echo "  skipped: the socket's and the folders' rows need root, and sudo asks for a password"
elif ! $SUDO unshare --pid --fork true 2> /dev/null; then
	echo "  skipped: the socket's and the folders' rows, this root may not make a process number space (a container without the right)"
else
	$SUDO "$PWD/$B/portstate" run --sock "$T/r.sock" --work "$T/rwork" -- /bin/bash "$T/seven.sh" 2> "$T/root.err"
	rc=$?
	[ "$rc" = 7 ] && ok "its exit status is the script's (7), in a number space of its own" || bad "in a number space its exit status was $rc, not 7"
	$SUDO env PORTSTATE_LIST="$T/empty-list" "$PWD/$B/portstate" run --sock "$T/r.sock" --work "$T/rwork" -- /bin/bash "$T/sleeps.sh" 2> "$T/run.err" &
	i=0
	while [ ! -f "$T/started" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
	ask() { $SUDO "$PWD/$B/portstate-check" ask "$T/r.sock" "$1" 2> /dev/null; }
	said() { got=$(ask "$1"); [ "$got" = "$2" ] && ok "$3" || bad "$3: it said \"$got\""; }
	said can "no notlisted" "can: no for a script on no list"
	said "save $T/x.1.state" "no notlisted" "save: no for a script on no list"
	[ ! -e "$T/x.1.state" ] && [ ! -e "$T/x.1.state.tmp" ] && ok "and no state is left behind" || bad "a refused save left a file"
	TAB=$(printf '\t')
	said "save $T/x.1.state${TAB}120 3" "no notlisted" "save with its two numbers: read, and no for the same reason"
	said "save $T/x.1.state${TAB}120" "no failed" "save with one number of the two: no failed"
	said "save $T/x.1.state${TAB}12x 3" "no failed" "save with a number that is none: no failed"
	said "save $T/x.1.state${TAB}5 0" "no failed" "save with 0 as its second number: no failed"
	said why none "why: none for a port that was started"
	# A port with gl32's server in its tree is not saved: on the list, and still no
	printf 'sleeps.sh\n' > "$T/list"
	$SUDO pkill -TERM -f "$B/portstate run --sock $T/r.sock" 2> /dev/null
	wait 2> /dev/null
	rm -f "$T/started"
	cp /bin/sleep "$T/gl32-server"
	printf '#!/bin/bash\n"%s/gl32-server" 30 &\necho started > "%s/started"\nsleep 30\n' "$T" "$T" > "$T/sleeps.sh"
	$SUDO env PORTSTATE_LIST="$T/list" "$PWD/$B/portstate" run --sock "$T/r.sock" --work "$T/rwork" -- /bin/bash "$T/sleeps.sh" 2> "$T/run2.err" &
	i=0
	while [ ! -f "$T/started" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
	sleep 0.3
	said can "no gl" "can: no gl for a port whose OpenGL ES gl32's server draws"
	said goon back "goon: back at once with nothing let go"
	said "what is this" "no failed" "a word it does not know: no failed"
	$SUDO pkill -TERM -f "$B/portstate run --sock $T/r.sock" 2> /dev/null
	i=0
	while $SUDO pgrep -f "$T/sleeps.sh" > /dev/null 2>&1 && [ $i -lt 60 ]; do sleep 0.1; i=$((i + 1)); done
	$SUDO pgrep -f "$T/sleeps.sh" > /dev/null 2>&1 && bad "TERM to the helper left its script running" || ok "TERM to the helper ends its script"
	wait 2> /dev/null
	[ ! -e "$T/r.sock" ] && ok "and its socket is gone" || bad "its socket was left"
	# A port that cannot take its devices back after a save (the save itself fails here: there is no CRIU) starts again
	printf 'port.sh\n' > "$T/list"
	printf '#!/bin/bash\necho start >> "%s/starts"\ncd "%s/own" || exit 1\n"%s/portstate-check" port > "%s/port.log"\n' "$T" "$T" "$PWD/$B" "$T" > "$T/port.sh"
	touch "$T/lose"
	mkdir -p "$T/own"
	$SUDO env PORTSTATE_LIST="$T/list" PORT_LOST="$T/lose" DIATOM_CRIU=/bin/false "$PWD/$B/portstate" run --sock "$T/r.sock" --work "$T/rwork" -- /bin/bash "$T/port.sh" 2> "$T/run3.err" &
	i=0
	while [ "$(ask can)" != yes ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
	said "save $T/port.sh.1.state" "no failed" "save: no failed without a CRIU, and the port waits"
	said goon "lost gl
back" "goon to a port that cannot take its devices back: lost, and a port plays"
	i=0
	while [ -S "$T/r.sock" ] && [ "$(ask can)" != yes ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
	said can yes "it is one that can be saved again"
	said why "started gl" "why: started, with the reason"
	[ "$(grep -c start "$T/starts")" = 2 ] && ok "its script was started again, once" || bad "its script was started $(grep -c start "$T/starts") times"
	said "save $T/port.sh.1.state" "no failed" "and the next save is asked of the new one"
	said goon back "which goes on"
	$SUDO pkill -TERM -f "$B/portstate run --sock $T/r.sock" 2> /dev/null
	wait 2> /dev/null
	# Whose files a state carries: only those of the game's own folder, the one
	# right below the folder of the port scripts. The game runs in FOLDER and
	# is asked if it can be saved; with no folder of its own it has no states
	C="$T/card" P="$T/card/Roms/Ports"
	mkdir -p "$P/Mine/conf" "$P/Shelf/Other" "$T/card/ZyperOS" "$T/away/games/Mine" "$T/roms" "$T/deep"
	: > "$P/Shelf/Other Port.sh"
	printf '%s\n' '#!/bin/bash' "cd \"\$RUN_IN\" || exit 1" "\"$PWD/$B/portstate-check\" port > /dev/null" true > "$P/Mine.sh"
	printf 'Mine.sh\n' > "$T/list"
	runs_in() { # FOLDER ANSWER WHAT [WORK FOLDER [ANOTHER LINE FOR THE SOCKET, answered into $also]]
		w=${4:-$T/rwork}
		$SUDO env RUN_IN="$1" PORTSTATE_LIST="$T/list" "$PWD/$B/portstate" run --sock "$T/r.sock" --work "$w" -- /bin/bash "$P/Mine.sh" 2> "$T/in.err" &
		i=0
		while got=$(ask can); [ "$got" = "no starting" ] || [ -z "$got" ]; do [ $i -lt 50 ] || break; sleep 0.1; i=$((i + 1)); done
		[ "$got" = "$2" ] && ok "$3" || bad "$3: it said \"$got\""
		[ -z "${5:-}" ] || also=$(ask "$5")
		$SUDO pkill -TERM -f "$B/portstate run --sock $T/r.sock" 2> /dev/null
		wait 2> /dev/null
		$SUDO rm -rf "$w" "$T/r.sock.pid"
	}
	runs_in "$P/Mine" yes "a game in its own folder beside its script can be saved"
	runs_in "$P/Mine/conf" yes "and one in a folder inside that"
	runs_in "$P" "no failed" "not one in the folder of all the port scripts"
	runs_in "$C/Roms" "no failed" "not one in the folder of all the systems"
	runs_in "$C/ZyperOS" "no failed" "not one in the system's folder"
	runs_in "$C" "no failed" "not one at the card's top"
	runs_in / "no failed" "not one in /"
	runs_in "$T/away/games/Mine" "no failed" "not one in a folder elsewhere"
	runs_in "$P/Shelf/Other" "no failed" "not one below a folder that holds other ports' scripts"
	runs_in "$P/Mine" "no failed" "not one whose folder holds the helper's work folder" "$P/Mine/work"
	# Several start scripts, one folder: the saves of one are the others' too
	printf '#!/bin/bash\n# as MINE does\nGAMEDIR="/roms/ports/Mine2"\ncd "$GAMEDIR"\n' > "$P/Second.sh"
	runs_in "$P/Mine" yes "a script beside it that names another folder, and this one in a comment only, takes nothing"
	printf '#!/bin/bash\nGAMEDIR="/roms/ports/mine"\ncd "$GAMEDIR"\n' > "$P/Second.sh"
	runs_in "$P/Mine" "no failed" "not one whose folder a second start script names, in any case"
	rm "$P/Second.sh"
	"$PWD/$B/portstate" run --saves / --sock "$T/s.sock" --work "$T/work" -- /bin/bash "$T/seven.sh" > /dev/null 2>&1
	[ $? != 7 ] && ok "a caller can name no folder" || bad "a caller can name / for a port's files"
	# The power went in the middle of another port's load: the port that starts
	# next puts that one's files back, and takes no folder of it for its own
	keep_of() { echo "$T/rwork.keep$(printf '%s' "$1" | tr / _)"; } # the folder of port scripts
	cut_load() { # the other port's folder: as a cut load leaves the copy of its files
		K=$(keep_of "${1%/*}")
		$SUDO mkdir -p "$K"
		printf 'before' | $SUDO tee "$K/pfile.0" > /dev/null
		printf '0\t%s\n' "$1/save.txt" | $SUDO tee "$K/saves" > /dev/null
		printf '%s\n' "$1" | $SUDO tee "$K/roots" > /dev/null
		$SUDO touch "$K/whole"
	}
	mkdir -p "$P/Theirs"
	echo after > "$P/Theirs/save.txt"
	cut_load "$P/Theirs"
	runs_in "$C" "no failed" "after another port's cut load, that port's folder is not this one's"
	[ "$(cat "$P/Theirs/save.txt")" = before ] && ok "and the other port's file is as it was before its load" || bad "the other port's file was not put back"
	cut_load "$P/Gone"
	runs_in "$P/Mine" yes "a cut load of a port that is deleted since holds nothing up"
	grep -q "is gone" "$T/in.err" && [ ! -e "$P/Gone" ] && [ ! -e "$K" ] && [ "$($SUDO cat "$K.gone/pfile.0")" = before ] && ok "its files are not made again, their copy is put aside, and the log says so" || bad "a deleted port's folder came back, its copy is lost, or the log says nothing"
	# Its "whole" is the first to go: a power cut in the middle of the removal
	# must not leave a copy that says it is complete with a file missing
	cut_load "$P/Theirs"
	for i in 1 2 3 4 5 6 7 8 9 a b c; do $SUDO touch "$K/pfile.$i"; done
	"$PWD/$B/portstate-check" first "$K" > "$T/first" &
	sleep 0.3
	runs_in "$P/Mine" yes "a copy that went back"
	[ "$(cat "$T/first")" = whole ] && [ ! -e "$K" ] && ok "is removed, the word that it is complete first" || bad "a copy that went back lost \"$(cat "$T/first")\" first"
	# A state whose files are not in the port's folder now: a script that names
	# the folder too came since. No load, and no copy that could never go back.
	# The CRIU here says yes and does nothing: a state is written, none comes back
	printf '#!/bin/sh\nexit 0\n' > "$T/criu"
	chmod +x "$T/criu"
	head -c 32 /dev/zero > "$T/key"
	ST="$T/Mine.sh.1.state" K=$(keep_of "$P")
	criu_env="DIATOM_CRIU=$T/criu DIATOM_STATE_KEY=$T/key"
	runs_with() { # LINE ... : asked one after the other, the answers in $also; "=TEXT" is written to the port's own file
		$SUDO env $criu_env RUN_IN="$P/Mine" PORTSTATE_LIST="$T/list" "$PWD/$B/portstate" run $resume --sock "$T/r.sock" --work "$T/rwork" -- /bin/bash "$P/Mine.sh" 2> "$T/in.err" &
		if [ -n "$quiet" ]; then sleep 1.5; got=quiet; else
			i=0
			while got=$(ask can); [ "$got" = "no starting" ] || [ -z "$got" ]; do [ $i -lt 50 ] || break; sleep 0.1; i=$((i + 1)); done
		fi
		also=$got
		for line in "$@"; do
			case $line in "="*) echo "${line#=}" > "$P/Mine/save.txt" ;; *) also="$also, $(ask "$line" | cut -d' ' -f1,2 | sed 's/^\(saved\) .*/\1/')" ;; esac
		done
		$SUDO pkill -TERM -f "$B/portstate run .*--sock $T/r.sock" 2> /dev/null
		wait 2> /dev/null
		$SUDO rm -rf "$T/rwork" "$T/r.sock.pid"
	}
	gives() { [ "$also" = "$1" ] && [ ! -e "$K" ] && [ "$(cat "$P/Mine/save.txt")" = one ] && ok "$2" || { bad "$2: it said \"$also\"$([ -e "$K" ] && echo ", and a copy waits")"; $SUDO rm -rf "$K"; }; }
	resume= quiet=
	runs_with =one "save $ST" goon
	gives "yes, saved, back" "a state with one of the port's files"
	printf '#!/bin/bash\ncd "/roms/ports/Mine"\n' > "$P/Second.sh"
	resume="--resume $ST"
	runs_with why
	gives "no failed, started failed" "started from it, with a second script for that folder: the port starts, and no copy waits"
	# After such a start the port's folder is asked for anew, at its first frame
	mv "$P/Second.sh" "$T/second"
	cp "$T/second" "$P/Second.sh"
	criu_env="$criu_env PORT_LATE=2000"
	( sleep 1; rm "$P/Second.sh" ) &
	runs_with why
	criu_env="${criu_env% *}"
	gives "yes, started failed" "and once it is the port's alone again, that run can be saved"
	mv "$T/second" "$P/Second.sh"
	resume=
	runs_with "load $ST" goon
	gives "no failed, no failed, back" "loaded so: no, the port goes on, and no copy waits"
	rm "$P/Second.sh"
	runs_with "save $T/Mine.sh.2.state" goon
	gives "yes, saved, back" "and with that script gone it is saved again"
	exec 8< "$P/Mine/save.txt"
	runs_with "load $ST" goon
	gives "yes, no failed, back" "a load whose CRIU makes nothing leaves the files and no copy"
	[ "$(readlink /proc/$$/fd/8)" = "$P/Mine/save.txt" ] && ok "and a file that was as in the state is the same one, not a new one of its name" ||
		bad "a load wrote a file anew that was as in the state: a port that has it open holds $(readlink /proc/$$/fd/8)"
	exec 8<&-
	# The port's log grows after a save, and tee opens it without O_APPEND:
	# CRIU would hold it to its size. So it has that flag while CRIU writes the
	# images, and only then; a file that is no log never gets it
	cp "$P/Mine.sh" "$T/mine"
	printf '%s\n' '#!/bin/bash' "cd \"$P/Mine\" || exit 1" 'exec > >(tee log.txt) 2>&1' 'exec 7> open.dat' \
		"\"$PWD/$B/portstate-check\" port" true > "$P/Mine.sh"
	open_as() { # each name's flags, as the kernel gives them
		for f in log.txt open.dat; do
			for l in /proc/[0-9]*/fd/*; do
				[ "$(readlink "$l" 2> /dev/null)" = "$P/Mine/$f" ] || continue
				case $(sed -n 's/^flags:.*\(.\)...$/\1/p' "${l%/fd/*}/fdinfo/${l##*/}") in 2 | 3 | 6 | 7) echo "$f end" ;; *) echo "$f any" ;; esac
			done | sort -u
		done | tr '\n' ' '
	}
	{ echo '#!/bin/sh'; echo "P='$P'"; sed -n '/^	open_as() {/,/^	}/p' tools/portstate-check.sh; echo "[ \"\$1\" != dump ] || open_as > '$T/open'"; } > "$T/criu"
	$SUDO env $criu_env PORTSTATE_LIST="$T/list" "$PWD/$B/portstate" run --sock "$T/r.sock" --work "$T/rwork" -- /bin/bash "$P/Mine.sh" 2> "$T/in.err" &
	i=0
	while [ "$(ask can)" != yes ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
	also="$(open_as)"
	also="$also, $(ask "save $T/Mine.sh.5.state" | cut -d' ' -f1), $(cat "$T/open"), $(ask goon), $(open_as)"
	[ "$also" = "log.txt any open.dat any , saved, log.txt end open.dat any , back, log.txt any open.dat any " ] &&
		ok "a port's log is open to append while CRIU writes, and as it was after; a file that is no log is left alone" ||
		bad "the port's log and a save: it said \"$also\""
	$SUDO pkill -TERM -f "$B/portstate run .*--sock $T/r.sock" 2> /dev/null
	wait 2> /dev/null
	$SUDO rm -rf "$T/rwork" "$T/r.sock.pid" "$P/Mine/log.txt" "$P/Mine/open.dat"
	printf '#!/bin/sh\nexit 0\n' > "$T/criu"
	cp "$T/mine" "$P/Mine.sh"
	# What the port wrote before anybody asked for a state: its folder is looked
	# at as it draws first, not at the first question. "quiet" asks nothing
	quiet=1
	runs_with =two "save $T/Mine.sh.3.state" goon
	[ "$also" = "quiet, saved, back" ] && ok "a save that is the first thing asked" || bad "a save that is the first thing asked: it said \"$also\""
	echo three > "$P/Mine/save.txt"
	quiet= resume="--resume $T/Mine.sh.3.state"
	runs_with why
	[ "$also" = "yes, started newer" ] && ok "has the file the port wrote before it: another one there now is newer" || bad "a file written before the first question is not in the state: it said \"$also\""
	quiet=1 resume=
	echo one > "$P/Mine/save.txt"
	runs_with "load $ST" goon
	grep -q "not in the port's folders" "$T/in.err" && bad "a load that is the first thing asked does not know the port's folder" || ok "a load that is the first thing asked knows the port's folder"
	gives "quiet, no failed, back" "and says no as any whose CRIU makes nothing"
	quiet=
	# A script with a picker, as Tile World's: the picker's gptokeyb and the
	# game's both hold uinput. Each is ended for the first save and runs again
	# after it, once. The game that is started again from the picker brings its
	# own: then the earlier one of the two with the same keys is ended
	mkdir -p "$T/dev"
	: > "$T/dev/uinput"
	cp "$B/portstate-check" "$T/gptokeyb"
	cp "$P/Mine.sh" "$T/mine"
	printf '%s\n' '#!/bin/bash' "cd \"$P/Mine\" || exit 1" \
		"\"$T/gptokeyb\" keys \"$T/dev\" 91 &" \
		"\"$T/gptokeyb\" keys \"$T/dev\" 92 &" \
		"\"$PWD/$B/portstate-check\" port > \"$T/two.log\" &" \
		"while [ ! -e \"$T/again\" ]; do sleep 0.1; done" \
		'kill $!; wait $!' \
		"\"$T/gptokeyb\" keys \"$T/dev\" 92 &" \
		"\"$PWD/$B/portstate-check\" port > /dev/null" true > "$P/Mine.sh"
	typed() { # how many of each run
		echo "$($SUDO pgrep -f "^$T/gptokeyb keys $T/dev 91" | wc -l) $($SUDO pgrep -f "^$T/gptokeyb keys $T/dev 92" | wc -l)" | tr -s ' '
	}
	rm -f "$T/again"
	$SUDO env $criu_env PORTSTATE_INPUT="$T/dev" PORTSTATE_LIST="$T/list" "$PWD/$B/portstate" run --sock "$T/r.sock" --work "$T/rwork" -- /bin/bash "$P/Mine.sh" 2> "$T/in.err" &
	i=0
	while { [ "$(ask can)" != yes ] || [ ! -e "$T/dev/event1" ]; } && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
	also="$(typed), $(ask "save $T/Mine.sh.4.state" | cut -d' ' -f1), $(typed), $(ask goon), $(typed)"
	[ "$also" = "1 1, saved, 0 0, back, 1 1" ] && ok "two gptokeybs, a picker's and its game's: the first save is made, and each runs again, once" ||
		bad "two gptokeybs, a picker's and its game's: it said \"$also\""
	also="$(ask "save $T/Mine.sh.4.state" | cut -d' ' -f1), $(ask goon), $(typed)"
	[ "$also" = "saved, back, 1 1" ] && ok "and so after the next save" || bad "the next save with two gptokeybs: it said \"$also\""
	also="$(ask "load $T/Mine.sh.4.state"), $(ask goon), $(typed)"
	[ "$also" = "no failed, back, 1 1" ] && ok "and after a load that fails" || bad "a failed load with two gptokeybs: it said \"$also\""
	got=$(grep -c "^back at .* with 2 keyboards" "$T/two.log")
	[ "$got" = 3 ] && ok "each time both keyboards are there before the port is told to go on" ||
		bad "the port went on before its keyboards were there: $(grep "^back" "$T/two.log" | tr '\n' ' ')"
	: > "$T/again"
	sleep 3
	also=$(typed)
	[ "$also" = "1 1" ] && ok "the game started again from the picker: one with its keys, not two" || bad "the game started again from the picker: \"$also\" run"
	also="$(ask "save $T/Mine.sh.4.state" | cut -d' ' -f1), $(ask goon), $(typed)"
	[ "$also" = "saved, back, 1 1" ] && ok "and that one is saved too" || bad "a save after the game started again: it said \"$also\""
	$SUDO pkill -TERM -f "$B/portstate run .*--sock $T/r.sock" 2> /dev/null
	wait 2> /dev/null
	[ "$(typed)" = "0 0" ] && ok "none is left when the port ends" || bad "\"$(typed)\" gptokeybs are left after the port"
	$SUDO rm -rf "$T/rwork" "$T/r.sock.pid"
	cp "$T/mine" "$P/Mine.sh"
	# The copy is the only one of those files: it waits for its card, and a load
	# here neither empties it nor is held up by another card's
	cut_load "$T/card2/Roms/Ports/Theirs"
	runs_in "$P/Mine" yes "another card's cut load holds nothing up here"
	[ "$($SUDO cat "$K/pfile.0")" = before ] && [ -e "$K/whole" ] && ok "and its copy waits, whole" || bad "another card's copy was touched"
	: > "$P/Mine/blocked"
	cut_load "$P/Mine/blocked"
	$SUDO rm -rf "$(keep_of "$P")"
	$SUDO mv "$K" "$(keep_of "$P")"
	K=$(keep_of "$P")
	printf '%s\n' "$P/Mine" | $SUDO tee "$K/roots" > /dev/null
	runs_in "$P/Mine" yes "a copy that cannot go back: the port plays" "" "load $T/none.state"
	[ "$also" = "no failed" ] && [ "$($SUDO cat "$K/pfile.0")" = before ] && [ -e "$K/whole" ] && grep -q "still waits" "$T/in.err" &&
		ok "no load before it went back, and it stays whole" || bad "a load went over a waiting copy: it said \"$also\""
	$SUDO rm -rf "$K"
	cut_load "$P/Theirs"
	echo after > "$P/Theirs/save.txt"
	printf '#!/bin/bash\ncd "/roms/ports/Theirs"\n' > "$P/Second.sh"
	runs_in "$P/Mine" yes "a script that was added after a cut load"
	[ "$(cat "$P/Theirs/save.txt")" = before ] && ok "does not keep the files from going back" || bad "the files did not go back: a script was added since"
	rm "$P/Second.sh"
	if $SUDO unshare --mount true 2> /dev/null; then
		$SUDO mount --bind "$C/Roms" "$T/roms" 2> /dev/null &&
			{ runs_in "$T/roms/Ports/Mine" yes "its own folder by another path of the card is its own"
			  runs_in "$T/roms/Ports" "no failed" "and the folder of the port scripts by that path is not"
			  $SUDO umount "$T/roms"; } || echo "  skipped: the card's other path, no mount here"
	else
		echo "  skipped: the card's other path, this root may not make a mount namespace"
	fi
	grep -q "it has no states" "$T/in.err" && ok "and the log says why" || bad "nothing in the log says why"
	$SUDO rm -rf "$T/rwork" "$T/rwork.keep" "$T/r.sock.pid" 2> /dev/null
fi

[ "$fails" -eq 0 ] && { echo "check-portstate: ok"; exit 0; }
echo "check-portstate: $fails failure(s)"
exit 1
