#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-zyrun: an app's box (tools/zyrun.c, src/zyrun.h), which every
# app starts in: a root of its own, no capability, a system call filter.
#
# 1. Its command line and its filter, on any computer: the filter's own
#    bytes run on a table of calls (tools/zyrun-check.c).
# 2. Every image carries it in /usr/lib/zyperos.
# 3. On Linux, as root (through sudo -n where it may), zyrun itself around a
#    program that says what it meets in there (tools/zyrun-probe.c), with
#    and without the internet permission; then from outside: what the
#    program wrote is in its folders, the pack is as it was, the process is
#    the one that was started (an exec), nothing of the box is left on the
#    computer, and a step that fails gives zyrun's own status with the
#    program never started. With a /dev/snd made here where the computer
#    has none: the box has its control node, its playback PCM and the
#    timer, made anew, and not its capture PCM, sequencer or MIDI node. A
#    crowd of processes that take no TERM and send SIGCONT without end:
#    stopped whole by one SIGSTOP to the group and stopped still a second
#    later, then ended whole by TERM and, 2 s later, KILL to the group, as
#    launch.sh's app_end does. Then the question alone (--probe): yes on a
#    computer that just held a box, with nothing given up by whoever asked
#    and nothing made or mounted, no by a user who is not root, and
#    refused beside an app's command line; with the frame buffer's node
#    (--fb), where the computer has one: in the box another user's and
#    read only, its mode read, and where it has none no box. Then with a
#    cache and the equalizer's files;
#    with the motor's pipe (--rumble): another user's and only written in
#    the box, and the wishes written there read here; with a pad made here
#    through /dev/uinput: its node in the box another user's and read
#    only, the press made outside read in there, no way to write it, and
#    none of its ioctls that change it taken; an SDL program in the box
#    (tools/zyrun-sdlpad.c, where the computer has SDL2 to build with):
#    the pad among SDL's joysticks, opened, its press an event, its rumble
#    refused and no haptic device; with a script (--keys): read only in
#    the box, its pictures' folder in the cache; with the cards' stage
#    (--cards), made here as a keeper makes one (the probe's own --stage,
#    with the keeper's steps: tools/zycard.h), on a card made here with the
#    system's folders, a games root and its ports in other cases of their
#    letters: what the program wrote into a system's folder is on the card,
#    nothing is in its ports, and its top and the system's own folders are
#    as they were; a folder given its layer on the stage while the app runs
#    is written in the box at once, renamed under a new layer it is written
#    by its new name, and one with no layer is read only; the stage's two
#    pipes, one only written and one only read, a request read outside and
#    its answer read in the box; a stage whose card nobody layered refused;
#    and with the second card on the stage: taken off the stage outside it
#    is gone in the box by itself and its filesystem is let go of while the
#    app still runs (a loop device, where the computer has mke2fs: freed),
#    put back it is there again, where the same card bound as a plain
#    folder stays mounted in the box for as long as the app runs.
#    Elsewhere, on an architecture whose calls zyrun does not list, or
#    without the right to mount, it says it skipped.
set -u
cd "$(dirname "$0")/.."
. tools/check-as-root.sh
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }

# 1.
mkdir -p build-native
${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -O1 -g -Isrc -o build-native/zyrun-check \
	tools/zyrun-check.c src/zyrun.c ||
	{ echo "zyrun: tools/zyrun-check.c does not build"; exit 1; }
./build-native/zyrun-check || fails=$((fails + 1))

# 2.
echo "the image"
grep -q '^device-programs: .*$(BUILD)/zyrun ' mk/cross.mk &&
	grep -q '^$(BUILD)/zyrun: tools/zyrun.c src/zyrun.c src/zyrun.h src/cardown.h src/cardruns.h$' mk/cross.mk &&
	ok "every device builds it, with -Werror (mk/cross.mk's device-programs)" ||
	bad "mk/cross.mk's device-programs does not build zyrun"
grep -q '$(INSTALL) -D -m 0755 $(@D)/$(ZYPEROS_BUILD_DIR)/zyrun $(TARGET_DIR)/usr/lib/zyperos/zyrun' \
	plastron/buildroot/package/zyperos/zyperos.mk &&
	grep -q '^	$(ZYPEROS_INSTALL_ZYRUN)$' plastron/buildroot/package/zyperos/zyperos.mk &&
	ok "every image carries it in /usr/lib/zyperos (plastron's package/zyperos)" ||
	bad "plastron's package/zyperos does not put zyrun in /usr/lib/zyperos"

# 3.
echo "zyrun around a program"
runs=
if [ "$(uname -s)" != Linux ]; then
	echo "  skipped: mount namespaces, capabilities and seccomp are Linux's"
else
	case $(uname -m) in
	aarch64 | arm64 | x86_64) runs=1 ;;
	*) echo "  skipped: zyrun lists the system calls of aarch64 and x86-64, not $(uname -m)'s" ;;
	esac
fi
if [ -n "$runs" ]; then
	# Built wherever it can be, so a line that does not compile is found
	# where the run itself is skipped
	rm -f build-native/zyrun build-native/zyrun-probe
	${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -O1 -g -Isrc -o build-native/zyrun \
		tools/zyrun.c src/zyrun.c 2> build-native/zyrun.log
	${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -O1 -g -pthread -Isrc -o build-native/zyrun-probe \
		tools/zyrun-probe.c src/zyrun.c src/cardask.c 2>> build-native/zyrun.log
	# And zyrun on a kernel that states what the check says it states
	# (tools/uname-said.c), as no computer's own states a level for apps
	rm -f build-native/zyrun-said
	${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -O1 -g -Duname=uname_said -Isrc \
		-o build-native/zyrun-said tools/zyrun.c src/zyrun.c tools/uname-said.c 2>> build-native/zyrun.log
	# The SDL program, where there is an SDL2 to build it with
	rm -f build-native/zyrun-sdlpad
	if pkg-config --exists sdl2 2> /dev/null; then
		# shellcheck disable=SC2046 # pkg-config's words
		${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -O1 -g $(pkg-config --cflags sdl2) \
			-o build-native/zyrun-sdlpad tools/zyrun-sdlpad.c $(pkg-config --libs sdl2) 2>> build-native/zyrun.log ||
			bad "tools/zyrun-sdlpad.c does not build: $(cat build-native/zyrun.log)"
	fi
	AS=
	if [ "$(id -u)" != 0 ]; then
		if sudo -n true 2> /dev/null; then AS="sudo -n"; else AS=none; fi
	fi
	if [ ! -x build-native/zyrun ] || [ ! -x build-native/zyrun-said ] || [ ! -x build-native/zyrun-probe ]; then
		bad "tools/zyrun.c or tools/zyrun-probe.c does not build: $(cat build-native/zyrun.log)"
		runs=
	elif ! grep -q '^Seccomp:' /proc/self/status; then
		echo "  skipped: this kernel has no seccomp"
		runs=
	elif [ "$AS" = none ]; then
		echo "  skipped: not root, and no sudo -n"
		runs=
	else
		# Root in a container is often root without the right to mount
		# (CAP_SYS_ADMIN, bit 21 of its effective set)
		cap=$($AS sed -n 's/^CapEff:[[:space:]]*//p' /proc/self/status)
		if [ $(( (0x${cap:-0} >> 21) & 1 )) != 1 ]; then
			echo "  skipped: root may not mount here (no CAP_SYS_ADMIN, as in a container)"
			runs=
		fi
	fi
fi
if [ -n "$runs" ]; then
	Z=$PWD/build-native/zyrun
	T=$($AS mktemp -d /tmp/zyrun-check.XXXXXX)
	$AS chmod 755 "$T"
	$AS mkdir "$T/app" "$T/data" "$T/Music"
	$AS cp build-native/zyrun-probe "$T/app/zyrun-probe"
	$AS sh -c 'echo outside > "$1/outside"' zyrun-check "$T"

	# This computer's own event nodes, as the system reads them here: a box
	# reads a node no better than its system does, so a row about a box's
	# nodes is read beside this line
	for node in /dev/input/event*; do
		[ -c "$node" ] || continue
		name=$(cat "/sys/class/input/${node##*/}/device/name" 2> /dev/null)
		# shellcheck disable=SC2016 # the inner shell's own $1
		said=$($AS sh -c ': < "$1"' zyrun-check "$node" 2>&1) &&
			echo "  (this computer's $node, \"${name:-no name}\": the system opens it for reading)" ||
			echo "  (this computer's $node, \"${name:-no name}\": the system does NOT open it for reading: ${said##*: })"
	done

	# As it is started: a shell that becomes zyrun, with a file left open
	# (9), which the program must not find
	# shellcheck disable=SC2016 # the inner shell's own $$ and $1
	$AS sh -c 'echo $$ > "$1/pid.out"; exec 9< "$1/outside"
		exec "$2" --folder "$1/Music" Music --app "$1/app" --data "$1/data" -- \
			/app/zyrun-probe "$1/outside" nonet' zyrun-check "$T" "$Z"
	rc=$?
	[ "$rc" = 0 ] && ok "the program ran in the box and all of it held" ||
		bad "the program in the box ended with $rc"
	[ "$(cat "$T/data/wrote" 2> /dev/null)" = kept ] && ok "what it wrote in /data is in its folder here" ||
		bad "what it wrote in /data is not in $T/data"
	[ "$(cat "$T/Music/heard" 2> /dev/null)" = heard ] && ok "and what it wrote in /media/Music in the card folder" ||
		bad "what it wrote in /media/Music is not in $T/Music"
	[ "$(ls -A "$T/app")" = zyrun-probe ] && ok "the pack is as it was" ||
		bad "the pack has changed: $(ls -A "$T/app" | tr '\n' ' ')"
	pid=$(cat "$T/data/pid" 2> /dev/null)
	[ -n "$pid" ] && [ "$pid" = "$(cat "$T/pid.out" 2> /dev/null)" ] &&
		ok "the same process (an exec): the app has the pid that was started" ||
		bad "the program in the box is another process (${pid:-none}, not $(cat "$T/pid.out" 2> /dev/null))"
	[ -n "$pid" ] && [ ! -e "/tmp/.zyrun.$pid" ] && ! grep -q '/\.zyrun\.' /proc/self/mountinfo &&
		ok "nothing of the box is left here: no folder in /tmp, no mount" ||
		bad "the box left /tmp/.zyrun.${pid:-?} or a mount behind"

	echo "-----BEGIN CERTIFICATE-----" > "$T/ca.pem"
	$AS "$Z" --net --ca "$T/ca.pem" --folder "$T/Music" Music --app "$T/app" --data "$T/data" -- \
		/app/zyrun-probe "$T/outside" net
	rc=$?
	[ "$rc" = 0 ] && ok "and with the internet permission, the system's certificates file with it" ||
		bad "the program in the box with the internet permission ended with $rc"
	$AS "$Z" --ca "$T/ca.pem" --app "$T/app" --data "$T/data" -- /app/zyrun-probe "$T/outside" > "$T/ca.out" 2>&1
	rc=$?
	[ "$rc" != 0 ] && grep -q "a certificates file and no internet" "$T/ca.out" &&
		ok "a certificates file without the internet permission starts no box: $(sed -n 1p "$T/ca.out")" ||
		bad "--ca without --net ended with $rc: $(sed -n 1p "$T/ca.out")"

	# The sound's nodes: where this computer has no /dev/snd (a container,
	# a machine with no sound card), one made here with a node of each kind
	# the kernel makes, so that which of them a box has is known by name
	made_snd=
	if [ ! -e /dev/snd ] && $AS mkdir /dev/snd 2> /dev/null; then
		$AS mknod /dev/snd/controlC0 c 116 0 && $AS mknod /dev/snd/pcmC0D0p c 116 16 &&
			$AS mknod /dev/snd/pcmC0D0c c 116 24 && $AS mknod /dev/snd/timer c 116 33 &&
			$AS mknod /dev/snd/seq c 116 1 && $AS mknod /dev/snd/midiC0D0 c 116 8 &&
			$AS mknod /dev/snd/hwC0D0 c 116 4 && made_snd=1
	fi
	if [ -n "$made_snd" ]; then
		$AS "$Z" --folder "$T/Music" Music --app "$T/app" --data "$T/data" -- \
			/app/zyrun-probe "$T/outside" nonet sndmade
		rc=$?
		[ "$rc" = 0 ] &&
			ok "the sound's nodes: of a /dev/snd with a control node, a playback PCM, a capture PCM, the timer, the sequencer, a MIDI and a hardware-dependent node, the box has the first two and the timer, made anew" ||
			bad "the program in the box with a /dev/snd made here ended with $rc"
		[ "$(stat -c '%u' /dev/snd/timer 2> /dev/null)" = 0 ] && [ -c /dev/snd/pcmC0D0c ] && [ -c /dev/snd/seq ] &&
			ok "the system's own folder is as it was, its timer root's still: the box made its own nodes" ||
			bad "the system's own sound nodes changed: $(stat -c '%n %u %a' /dev/snd/* 2>&1 | tr '\n' ' ')"
		$AS rm -rf /dev/snd
	else
		echo "  (this computer has a /dev/snd of its own, or none could be made: its nodes in a box are looked at as they are)"
	fi

	# Stopped is stopped, and Quit ends anything (src/zyrun.h, "Stopped is
	# stopped"; sd/zyperos/launch.sh's app_end). An app as hostile as its box
	# lets it be: a crowd of processes that take no TERM, each sending
	# SIGCONT to the app without end and handing its place to a child every
	# few moments, so a fork is always under way, and each named with a new
	# line and a ") 1 1 " in its name, to read as another process's line. In a session of its own, as
	# launch.sh starts an app. Then what the system does: one SIGSTOP to the
	# group (portkeys, for the in-game menu), and TERM, CONT and, 2 s later,
	# KILL to the group (app_end, for Quit).
	members() {
		# How many processes of group $pg there are, into `count`, and into
		# `running` how many of them are not stopped (the state in each
		# one's line of /proc, after its name)
		count=0 running=0
		for p in /proc/[0-9]*; do
			# The file's last line, cut at its last ") ": a process names
			# itself as it likes, a new line and a ") " in the name too
			st=
			while IFS= read -r line || [ -n "$line" ]; do st=$line; done 2> /dev/null < "$p/stat"
			case $st in *") "*) ;; *) continue ;; esac
			# shellcheck disable=SC2086 # the line's words
			set -- ${st##*) }
			[ "$3" = "$pg" ] || continue
			# One that has ended and waits to be taken in is gone
			case $1 in Z | X) continue ;; esac
			count=$((count + 1))
			case $1 in T | t) ;; *) running=$((running + 1)) ;; esac
		done
	}
	stopped() {
		# How many of the group a SIGSTOP has stopped, into `first`; false
		# when one still runs or the number does not settle. A crowd is
		# counted like this alone: while it runs, each one a look has listed
		# may have handed its place on before it is read, and a look slower
		# than that finds one or none of it (GitHub's runner, 2026-12-29: 1,
		# and 46 once they were stopped).
		# A fork under way when the stop comes ends after it, its child
		# stopped too. A look that lists /proc before that child is there
		# can read its parent after, stopped: none runs, and the number is
		# short. A look that begins after such a one has all of them, so
		# the number counts when two looks, one after the other, agree.
		i=0 first=
		while [ $i -lt 30 ]; do
			members
			[ "$running" = 0 ] && [ "$count" = "$first" ] && return 0
			first=
			[ "$running" = 0 ] && first=$count
			sleep 0.1
			i=$((i + 1))
		done
		return 1
	}
	$AS rm -f "$T/data/storm" "$T/data/pid"
	$AS setsid "$Z" --folder "$T/Music" Music --app "$T/app" --data "$T/data" -- \
		/app/zyrun-probe "$T/outside" nonet storm > "$T/storm.out" 2>&1 &
	box=$!
	i=0
	while [ $i -lt 100 ] && [ ! -e "$T/data/storm" ] && kill -0 "$box" 2> /dev/null; do sleep 0.1; i=$((i + 1)); done
	pg=$(cat "$T/data/pid" 2> /dev/null)
	if [ -e "$T/data/storm" ] && [ -n "$pg" ]; then
		# Time for the crowd to turn over, then the stop
		sleep 0.5
		$AS kill -STOP -"$pg"
		stopped && [ "$first" -ge 2 ] &&
			ok "one SIGSTOP to its group: every one of its $first processes is stopped, the ones a fork was making too" ||
			bad "a stop to the group left $running of $count processes running, or their number still moves"
		sleep 1
		members
		[ "$running" = 0 ] && [ "$count" = "$first" ] &&
			ok "and a second later the same $count are stopped still: none of them was continued, though each sent SIGCONT to the app without end" ||
			bad "a second after the stop $running of $count processes run (there were $first stopped)"
		# Quit, as launch.sh's app_end: TERM and CONT, and KILL 2 s later
		$AS kill -TERM -"$pg"
		$AS kill -CONT -"$pg"
		sleep 2
		# Stopped to be counted, and running again, forks and all, when the
		# kill comes
		$AS kill -STOP -"$pg"
		stopped && [ "$first" -ge 2 ] && ok "it takes no TERM: $first of its processes are there 2 s later" ||
			bad "the crowd that takes no TERM was gone before the kill ($running of $count run): nothing shown"
		$AS kill -CONT -"$pg"
		sleep 0.5
		$AS kill -KILL -"$pg"
		i=0
		while [ $i -lt 30 ]; do
			members
			# And none in the next look either
			[ "$count" = 0 ] && { members; [ "$count" = 0 ] && break; }
			sleep 0.1
			i=$((i + 1))
		done
		[ "$count" = 0 ] && ok "one KILL to its group ends all of it, the processes a fork was making too: Quit ends such an app in its 2 s and $((i * 100)) ms" ||
			bad "a KILL to the group left $count processes"
	else
		bad "the crowd of processes did not start: $(cat "$T/storm.out" 2> /dev/null | tail -3)"
		[ -n "$pg" ] && $AS kill -KILL -"$pg" 2> /dev/null
	fi
	wait "$box" 2> /dev/null

	out=$($AS "$Z" --app "$T/none" --data "$T/data" -- /app/zyrun-probe "$T/outside" nonet 2>&1)
	rc=$?
	case $out in
	*"zyrun: reading $T/none: "*) line=1 ;;
	*) line= ;;
	esac
	[ "$rc" = 125 ] && [ -n "$line" ] &&
		ok "a pack that is not there: zyrun's line, its status 125, the program never started" ||
		bad "a pack that is not there gave $rc and: $out"
	[ -z "$(ls -d /tmp/.zyrun.* 2> /dev/null)" ] && ok "and the folder the box was being built on is gone" ||
		bad "a box that failed left $(ls -d /tmp/.zyrun.* 2> /dev/null | tr '\n' ' ')in /tmp"
	out=$($AS "$Z" --app "$T/app" --data "$T/data" -- /bin/sh -c true 2>&1)
	rc=$?
	case $out in
	*"zyrun: a program that is not under /app: /bin/sh"*) line=1 ;;
	*) line= ;;
	esac
	[ "$rc" = 125 ] && [ -n "$line" ] && ok "a program outside /app: the same status, nothing started" ||
		bad "a program outside /app gave $rc and: $out"

	# Whether a box can be made here (zyrun --probe; src/zyrun.h): on a
	# computer that just held one the answer goes by the two things it
	# does not need for a box alone, the limit on an app's processes and
	# the level its kernel states, and asking leaves nothing: no rights
	# given up by the asker, no filter on it, no folder and no mount
	S=$PWD/build-native/zyrun-said
	one='#1 zyapps=1 SMP PREEMPT Thu Dec 24 00:00:00 UTC 2026'
	# asks VERSION-TEXT WORDS...: the question on a kernel that says so
	asks() {
		_v=$1
		shift
		said=$($AS env ZYPEROS_CHECK_UNAME="$_v" "$S" --probe "$@" 2>&1)
		rc=$?
	}
	none="zyrun: no box on this system: "
	if grep -q "^pids	0	[0-9]*	1\$" /proc/cgroups 2> /dev/null && [ -e /sys/fs/cgroup/cgroup.controllers ]; then
		asks "$one" --kernel 1
		[ "$rc" = 0 ] && [ -z "$said" ] &&
			ok "zyrun --probe --kernel 1 on a kernel that states level 1 and limits an app's processes: it holds a box, status 0 and no word" ||
			bad "zyrun --probe on a computer that just held a box gave $rc and: $said"
		asks "#1 SMP PREEMPT Thu Dec 24 00:00:00 UTC 2026" --kernel 1
		[ "$rc" = 19 ] && [ "$said" = "${none}its kernel states no level for apps, and apps on this handheld need level 1" ] &&
			ok "the same kernel with no word for apps: no, with a status of its own (19) and one line" ||
			bad "zyrun --probe on a kernel that states no level gave $rc and: $said"
		asks "$one" --kernel 2
		[ "$rc" = 19 ] && case $said in "$none"*"states level 1 for apps"*"need level 2") true ;; *) false ;; esac &&
			ok "one that states less than is asked: no, with both numbers" ||
			bad "zyrun --probe on a kernel under the level gave $rc and: $said"
		asks "$one"
		[ "$rc" = 19 ] && case $said in "$none"*"names no level"*) true ;; *) false ;; esac &&
			ok "asked with no level: no" || bad "zyrun --probe with no --kernel gave $rc and: $said"
		asks "$one" --kernel ""
		[ "$rc" = 19 ] && ok "asked with an empty one, as a device.sh with no line gives: no" ||
			bad "zyrun --probe --kernel '' gave $rc and: $said"
		V=$(sed -n 's/^#define ZYRUN_BOX \([0-9]*\)$/\1/p' src/zyrun.h)
		asks "$one" --kernel 1 --box "$V"
		[ -n "$V" ] && [ "$rc" = 0 ] && [ -z "$said" ] && ok "asked for this box's own version too (--box $V): yes, no word" ||
			bad "zyrun --probe --kernel 1 --box $V gave $rc and: $said"
		asks "$one" --kernel 1 --box $((V + 1))
		[ "$rc" = 21 ] && [ "$said" = "${none}its box is older than the ZyperOS folder on the card asks for" ] &&
			ok "asked for the next one: no, with a status of its own (21) and one line" ||
			bad "zyrun --probe --kernel 1 --box $((V + 1)) gave $rc and: $said"
		said=$($AS "$Z" --probe --kernel 1 2>&1)
		rc=$?
		[ "$rc" = 19 ] && ok "and zyrun as the image has it reads this computer's own kernel, which states none: no" ||
			bad "zyrun --probe --kernel 1 on this computer's own kernel ($(uname -v)) gave $rc and: $said"
	elif grep -q "^pids	0	[0-9]*	1\$" /proc/cgroups 2> /dev/null; then
		asks "$one" --kernel 1
		[ "$rc" = 20 ] && [ "$said" = "${none}its start mounted no cgroup2 at /sys/fs/cgroup, so an app's processes have no limit" ] &&
			ok "zyrun --probe --kernel 1 on a system whose start mounted no cgroup2: no, with a status of its own (20), one that is not kept" ||
			bad "zyrun --probe with no cgroup2 mounted gave $rc and: $said"
		echo "  skipped: the level's rows (this system has no cgroup2 mount, and is refused for that)"
	else
		asks "$one" --kernel 1
		[ "$rc" = 18 ] && case $said in "${none}nothing limits how many processes an app makes: "*) true ;; *) false ;; esac &&
			ok "zyrun --probe --kernel 1 on this system, which has no limit for an app's processes: no, with a status of its own (18) and the reason, whatever level its kernel states" ||
			bad "zyrun --probe on a system with no limit for an app's processes gave $rc and: $said"
		echo "  skipped: the level's rows (this system has no pids controller for cgroup v2, and is refused for that)"
	fi
	# Whoever asked, before and after: the two lines of its status as this
	# kernel writes them. NoNewPrivs is a line of /proc only from Linux
	# 4.10, and a shell that is already under a filter of its starter's (a
	# container's) keeps that one: what is held is that neither changed.
	# shellcheck disable=SC2016 # the inner shell's own $1
	said=$($AS sh -c 'is() { grep -E "^(NoNewPrivs|Seccomp):" /proc/self/status | tr -d "[:space:]"; }
		was=$(is); "$1" --probe --kernel 1 > /dev/null 2>&1; now=$(is)
		[ -n "$was" ] && [ "$was" = "$now" ] && echo same || echo "$was, then $now"' zyrun-check "$Z" 2>&1)
	[ "$said" = same ] &&
		ok "whoever asked is as it was: no filter put on it, and its rights its own" ||
		bad "the shell that ran zyrun --probe had and then has: $said"
	[ -z "$(ls -d /tmp/.zyrun.* 2> /dev/null)" ] && ! grep -q '/\.zyrun\.' /proc/self/mountinfo &&
		ok "and nothing was made or mounted for the question" ||
		bad "zyrun --probe left a folder in /tmp or a mount behind"
	if [ "$(id -u)" != 0 ]; then
		said=$("$Z" --probe --kernel 1 2>&1)
		rc=$?
		[ "$rc" = 12 ] && [ "$said" = "zyrun: no box on this system: asked by a user who is not root, and mounts are root's" ] &&
			ok "asked by a user who is not root: no, with its own status (12) and one line that says so" ||
			bad "zyrun --probe by a user who is not root gave $rc and: $said"
		# A start goes by nobody's answer (launch.sh keeps the probe's on
		# the card, where anybody can write a yes): with that same lack
		# zyrun itself makes no box and runs nothing of the app
		said=$("$Z" --app "$T/app" --data "$T/data" -- /bin/sh -c 'echo the app ran' 2>&1)
		rc=$?
		case $said in *"the app ran"*) ran=yes ;; *) ran=no ;; esac
		[ "$rc" = 125 ] && [ "$ran" = no ] && [ "${said#zyrun: }" != "$said" ] &&
			ok "started by a user who is not root, with nobody asked first: zyrun makes no box, runs nothing of the app and ends (125) with one line" ||
			bad "zyrun started by a user who is not root gave $rc, the app ran: $ran, and: $said"
	fi
	out=$($AS "$Z" --probe --app "$T/app" --data "$T/data" -- /app/zyrun-probe "$T/outside" nonet 2>&1)
	rc=$?
	case $out in
	*"zyrun: an option it does not know: --probe"*) line=1 ;;
	*) line= ;;
	esac
	[ "$rc" = 125 ] && [ -n "$line" ] && ok "the question beside an app's command line: refused, nothing started" ||
		bad "zyrun --probe with an app's command line gave $rc and: $out"

	# The frame buffer's node (--fb): where this computer has one, it is in
	# the box read only and says the screen's size; where it has none, a
	# box that was promised one is not made
	if [ -c /dev/fb0 ]; then
		was=$(stat -c '%u %g %a' /dev/fb0)
		$AS "$Z" --fb --folder "$T/Music" Music --app "$T/app" --data "$T/data" -- \
			/app/zyrun-probe "$T/outside" nonet fb
		rc=$?
		[ "$rc" = 0 ] && ok "with --fb: the frame buffer's node in the box, another user's and read only, its mode read and nothing of it changed" ||
			bad "the program in the box with the frame buffer ended with $rc"
		[ "$(stat -c '%u %g %a' /dev/fb0)" = "$was" ] &&
			ok "the system's own node of the frame buffer is as it was: the box made one of its own" ||
			bad "the system's own /dev/fb0 changed: $(stat -c '%u %g %a' /dev/fb0 2>&1), it was $was"
	else
		out=$($AS "$Z" --fb --app "$T/app" --data "$T/data" -- /app/zyrun-probe "$T/outside" nonet 2>&1)
		rc=$?
		case $out in
		*"zyrun: reading /dev/fb0: "*) line=1 ;;
		*) line= ;;
		esac
		[ "$rc" = 125 ] && [ -n "$line" ] &&
			ok "with --fb on a computer with no frame buffer: zyrun's line, its status 125, the program never started" ||
			bad "--fb with no /dev/fb0 gave $rc and: $out"
		echo "  (this computer has no /dev/fb0: its node was not looked at in a box)"
	fi

	# A cache and the equalizer's three files
	$AS mkdir "$T/cache" "$T/eq"
	$AS sh -c 'echo ZEQ1 > "$1/eq/share"; echo pcms > "$1/eq/conf"; echo hook > "$1/eq/hook"' zyrun-check "$T"
	ZY_CACHE_DIR=/elsewhere $AS "$Z" --cache "$T/cache" --eq "$T/eq/share" "$T/eq/conf" "$T/eq/hook" \
		--folder "$T/Music" Music --app "$T/app" --data "$T/data" -- \
		/app/zyrun-probe "$T/outside" nonet cache,eq
	rc=$?
	[ "$rc" = 0 ] && [ "$(cat "$T/cache/made" 2> /dev/null)" = again ] &&
		ok "with a cache and the equalizer's files: all of it held, the cache written here" ||
		bad "the program in the box with a cache and the equalizer ended with $rc"

	# The motor's pipe: a folder for this run with the pipe in it, as
	# launch.sh makes it, and its reader here, as portkeys is on a handheld
	# (the probe's own --pipe)
	$AS mkdir "$T/rumble" && $AS mkfifo "$T/rumble/ask"
	$AS rm -f "$T/pipe.ready" "$T/rumble.got"
	$AS build-native/zyrun-probe --pipe "$T" &
	reader=$!
	i=0
	while [ $i -lt 50 ] && [ ! -e "$T/pipe.ready" ] && kill -0 "$reader" 2> /dev/null; do sleep 0.1; i=$((i + 1)); done
	# its starter's word for the motor, as zyapp writes it for an app that
	# was allowed the motor
	$AS sh -c 'echo motor > "$1/rumble/motor"' zyrun-check "$T"
	$AS "$Z" --rumble "$T/rumble" --motor --folder "$T/Music" Music --app "$T/app" --data "$T/data" -- \
		/app/zyrun-probe "$T/outside" nonet rumble
	rc=$?
	# Its reader ends when the box's writer has closed, or by itself where
	# no writer ever came
	wait "$reader"
	[ "$rc" = 0 ] && ok "with the motor's pipe: written in the box, and never read, changed or replaced there" ||
		bad "the program in the box with the motor's pipe ended with $rc"
	[ "$(cat "$T/rumble.got" 2> /dev/null)" = 5a64fa005a000000 ] &&
		ok "the two wishes it wrote came out here whole: a run of 250 ms at 100, and a stop" ||
		bad "what the box wrote into the motor's pipe came out as \"$(cat "$T/rumble.got" 2> /dev/null)\""
	[ "$(stat -c '%u %g %a %F' "$T/rumble/ask" 2> /dev/null)" = "65534 65534 2 fifo" ] &&
		ok "the pipe is another user's, with the one bit that lets everyone else write" ||
		bad "the motor's pipe is $(stat -c '%u %g %a %F' "$T/rumble/ask" 2>&1)"
	# The same folder right after it, for an app that was NOT allowed the
	# motor: the pipe all the same (every app says "the pause is taken" on
	# it), no --motor, and no word beside the pipe, as zyapp removes it
	$AS rm -f "$T/rumble/motor" "$T/pipe.ready" "$T/rumble.got"
	$AS build-native/zyrun-probe --pipe "$T" &
	reader=$!
	i=0
	while [ $i -lt 50 ] && [ ! -e "$T/pipe.ready" ] && kill -0 "$reader" 2> /dev/null; do sleep 0.1; i=$((i + 1)); done
	$AS "$Z" --rumble "$T/rumble" --folder "$T/Music" Music --app "$T/app" --data "$T/data" -- \
		/app/zyrun-probe "$T/outside" nonet pipe
	rc=$?
	wait "$reader"
	[ "$rc" = 0 ] && ok "an app that was not allowed the motor has the pipe too: ZY_PAUSED and no ZY_RUMBLE, no word for the motor beside it" ||
		bad "the program in the box with the pipe and no motor ended with $rc"
	[ "$(cat "$T/rumble.got" 2> /dev/null)" = 5b000000 ] &&
		ok "and \"the pause is taken\", which it wrote, came out here whole" ||
		bad "what the box wrote into the pipe came out as \"$(cat "$T/rumble.got" 2> /dev/null)\""
	out=$($AS "$Z" --motor --app "$T/app" --data "$T/data" -- /app/zyrun-probe "$T/outside" nonet 2>&1)
	rc=$?
	case $out in *"--motor needs --rumble"*) line=1 ;; *) line= ;; esac
	[ "$rc" = 125 ] && [ -n "$line" ] &&
		ok "--motor with no pipe: zyrun's line, its status 125, nothing started" ||
		bad "--motor with no pipe gave $rc and: $out"
	# The LEDs' pipe, the same way in: named, another user's, never read or
	# changed in the box
	$AS mkdir "$T/lights" && $AS mkfifo "$T/lights/ask"
	$AS "$Z" --lights "$T/lights" --folder "$T/Music" Music --app "$T/app" --data "$T/data" -- /app/zyrun-probe "$T/outside" nonet lights
	rc=$?
	[ "$rc" = 0 ] && [ "$(stat -c '%u %g %a %F' "$T/lights/ask" 2> /dev/null)" = "65534 65534 2 fifo" ] &&
		ok "with the LEDs' pipe: another user's and only written in the box, never read, changed or replaced there" ||
		bad "the program in the box with the LEDs' pipe ended with $rc, the pipe $(stat -c '%u %g %a %F' "$T/lights/ask" 2>&1)"
	$AS rm -f "$T/rumble/ask"
	$AS sh -c 'echo plain > "$1/rumble/ask"' zyrun-check "$T"
	out=$($AS "$Z" --rumble "$T/rumble" --app "$T/app" --data "$T/data" -- /app/zyrun-probe "$T/outside" nonet 2>&1)
	rc=$?
	case $out in
	*"zyrun: the motor's pipe is no pipe: $T/rumble/ask: "*) line=1 ;;
	*) line= ;;
	esac
	[ "$rc" = 125 ] && [ -n "$line" ] && [ "$(stat -c '%u %a' "$T/rumble/ask")" != "65534 2" ] &&
		ok "a plain file where the pipe should be: zyrun's line, its status 125, the file as it was" ||
		bad "a plain file as the motor's pipe gave $rc and: $out"

	# The pad: one made here (the probe's own --pad, through /dev/uinput),
	# read in the box and never written there
	$AS rm -f "$T/pad.name" "$T/data/pad-ready" "$T/data/pad-done"
	$AS build-native/zyrun-probe --pad "$T" &
	padpid=$!
	i=0
	while [ $i -lt 50 ] && [ ! -s "$T/pad.name" ] && kill -0 "$padpid" 2> /dev/null; do sleep 0.1; i=$((i + 1)); done
	if [ -s "$T/pad.name" ]; then
		node=$(cat "$T/pad.name")
		# As the computer has it: root's, its group and mode the system's
		# own (Ubuntu's udev gives an input node to the group input, 660,
		# once it hears of it, a container's stays root's)
		! command -v udevadm > /dev/null || $AS udevadm settle --timeout=30 || bad "udev is not done with the pad"
		node_was=$(stat -c '%u %g %a %t:%T %i' "/dev/input/$node" 2>&1)
		$AS "$Z" --folder "$T/Music" Music --app "$T/app" --data "$T/data" -- \
			/app/zyrun-probe "$T/outside" nonet "pad=$node"
		rc=$?
		[ "$rc" = 0 ] && ok "with a pad: its node in the box read only, and the press made outside read in there" ||
			bad "the program in the box with a pad ended with $rc"
		node_is=$(stat -c '%u %g %a %t:%T %i' "/dev/input/$node" 2>&1)
		case $node_was in "0 "*) line=1 ;; *) line= ;; esac
		[ -n "$line" ] && [ "$node_is" = "$node_was" ] &&
			ok "the system's own node of the pad is root's still, its group and its mode as they were: the box made one of its own" ||
			bad "the system's own node of the pad changed: $node_is, before the box $node_was"
		$AS sh -c ': > "$1/data/pad-done"' zyrun-check "$T"
		wait "$padpid"
	else
		wait "$padpid"
		echo "  (no pad could be made here, status $?: no /dev/uinput; the pad's press was not read in a box)"
	fi

	# An SDL program in the box, on a pad made the same way: what SDL's own
	# joystick code makes of a node it can read and not write
	if [ ! -x build-native/zyrun-sdlpad ]; then
		echo "  (no SDL2 to build with here: SDL's joystick code was not run in a box)"
	else
		$AS cp build-native/zyrun-sdlpad "$T/app/zyrun-sdlpad"
		$AS rm -f "$T/pad.name" "$T/data/pad-ready" "$T/data/pad-done"
		$AS build-native/zyrun-probe --pad "$T" &
		padpid=$!
		i=0
		while [ $i -lt 50 ] && [ ! -s "$T/pad.name" ] && kill -0 "$padpid" 2> /dev/null; do sleep 0.1; i=$((i + 1)); done
		if [ -s "$T/pad.name" ]; then
			$AS "$Z" --app "$T/app" --data "$T/data" -- /app/zyrun-sdlpad "zyrun check pad"
			rc=$?
			[ "$rc" = 0 ] &&
				ok "an SDL program in the box: the pad is its joystick, opened read only, its press an event, its rumble a no" ||
				bad "the SDL program in the box ended with $rc"
			$AS sh -c ': > "$1/data/pad-done"' zyrun-check "$T"
			wait "$padpid"
		else
			wait "$padpid"
			echo "  (no pad could be made here, status $?: SDL's joystick code was not run in a box)"
		fi
		$AS rm -f "$T/app/zyrun-sdlpad"
	fi

	# The whole card: one made here, the system's folders and the games
	# root in cases of their own, as a second card with ext4 may have them
	C=$T/card
	$AS mkdir -p "$C/ZyperOS" "$C/zyperos.NEXT" "$C/.userdata" "$C/Apps/other/data" "$C/Developer" "$C/.zyperos-twins" \
		"$C/Emulators/Flycast/config" "$C/Bios/PICO-8" "$C/roms/GBA" "$C/roms/PORTS" "$C/Music" \
		"$C/roms/J2ME" "$C/roms/OpenBOR" "$C/Saves/openbor/Saves" "$C/a
b"
	# shellcheck disable=SC2016 # the inner shell's own $1
	$AS sh -c 'echo "#!/bin/sh" > "$1/ZyperOS/launch.sh"; echo "#!/bin/sh" > "$1/zyperos.NEXT/launch.sh"
		echo secret > "$1/.userdata/secret"; echo save > "$1/Apps/other/data/save"
		echo "another app'"'"'s save" > "$1/.zyperos-twins/.1.zyperos-kept"
		echo key > "$1/Developer/authorized_keys"; echo "#!/bin/sh" > "$1/Emulators/Flycast/Flycast.sh"
		echo "[config]" > "$1/Emulators/Flycast/config/emu.cfg"
		echo program > "$1/Bios/PICO-8/pico8_64"; echo "#!/bin/sh" > "$1/roms/PORTS/port.sh"
		echo read > "$1/readme.txt"; ln -s /etc "$1/etc-link"
		echo "a jar" > "$1/roms/J2ME/game.jar"; echo "a pak" > "$1/roms/OpenBOR/game.pak"
		echo settings > "$1/Saves/openbor/Saves/game.cfg"' zyrun-check "$C"
	$AS cp build-native/zyrun-probe "$C/Music/run"
	before=$($AS sh -c 'cd "$1" && ls -A . ZyperOS zyperos.NEXT .userdata .zyperos-twins Apps Developer Emulators/Flycast Bios Bios/PICO-8 roms roms/PORTS; cat ZyperOS/launch.sh roms/PORTS/port.sh' zyrun-check "$C" 2>&1)
	# The cards' stage, as a keeper makes one: the card in its layers on
	# the stage's folder, the two pipes; and a reader of the first pipe
	# here, as the keeper is on a handheld
	K=$T/cards
	P=$PWD/build-native/zyrun-probe
	$AS mkdir "$K"
	$AS "$P" --stage make "$K" "$C" || bad "the stage could not be made here"
	$AS rm -f "$T/asked.ready" "$T/asked.got" "$T"/data/card-[1-6]
	$AS "$P" --asked "$T" "$K" &
	reader=$!
	i=0
	while [ $i -lt 50 ] && [ ! -e "$T/asked.ready" ] && kill -0 "$reader" 2> /dev/null; do sleep 0.1; i=$((i + 1)); done
	ZY_CARD_ASK=/elsewhere ZY_CARD_SAID=/elsewhere $AS "$Z" --cards "$K" --folder "$T/Music" Music --app "$T/app" --data "$T/data" -- \
		/app/zyrun-probe "$T/outside" nonet card,live,pipes > "$T/card.out" 2>&1 &
	box=$!
	# The steps the program waits for: a folder made with no layer and one
	# given its layer; that one renamed under a new layer; and removed
	step() {
		i=0
		while [ $i -lt 100 ] && [ ! -e "$T/data/$1" ] && kill -0 "$box" 2> /dev/null; do sleep 0.1; i=$((i + 1)); done
		[ -e "$T/data/$1" ]
	}
	step card-1 && $AS mkdir "$C/Late" "$C/Fresh" && $AS "$P" --stage add "$K" "$C" Fresh &&
		$AS sh -c ': > "$1/data/card-2"' zyrun-check "$T"
	step card-3 && $AS "$P" --stage drop "$K" Fresh && $AS mv "$C/Fresh" "$C/Renamed" &&
		$AS "$P" --stage add "$K" "$C" Renamed && $AS sh -c ': > "$1/data/card-4"' zyrun-check "$T"
	step card-5 && $AS "$P" --stage drop "$K" Renamed && $AS rmdir "$C/Renamed" &&
		$AS sh -c ': > "$1/data/card-6"' zyrun-check "$T"
	wait "$box"
	rc=$?
	wait "$reader"
	cat "$T/card.out"
	[ "$rc" = 0 ] && ok "with the whole card on its stage: all of it held" ||
		bad "the program in the box with the whole card ended with $rc"
	[ "$($AS cat "$C/roms/GBA/x.gba" 2> /dev/null)" = "a game" ] &&
		[ "$($AS cat "$C/Music/album/song" 2> /dev/null)" = la ] &&
		ok "the game it wrote into roms/GBA is on the card, and the file it made and moved in Music" ||
		bad "what the program wrote on the card is not in $C/roms/GBA and $C/Music/album"
	$AS rmdir "$C/Late" 2> /dev/null
	after=$($AS sh -c 'cd "$1" && ls -A . ZyperOS zyperos.NEXT .userdata .zyperos-twins Apps Developer Emulators/Flycast Bios Bios/PICO-8 roms roms/PORTS; cat ZyperOS/launch.sh roms/PORTS/port.sh' zyrun-check "$C" 2>&1)
	[ "$($AS sh -c 'for d; do echo "$d: $(ls -A "$d")"; done' ls "$C/roms/J2ME" "$C/roms/OpenBOR" "$C/Saves/openbor" 2> /dev/null | tr '\n' ' ')" = "$C/roms/J2ME: game.jar $C/roms/OpenBOR: game.pak $C/Saves/openbor: Saves " ] &&
		[ "$($AS cat "$C/roms/J2ME/game.jar")" = "a jar" ] && [ ! -e "$C/roms/Mine" ] && [ ! -e "$C/Saves/mine" ] &&
		ok "the folders of the systems whose games are programs (Java's, OpenBOR's, and OpenBOR's in Saves) are as they were on the card: no file more, none changed, none renamed" ||
		bad "a folder of programs changed under the app: $($AS ls -A "$C/roms/J2ME" "$C/roms/OpenBOR" "$C/Saves/openbor" 2>&1 | tr '\n' ' ')"
	[ "$before" = "$after" ] && [ ! -e "$C/roms/PORTS/x.sh" ] && [ ! -e "$C/ZyperOS.prev" ] && [ ! -e "$C/Fresh2" ] &&
		ok "its top, the system's own folders, what the system runs and the ports are as they were: no x.sh" ||
		bad "the card's own folders changed under the program: $after"
	case $($AS cat "$T/asked.got" 2> /dev/null) in
	"2 0 "*" My Comics|Comics") ok "the request it wrote into the stage's pipe came out here whole: a rename at the card's top" ;;
	*) bad "what the box wrote into the stage's pipe came out as \"$($AS cat "$T/asked.got" 2> /dev/null)\"" ;;
	esac
	[ "$(stat -c '%u %g %a %F' "$K/ask" 2> /dev/null)" = "65534 65534 2 fifo" ] &&
		[ "$(stat -c '%u %g %a %F' "$K/said" 2> /dev/null)" = "65534 65534 4 fifo" ] &&
		ok "the two pipes are another user's: one with the bit that lets everyone else write, one with the bit that lets them read" ||
		bad "the stage's pipes are $(stat -c '%u %g %a %F' "$K/ask" "$K/said" 2>&1)"
	$AS "$P" --stage end "$K"
	! grep -q "$T" /proc/self/mountinfo && ok "and no mount of the stage or the card's layers is left here" ||
		bad "the card's layers left a mount behind: $(grep "$T" /proc/self/mountinfo | head -3)"
	# A stage whose card nobody layered: a plain bind of the card, written
	# at its top. Never handed to an app.
	$AS mount -t tmpfs -o size=16k,mode=0755 stage "$K" && $AS mount --make-shared "$K" && $AS mkdir "$K/1" &&
		$AS mount --bind "$C" "$K/1" || bad "a stage could not be made here"
	out=$($AS "$Z" --cards "$K" --app "$T/app" --data "$T/data" -- /app/zyrun-probe "$T/outside" nonet card 2>&1)
	rc=$?
	case $out in
	*"zyrun: the card on its stage is not read only at its top: $K/1: "*) line=1 ;;
	*) line= ;;
	esac
	[ "$rc" = 125 ] && [ -n "$line" ] &&
		ok "a stage with the card bound on it as it is, with no layers: zyrun's line, its status 125, the program never started" ||
		bad "a stage with a card nobody layered gave $rc and: $out"
	$AS umount -l "$K/1"
	$AS mkfifo "$K/ask"
	out=$($AS "$Z" --cards "$K" --app "$T/app" --data "$T/data" -- /app/zyrun-probe "$T/outside" nonet 2>&1)
	rc=$?
	case $out in
	*"zyrun: the stage has one of its two pipes and not the other: $K: "*) line=1 ;;
	*) line= ;;
	esac
	[ "$rc" = 125 ] && [ -n "$line" ] && ok "a stage with one pipe of the two: the same status, nothing started" ||
		bad "a stage with one pipe gave $rc and: $out"
	$AS rm -f "$K/ask"
	$AS sh -c 'echo plain > "$1/ask"; echo plain > "$1/said"' zyrun-check "$K"
	out=$($AS "$Z" --cards "$K" --app "$T/app" --data "$T/data" -- /app/zyrun-probe "$T/outside" nonet 2>&1)
	rc=$?
	case $out in
	*"zyrun: the cards' pipe is no pipe: $K/ask: "*) line=1 ;;
	*) line= ;;
	esac
	[ "$rc" = 125 ] && [ -n "$line" ] && [ "$(stat -c '%u %a' "$K/ask")" != "65534 2" ] &&
		ok "plain files where the pipes should be: the same, the files as they were" ||
		bad "plain files as the stage's pipes gave $rc and: $out"
	$AS umount "$K"

	# A script for the buttons: the file read only in the box, and the
	# folder of the cache its pictures go to
	$AS sh -c 'printf "5 A press\n+2 quit\n" > "$1/start.keys"' zyrun-check "$T"
	$AS rm -rf "$T/cache/shots"
	ZY_KEYS=/elsewhere ZY_SHOTS=/elsewhere $AS "$Z" --cache "$T/cache" --keys "$T/start.keys" --folder "$T/Music" Music \
		--app "$T/app" --data "$T/data" -- /app/zyrun-probe "$T/outside" nonet cache,keys
	rc=$?
	[ "$rc" = 0 ] && [ "$($AS cat "$T/cache/shots/one.bmp" 2> /dev/null)" = "a picture" ] &&
		[ "$($AS cat "$T/start.keys")" = "5 A press
+2 quit" ] &&
		ok "with a script (--keys): read only in the box, its picture written into the cache's shots here, the script as it was" ||
		bad "the program in the box with a script ended with $rc"
	out=$($AS "$Z" --cache "$T/cache" --keys "$T/Music" --app "$T/app" --data "$T/data" -- /app/zyrun-probe "$T/outside" nonet 2>&1)
	rc=$?
	case $out in
	*"zyrun: the script is no plain file: $T/Music: "*) line=1 ;;
	*) line= ;;
	esac
	[ "$rc" = 125 ] && [ -n "$line" ] && ok "a folder given as the script: zyrun's line, its status 125" ||
		bad "a folder as the script gave $rc and: $out"

	# The second card on the stage. The stage as its keeper makes it
	# (tools/zyapp.c): a tmpfs the system's namespace shares, the card on
	# the second card's folder. The card: a filesystem of its own on a loop device
	# where the computer can make one, so that its being let go of shows
	# (the device is free again); else a tmpfs.
	S=$T/stage
	M=$T/second
	img=$T/second.img
	loopdev() { $AS losetup -j "$img" 2> /dev/null | sed 's/:.*//'; }
	second_on() {
		if [ -n "$looped" ]; then
			$AS mount -o loop "$img" "$M"
		else
			# RAM keeps nothing of a card that left: its game again
			$AS mount -t tmpfs second "$M" && $AS mkdir "$M/games" &&
				$AS sh -c 'echo link > "$1/games/zelda.gb"' zyrun-check "$M"
		fi
	}
	$AS mkdir "$S" "$M"
	looped=
	if command -v mke2fs > /dev/null 2>&1 && [ -e /dev/loop-control ] &&
	   $AS sh -c 'dd if=/dev/zero of="$1" bs=1024 count=4096 2> /dev/null && mke2fs -q -F "$1"' zyrun-check "$img" &&
	   $AS mount -o loop "$img" "$M" 2> /dev/null; then
		looped=1
	else
		$AS mount -t tmpfs second "$M"
	fi
	$AS mkdir "$M/games" && $AS sh -c 'echo link > "$1/games/zelda.gb"' zyrun-check "$M"
	$AS mount -t tmpfs -o size=64k,mode=0755 stage "$S" && $AS mount --make-shared "$S" && $AS mkdir "$S/2" &&
		$AS mount --bind "$M" "$S/2" || bad "the stage could not be made here"
	$AS rm -f "$T/data/card2-in" "$T/data/card2-out"
	$AS "$Z" --cards "$S" --folder "$T/Music" Music --app "$T/app" --data "$T/data" -- \
		/app/zyrun-probe "$T/outside" nonet card2 > "$T/card2.out" 2>&1 &
	box=$!
	i=0
	while [ $i -lt 100 ] && [ ! -e "$T/data/card2-in" ] && kill -0 "$box" 2> /dev/null; do sleep 0.1; i=$((i + 1)); done
	# The card goes: off the stage, and the system's own unmount
	$AS umount -l "$S/2"
	$AS umount "$M"
	i=0
	while [ $i -lt 100 ] && [ ! -e "$T/data/card2-out" ] && kill -0 "$box" 2> /dev/null; do sleep 0.1; i=$((i + 1)); done
	if [ -n "$looped" ]; then
		kill -0 "$box" 2> /dev/null && [ -z "$(loopdev)" ] &&
			ok "the card taken off its stage and unmounted: its filesystem is let go of while the app still runs (its loop device is free)" ||
			bad "the box still holds the second card after it was taken off the stage: $(loopdev)"
	else
		echo "  (no mke2fs or no loop device here: the card was a tmpfs, and its being let go of was not looked at)"
	fi
	# ...and comes back
	second_on && $AS mount --bind "$M" "$S/2"
	wait "$box"
	rc=$?
	cat "$T/card2.out"
	[ "$rc" = 0 ] && ok "with the second card on its stage: there, gone by itself, and there again" ||
		bad "the program in the box with the second card ended with $rc"
	$AS umount -l "$S/2" 2> /dev/null

	# The same card bound as a plain folder, for what a stage is for: the
	# box's mount of it is one the system's unmount never reaches
	if [ -n "$looped" ]; then
		$AS rm -f "$T/data/held" "$T/data/go"
		$AS "$Z" --folder "$M" Second --folder "$T/Music" Music --app "$T/app" --data "$T/data" -- \
			/app/zyrun-probe "$T/outside" nonet hold > "$T/hold.out" 2>&1 &
		box=$!
		i=0
		while [ $i -lt 100 ] && [ ! -e "$T/data/held" ] && kill -0 "$box" 2> /dev/null; do sleep 0.1; i=$((i + 1)); done
		$AS umount "$M"
		rc=$?
		held=$(loopdev)
		$AS sh -c ': > "$1/data/go"' zyrun-check "$T"
		wait "$box"
		i=0
		while [ $i -lt 50 ] && [ -n "$(loopdev)" ]; do sleep 0.1; i=$((i + 1)); done
		[ "$rc" = 0 ] && [ -n "$held" ] && [ -z "$(loopdev)" ] &&
			ok "bound as a plain folder it stays mounted in the box after the system's own unmount said yes, until the app ends: why it has a stage" ||
			bad "a second card bound as a plain folder: the unmount gave $rc, its device then \"$held\", after the app \"$(loopdev)\""
	else
		$AS umount "$M" 2> /dev/null
	fi
	$AS umount "$S"
	! grep -q "$T" /proc/self/mountinfo && ok "nothing of the stage or the card is left mounted here" ||
		bad "left mounted: $(grep "$T" /proc/self/mountinfo | head -3)"
	$AS rm -rf "$T"
fi

echo "zyrun: $fails failed"
[ "$fails" = 0 ]
