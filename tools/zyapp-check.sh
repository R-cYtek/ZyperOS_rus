#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-zyapp's second half (the first is tools/zyapp-check.c): an
# installed app's start, tools/zyapp.c, in the image and on Linux.
#
# 1. The image carries zyapp beside zyrun where the device starts apps (its
#    helper "apps"), and its "has" line then says apps.
# 2. Each handheld in config/handhelds, by the image it runs: its card
#    folder says HAS_APPS=1 exactly when its image carries zyapp (it has the
#    tools), and then it has portkeys, an app's MENU, POWER and way home.
#    Whether it starts apps is not said by its name: the kernel that runs
#    is asked at each start (zyrun --probe, launch.sh's apps_ask), and the
#    row says what the kernel as built answers, read from its config in so
#    many words (tools/kernelcfg.sh, as check-portkernel reads a kernel):
#    yes with the system call filter, loop devices and squashfs with xz;
#    no, and no Apps there, where it lacks the filter, loop devices or
#    squashfs. The one thing the probe cannot ask without a mount is a
#    pack's compression: a kernel that would pass it and has no xz for
#    squashfs fails here, since every app would be offered and none would
#    start. And its box is given the frame buffer's node (APP_FB=1) exactly
#    where SDL's driver there asks it for the screen's size (pvrfb).
#    And the keeper's one way to learn the app's end, read from the
#    source: the kernel's signal at its parent's end, its steps in order,
#    no pidfd and no second fork.
# 3. On Linux, as root (through sudo -n where it may), with mksquashfs and
#    loop devices: zyapp itself on packs made here. extract copies the
#    manifest, the icon and the texts out whole, leaves out what is too big
#    or is a link, and gives nothing for a manifest that breaks a rule or a
#    file that is no pack. start runs a program in the box through this
#    check's own zyrun: with what the player allowed in ZY_ALLOWED, its
#    folder and its cache made, and afterwards no mount, no loop device and
#    no folder of it left on the computer; with the launcher's file (--env)
#    each line inside its rule in the program's environment and no other
#    (LD_PRELOAD, a path off the system's folder); the folders the player
#    picked in /media, but one that is gone or is a link; and with the card
#    permission: the keeper's stage in the box with the system card on it
#    in its layers, and with a second card (--card2, a state file as
#    cardslot writes it) that card too, gone in the box and its filesystem
#    let go of when the state file says it left, back when it says it is
#    mounted again; what the app asks its keeper for through the stage's
#    pipes (src/cardask.h): a folder made, renamed and removed at the
#    card's top, written in the box at once by its new name; the system's
#    names, a link, a taken name, a FAT short name and a name no card takes
#    refused, each with its reason; a BIOS file a system lists put into
#    Bios, replaced only when asked, and removed, never your PICO-8, never
#    from a file the box hides or through a link the app made; a card with
#    no room ("the card is full", nothing left of the copy); the second
#    card asked about while it is in and after it went ("the card went
#    away"); and no keeper, stage or mount left once the app has ended, nor
#    for an app that has not the card; and a script for the buttons
#    (--keys) read only in the box with its pictures in the cache, none for
#    a start without the word, one under /tmp refused. And the limit on an
#    app's processes (src/zyrun.h, "How many processes"), where the kernel
#    has the pids controller: threads, then processes, made without end
#    and refused at the limit; the system's own processes starting
#    meanwhile; who is in the app's group and who is not; the group empty
#    after each of the ends launch.sh gives an app, and removed by zyapp
#    sweep. And "these files moved" at the keeper's own program: an app
#    that says 40 moves and ends at once has all 40 in the list with the
#    run's end; one that a person ends in the middle has its end and every
#    move it said; and where the keeper does not get to read while more
#    moves are said than the pipe holds, the list says "not whole".
#    Elsewhere it says it skipped.
set -u
cd "$(dirname "$0")/.."
. tools/check-as-root.sh
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }

# 1.
echo "the image"
grep -q '^HELPER_ELF_apps := $(BUILD)/zyapp$' mk/cross.mk &&
	grep -q '^$(BUILD)/zyapp: tools/zyapp.c tools/zycard.h src/cardlogs.h src/reportcard.h src/safemove.h src/zyapp.c src/zyapp.h src/zyrun.c src/zyrun.h src/cardown.h src/cardruns.h src/zypack.c src/zypack.h src/logcap.c src/logcap.h src/cardask.c src/cardask.h src/cardbios.h src/carddo.c src/carddo.h src/sendkeep.c src/sendkeep.h src/sendask.c src/sendask.h src/sendlink.c src/sendlink.h src/movedkeep.c src/movedkeep.h src/movedlist.c src/movedlist.h src/movedfold.c src/movedfold.h$' mk/cross.mk &&
	ok "a device that starts apps builds it, with -Werror (mk/cross.mk, its helper \"apps\")" ||
	bad "mk/cross.mk does not build zyapp for the helper \"apps\""
mkdir -p build-native
python3 tools/cardgen.py bios > build-native/cardbios.h 2> build-native/cardbios.log &&
	cmp -s build-native/cardbios.h src/cardbios.h &&
	ok "src/cardbios.h, the BIOS names its keeper puts into Bios for an app, is what config/systems.cfg lists: $(grep -c '^	{ "' src/cardbios.h | tr -d ' ') names, the largest $(sed -n 's/^#define CARDBIOS_LARGEST \([0-9]*\)u$/\1/p' src/cardbios.h) bytes of the 67108864 one may be" ||
	bad "src/cardbios.h is not what tools/cardgen.py writes from config/systems.cfg (make sdk-facts): $(cat build-native/cardbios.log)"
# What each system's games are, data or programs (config/systems.cfg's
# files lines), and the folders an app's box keeps read only for it
python3 tools/cardgen.py runs > build-native/cardruns.h 2> build-native/cardruns.log &&
	cmp -s build-native/cardruns.h src/cardruns.h &&
	ok "src/cardruns.h, the folders of the systems whose games are programs, is what config/systems.cfg says: $(grep -c '^	X("[^"]*")' src/cardruns.h | tr -d ' ') in a games root, $(grep -c '^	X("[^"]*", "' src/cardruns.h | tr -d ' ') in a folder of the player's; every system says which it is" ||
	bad "src/cardruns.h is not what tools/cardgen.py writes from config/systems.cfg (make sdk-facts): $(cat build-native/cardruns.log)"
said=$(python3 - << 'PY' 2>&1
import importlib.util, pathlib, sys, tempfile
spec = importlib.util.spec_from_file_location("cardgen", "tools/cardgen.py")
gen = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gen)
text = gen.SYSTEMS.read_text(encoding="utf-8")
tmp = pathlib.Path(tempfile.mkdtemp()) / "systems.cfg"
def refused(changed, word):
    tmp.write_text(changed, encoding="utf-8")
    gen.SYSTEMS = tmp
    try:
        gen.runs()
    except SystemExit as e:
        return word in str(e)
    return False
bad = []
if not refused(text.replace("files|GBA|data\n", ""), "does not say what GBA's games are"): bad.append("a system with no files line")
if not refused(text.replace("files|J2ME|programs\n", ""), "does not say what J2ME's games are"): bad.append("J2ME with no files line")
if not refused(text + "files|NOPE|data\n", "which no sys line has"): bad.append("a files line for no system")
if not refused(text.replace("files|GBA|data", "files|GBA|maybe"), "is not files|TAG|data"): bad.append("a third value")
if not refused(text.replace("files|GBA|data", "files|GBA"), "is not files|TAG|data"): bad.append("no value")
if not refused(text + "files|GBA|programs\n", "says twice"): bad.append("two lines for one system")
if not refused(text.replace("files|OPENBOR|programs|Saves/openbor", "files|OPENBOR|programs|Saves/a/b"), "is not TOP/FOLDER"): bad.append("a folder three deep")
gen.SYSTEMS = pathlib.Path("config/systems.cfg")
folders, under = gen.runs()
if "J2ME" not in folders or "OpenBOR" not in folders or ("Saves", "openbor") not in under: bad.append("the lists")
print("; ".join(bad))
PY
)
[ -z "$said" ] &&
	ok "a system cannot be added without the answer: one with no files line, a line for no system, a third value, no value, two lines for one system and a folder that is not TOP/FOLDER each stop tools/cardgen.py, which names the system" ||
	bad "tools/cardgen.py took a systems file it must refuse: $said"
grep -q '$(INSTALL) -D -m 0755 $(@D)/$(ZYPEROS_BUILD_DIR)/zyapp $(TARGET_DIR)/usr/lib/zyperos/zyapp' \
	plastron/buildroot/package/zyperos/zyperos.mk &&
	grep -q '$(if $(filter apps,$(ZYDEV_HELPERS)),$(ZYPEROS_INSTALL_ZYAPP))' \
	plastron/buildroot/package/zyperos/zyperos.mk &&
	ok "its image carries it in /usr/lib/zyperos, beside zyrun (plastron's package/zyperos)" ||
	bad "plastron's package/zyperos does not put zyapp in /usr/lib/zyperos for a device that starts apps"
grep -q "printf 'has%s.n' .*\$(if \$(filter apps,\$(ZYDEV_HELPERS)), apps)\"" \
	plastron/buildroot/package/zyperos/zyperos.mk &&
	ok "and its \"has\" line says apps (/etc/zyperos/system)" ||
	bad "the image's \"has\" line does not say apps where it carries zyapp"

# How the keeper learns the app's end: one way, on every kernel. It is a
# child of the process that becomes the app, and the kernel sends it a
# signal at its parent's end. No pidfd (Linux 5.3), which a handheld on
# Linux 4.9 has not; no second process between them, which would make the
# keeper somebody else's child; and its four steps in their order, the
# parent looked at last, for one that ended before the kernel was asked.
at() { grep -n -F "$1" tools/zyapp.c | head -n 1 | cut -d: -f1; }
n1=$(at 'sigprocmask(SIG_BLOCK, &gone, NULL)') n2=$(at 'signalfd(-1, &gone, SFD_CLOEXEC | SFD_NONBLOCK)')
n3=$(at 'prctl(PR_SET_PDEATHSIG, KEEPER_GONE, 0, 0, 0)') n4=$(at 'if (getppid() != app) _exit(0);')
[ -n "$n1" ] && [ -n "$n2" ] && [ -n "$n3" ] && [ -n "$n4" ] && [ "$n1" -lt "$n2" ] && [ "$n2" -lt "$n3" ] && [ "$n3" -lt "$n4" ] &&
	ok "the keeper asks the kernel for the app's end (PR_SET_PDEATHSIG): its signal blocked, read from a file, asked for, and then its parent looked at" ||
	bad "tools/zyapp.c's keeper_follow does not block the signal, open its file, ask the kernel and look at its parent, in that order"
! grep -q -i 'pidfd' tools/zyapp.c && [ "$(grep -c 'fork()' tools/zyapp.c)" = 1 ] &&
	grep -q 'if ((keeper_pid = fork()) < 0) die("starting the cards. keeper", NULL);' tools/zyapp.c &&
	grep -q 'fds\[0\].fd = keeper_follow(app);' tools/zyapp.c &&
	ok "that is its one way: no pidfd_open, and it is forked once, a child of the process that becomes the app" ||
	bad "tools/zyapp.c's keeper has a pidfd, a second fork, or does not wait on keeper_follow's file"

# An app's own group of processes (src/zyrun.h, "How many processes"): the
# plan, read from the sources. One cgroup2 mount, the system's start's;
# zyapp mounts none; the one process that becomes the app is moved, last
# before zyrun, after its keeper was started; nothing but "+pids" is handed
# on, so whichever other controllers a kernel has stay as they are; and no
# process is ever written into the root's or the parent's list.
INIT=plastron/buildroot/package/zyperos/zyperos.init
n1=$(at 'keeper_start(card_dir,') n2=$(at '	tasks_limit(!given->computer);') n3=$(at 'execv(p.argv[0], (char *const *)p.argv);')
[ -n "$n1" ] && [ -n "$n2" ] && [ -n "$n3" ] && [ "$n1" -lt "$n2" ] && [ "$n3" = $((n2 + 1)) ] &&
	[ "$(grep -c '	tasks_limit(!given->computer);' tools/zyapp.c)" = 1 ] &&
	ok "zyapp start puts its own process into the app's group last, on the line before it becomes zyrun, after the keeper was started: the keeper stays with the system's processes, and all the app starts is counted" ||
	bad "tools/zyapp.c's start does not call tasks_limit once, after keeper_start and on the line before the execv of zyrun"
code() { grep -v '^[[:space:]]*/\{0,1\}\*' tools/zyapp.c; } # its lines but for a comment's
[ "$(code | grep -c 'cgroup\.procs' | tr -d ' ')" = 1 ] && [ "$(code | grep -c 'file_put(' | tr -d ' ')" = 6 ] &&
	grep -q 'snprintf(path, sizeof path, "%s/cgroup.procs", group);' tools/zyapp.c &&
	grep -q 'snprintf(text, sizeof text, "%ld", (long)getpid());' tools/zyapp.c &&
	! grep -q 'ZYRUN_TASKS_PARENT "/cgroup.procs"\|ZYRUN_TASKS_MOUNT "/cgroup.procs"' tools/zyapp.c &&
	ok "the one process it writes into a group is itself, into the group of its run: never one into the parent of the apps' groups, never one into the root, and no other process moved" ||
	bad "tools/zyapp.c writes a cgroup.procs other than its own run's group's, or a process other than itself"
[ "$(code | grep -c 'subtree_control' | tr -d ' ')" = 2 ] &&
	grep -q 'file_put(ZYRUN_TASKS_MOUNT "/cgroup.subtree_control", "+pids")' tools/zyapp.c &&
	grep -q 'file_put(ZYRUN_TASKS_PARENT "/cgroup.subtree_control", "+pids")' tools/zyapp.c &&
	! grep -q 'pids\.max' sd/zyperos/launch.sh "$INIT" &&
	[ "$(code | grep -c '/pids\.max' | tr -d ' ')" = 1 ] && grep -q 'snprintf(path, sizeof path, "%s/pids.max", group);' tools/zyapp.c &&
	ok "the pids controller alone is handed on, by the root and by the parent, and the one limit set is the run's group's: no other controller named, no setting on the root group" ||
	bad "tools/zyapp.c hands on something other than +pids from the root and the parent, or a pids.max is set elsewhere than on a run's group"
# The splash handoff sets a variable on the launcher command. Count the
# command itself, in either image, and require one earlier mount call.
groups_before_launch() {
	awk '
		/^	groups_mount$/ { mounts++; mount_line = NR }
		/^		(SPLASH_STILL_SYNC=1[[:blank:]]+)?sh "\$LAUNCH" < \/dev\/null([[:blank:]]|$)/ { launches++; launch_line = NR }
		END { exit !(mounts == 1 && launches == 1 && mount_line < launch_line) }
	'
}
for start in 'sh "$LAUNCH" < /dev/null' 'SPLASH_STILL_SYNC=1 sh "$LAUNCH" < /dev/null'; do
	printf '\tgroups_mount\n\t\t%s\n' "$start" | groups_before_launch || bad "missed the launch after groups_mount: $start"
	if printf '\t\t%s\n\tgroups_mount\n' "$start" | groups_before_launch; then
		bad "accepted the launch before groups_mount: $start"
	fi
done
! grep -q 'cgroup2"' tools/zyapp.c tools/zyrun.c src/zyrun.c && ! grep -q 'mount -t cgroup\|umount.*cgroup' sd/zyperos/launch.sh sd/*/device.sh &&
	[ "$(grep -c 'mount -t cgroup2 ' "$INIT" | tr -d ' ')" = 1 ] && ! grep -q 'umount.*cgroup\|-t cgroup ' "$INIT" &&
	groups_before_launch < "$INIT" &&
	grep -q "mount -t cgroup2 -o nosuid,nodev,noexec cgroup2 $(sed -n 's/^#define ZYRUN_TASKS_MOUNT  *"\(.*\)"$/\1/p' src/zyrun.h) " "$INIT" &&
	ok "cgroup2 is mounted in one place, once, by the system's start before launch.sh (plastron's zyperos.init), where src/zyrun.h says; zyapp, zyrun and launch.sh mount none, and nothing unmounts it" ||
	bad "cgroup2 is not mounted once in zyperos.init's start before launch.sh at ZYRUN_TASKS_MOUNT, or something else mounts or unmounts it"
[ "$(sed -n 's/^APP_TASKS=//p' sd/zyperos/launch.sh)" = /sys/fs/cgroup/zyperos-apps ] &&
	grep -q '^#define ZYRUN_TASKS_PARENT ZYRUN_TASKS_MOUNT "/zyperos-apps"$' src/zyrun.h &&
	grep -q '^#define ZYRUN_TASKS_GROUP  ZYRUN_TASKS_PARENT "/app\."$' src/zyrun.h &&
	grep -q '\[ -f "\$APP_TASKS/app\.\$1/cgroup\.kill" \] || return 0' sd/zyperos/launch.sh &&
	ok "launch.sh names an app's group as zyapp makes it, and writes its cgroup.kill only where the kernel has that file: the signals end an app on every kernel" ||
	bad "launch.sh's APP_TASKS is not src/zyrun.h's parent of the apps' groups, or its kill of a group does not first look for the file"

# The word that asks nothing of a kernel is a computer's alone
[ -z "$(grep -rl -e '--computer' sd src plastron store tools/*.c 2> /dev/null | grep -v -e '^src/zyrun\.h$' -e '^tools/zyapp\.c$')" ] &&
	grep -q -e '--kernel "$APPS_KERNEL"' sd/zyperos/launch.sh &&
	ok "launch.sh's start names the level, and no file of a handheld's has zyapp's --computer" ||
	bad "a file of a handheld's has zyapp's --computer, or launch.sh's start names no level: $(grep -rl -e '--computer' sd src plastron store tools/*.c | grep -v -e '^src/zyrun\.h$' -e '^tools/zyapp\.c$')"

# 2.
echo "each handheld"
PLASTRON_BOARDS=plastron/buildroot/board
. plastron/scripts/flavor.sh
. tools/kernelcfg.sh
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
# What zyrun --probe asks the running kernel, and the pack's compression. Each
# is on the one list of what a kernel that states a level for apps is built
# with, which its build is held to (plastron's board/zyperos/apps-level.needs,
# make check-appslevel); here it says what the probe would answer. A kernel
# without the limit on an app's processes (CGROUPS, CGROUP_PIDS) holds no box,
# as one with no system call filter holds none, and apps are closed there.
NEEDS="SECCOMP SECCOMP_FILTER BLK_DEV_LOOP SQUASHFS CGROUPS CGROUP_PIDS SQUASHFS_XZ"
for o in $NEEDS; do
	grep -qx "$o=y\( named\)\{0,1\}" plastron/buildroot/board/zyperos/apps-level.needs ||
		bad "$o, which an app's box needs, is not on plastron's list (board/zyperos/apps-level.needs)"
done
closed=
seen=0 yes=0
for name in $(kernel_handhelds); do
	img=$(handheld_image "$name")
	card=0 image=0
	grep -Eq '^HAS_APPS=1([[:space:]]|$)' "sd/$img/device.sh" 2> /dev/null && card=1
	case " $(sed -n 's/^ZYDEV_HELPERS = *//p' "config/device/$img.mk") " in *" apps "*) image=1 ;; esac
	if [ "$card" != "$image" ]; then
		bad "$name: sd/$img/device.sh says HAS_APPS=$card, and its image carries zyapp: $image (src/device/${img}_build.c)"
		continue
	fi
	grep -Eq '^HAS_APPS=[01]([[:space:]]|$)' "sd/$img/device.sh" 2> /dev/null ||
		bad "$name: sd/$img/device.sh does not say HAS_APPS, 0 or 1"
	[ "$card" = 1 ] || { ok "$name has no tools for apps: no zyapp in its image, HAS_APPS=0, so no Apps there whatever its kernel"; continue; }
	seen=$((seen + 1))
	# portkeys is an app's MENU and POWER, and what MENU+START finds to end
	# (tools/zyhome.c looks for the port record's path in a command line,
	# which over an app is portkeys's): none, and an app cannot be left
	grep -Eq '^HAS_PORTKEYS=1([[:space:]]|$)' "sd/$img/device.sh" 2> /dev/null ||
		bad "$name has the tools for apps with no portkeys (HAS_PORTKEYS=1): an app would have no MENU, no POWER and no way home"
	# The frame buffer's node in its box, where SDL asks it and nowhere else
	fb=0 pvrfb=0
	grep -Eq '^APP_FB=1([[:space:]]|$)' "sd/$img/device.sh" 2> /dev/null && fb=1
	grep -Eq '^export (.* )?SDL_VIDEODRIVER=pvrfb( |$)' "sd/$img/device.sh" 2> /dev/null && pvrfb=1
	[ "$fb" = "$pvrfb" ] ||
		bad "$name: APP_FB=$fb in sd/$img/device.sh, and SDL's driver there asks the frame buffer for the screen's size: $pvrfb"
	if ! kernel_configs "$name" "$T"; then
		bad "$name has the tools for apps, and $KWHY"
		continue
	fi
	# shellcheck disable=SC2086 # NEEDS one option a word; paths of plastron's, no spaces
	miss=$(kernel_unset $NEEDS -- $KCFG)
	# What the probe asks the running kernel: everything but the compression
	asked=
	for o in $miss; do
		[ "$o" = SQUASHFS_XZ ] || asked="$asked $o"
	done
	if [ -z "$miss$asked" ]; then
		yes=$((yes + 1))
		ok "$name has the tools, and the probe decides: its kernel as built ($KWHAT) has the filter, loop devices, squashfs with xz and the limit on processes, so it holds an app's box"
	elif [ -n "$asked" ]; then
		closed="$closed $name (its kernel lacks:$asked);"
		ok "$name has the tools, and the probe decides: its kernel as built ($KWHAT) lacks:$asked, so it says no and there is no Apps"
	else
		bad "$name has the tools, and its kernel ($KWHAT) would pass the probe with no xz for squashfs (CONFIG_SQUASHFS_XZ): every app would be offered and none would start"
	fi
done
# No failure here, and never silent
[ -z "$closed" ] || echo "  WARN apps are closed by the kernel as built on:$closed"
[ "$seen" -gt 0 ] || bad "no handheld in config/handhelds has the tools for apps: this check read no kernel"
[ "$yes" -gt 0 ] || echo "  WARN no handheld's kernel as built holds an app's box: only the Simulator starts apps"

# 3.
echo "zyapp on a pack"
runs=
if [ "$(uname -s)" != Linux ]; then
	echo "  skipped: mount namespaces and loop devices are Linux's"
else
	case $(uname -m) in
	aarch64 | arm64 | x86_64) runs=1 ;;
	*) echo "  skipped: zyrun lists the system calls of aarch64 and x86-64, not $(uname -m)'s" ;;
	esac
fi
if [ -n "$runs" ]; then
	mkdir -p build-native
	W=$PWD/build-native
	rm -f "$W/zyapp" "$W/zyapp-said" "$W/zyapp-zyrun" "$W/zyapp-prog" "$W/zyapp-probe"
	# Built wherever it can be, so a line that does not compile is found
	# where the run itself is skipped
	{
		${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -O1 -g -Isrc -DZYAPP_ZYRUN="\"$W/zyapp-zyrun\"" \
			-o "$W/zyapp" tools/zyapp.c src/zyapp.c src/zyrun.c src/zypack.c src/logcap.c src/cardask.c src/carddo.c src/sendkeep.c src/sendask.c src/sendlink.c src/movedkeep.c src/movedlist.c src/movedfold.c -lpthread
		# The same on a kernel that states what the check says it states
		# (tools/uname-said.c): no computer's own states a level for apps
		${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -O1 -g -Duname=uname_said -Isrc -DZYAPP_ZYRUN="\"$W/zyapp-zyrun\"" \
			-o "$W/zyapp-said" tools/zyapp.c tools/uname-said.c src/zyapp.c src/zyrun.c src/zypack.c src/logcap.c src/cardask.c src/carddo.c src/sendkeep.c src/sendask.c src/sendlink.c src/movedkeep.c src/movedlist.c src/movedfold.c -lpthread
		${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -O1 -g -Isrc -o "$W/zyapp-zyrun" tools/zyrun.c src/zyrun.c
		# The program of the check's packs: what its environment says, and
		# the folders it has in /media, into /data/ran
		printf '%s\n' '#include <dirent.h>' '#include <stdio.h>' '#include <stdlib.h>' '#include <string.h>' \
			'static const char *const V[] = { "ZY_ALLOWED", "ZY_FACTS", "ZY_THEME", "ZY_TONE", "ZY_ACCENT", "ZY_LANG",' \
			'  "ZY_SOUNDS", "ZY_SOUND_LEVEL", "ZY_CLOCK", "TZ", "ZY_RUMBLE_LEVEL", "ZY_BATTERY_ICON", "ZY_CACHE_DIR",' \
			'  "ZY_PICKER", "ZY_PICKED", "LD_PRELOAD", "card2" };' \
			'int main(void) { FILE *f = fopen("/data/ran", "w"); DIR *d = opendir("/media"); struct dirent *e;' \
			'  char names[8][80]; int n = 0, i, j; if (!f) return 3;' \
			'  for (i = 0; i < (int)(sizeof V / sizeof V[0]); i++)' \
			'    fprintf(f, "%s=%s\n", V[i], getenv(V[i]) ? getenv(V[i]) : "unset");' \
			'  while (d && n < 8 && (e = readdir(d))) if (e->d_name[0] != 46) snprintf(names[n++], 80, "%.79s", e->d_name);' \
			'  for (i = 0; i < n; i++) for (j = i + 1; j < n; j++) if (strcmp(names[j], names[i]) < 0) {' \
			'    char t[80]; strcpy(t, names[i]); strcpy(names[i], names[j]); strcpy(names[j], t); }' \
			'  fprintf(f, "media="); for (i = 0; i < n; i++) fprintf(f, "%s%s", i ? "|" : "", names[i]);' \
			'  fprintf(f, "\n"); return fclose(f) ? 4 : 0; }' \
			> "$W/zyapp-prog.c"
		${CC:-cc} -O1 -o "$W/zyapp-prog" "$W/zyapp-prog.c"
		${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -O1 -g -pthread -Isrc -o "$W/zyapp-probe" tools/zyrun-probe.c \
			src/zyrun.c src/cardask.c
	} 2> "$W/zyapp.log"
	AS=
	if [ "$(id -u)" != 0 ]; then
		if sudo -n true 2> /dev/null; then AS="sudo -n"; else AS=none; fi
	fi
	if [ ! -x "$W/zyapp" ] || [ ! -x "$W/zyapp-said" ] || [ ! -x "$W/zyapp-zyrun" ] || [ ! -x "$W/zyapp-prog" ] || [ ! -x "$W/zyapp-probe" ]; then
		bad "tools/zyapp.c, tools/zyrun.c or the check's program does not build: $(cat "$W/zyapp.log")"
		runs=
	elif ! command -v mksquashfs > /dev/null 2>&1; then
		echo "  skipped: no mksquashfs on this computer (squashfs-tools)"
		runs=
	elif [ "$AS" = none ]; then
		echo "  skipped: not root, and no sudo -n"
		runs=
	elif [ ! -e /dev/loop-control ] || ! grep -q squashfs /proc/filesystems; then
		echo "  skipped: no loop devices or no squashfs in this kernel"
		runs=
	else
		cap=$($AS sed -n 's/^CapEff:[[:space:]]*//p' /proc/self/status)
		if [ $(( (0x${cap:-0} >> 21) & 1 )) != 1 ]; then
			echo "  skipped: root may not mount here (no CAP_SYS_ADMIN, as in a container)"
			runs=
		fi
	fi
fi
if [ -n "$runs" ]; then
	Z=$W/zyapp
	# Not in /tmp: zyapp covers /tmp in its own namespace, for the pack's
	# mount, and a card there would be under the cover. A handheld's card
	# is at /mnt.
	D=$($AS mktemp -d /var/tmp/zyapp-check.XXXXXX)
	$AS chmod 755 "$D"
	$AS chown "$(id -u)" "$D"

	# zyapp sweep (run_app's, before an app and after it): what an app made
	# of System V shared memory and semaphores is gone before the next
	# program starts. An app as hostile as its box lets it be (the probe's
	# ipcleft): a segment and a semaphore set under the key the sound's mix
	# uses, the segment written, the semaphore taken and never given back,
	# which would leave the next program to open the sound waiting for ever.
	# Ended by its own end, and by a kill.
	I=$D/ipc
	P=$W/zyapp-probe
	mkdir -p "$I/app" "$I/data" "$I/Music" && cp "$P" "$I/app/zyrun-probe"
	$AS "$Z" sweep "before the check" 2> /dev/null
	[ "$("$P" --ipc count)" = 0 ] && ok "zyapp sweep: no segment and no semaphore set under the mix's key to begin with" ||
		bad "zyapp sweep left: $("$P" --ipc count)"
	$AS "$W/zyapp-zyrun" --folder "$I/Music" Music --app "$I/app" --data "$I/data" -- \
		/app/zyrun-probe /nowhere-outside nonet ipcleft > "$I/out" 2>&1
	rc=$?
	[ "$rc" = 0 ] && [ "$("$P" --ipc count)" = "2 held attached 0" ] &&
		ok "an app that made a segment and a semaphore set under the mix's key, took the semaphore and ended: both outlive it, the semaphore held, no process attached" ||
		bad "after the app that leaves a segment and a held semaphore ($rc): $("$P" --ipc count); $(tail -n 3 "$I/out")"
	said=$($AS "$Z" sweep "after the app" 2>&1)
	rc=$?
	case $said in
	*"zyapp: sweep after the app: 1 shared memory segments (0 still attached), 1 semaphore sets and 0 message queues removed"*) line=1 ;;
	*) line= ;;
	esac
	[ "$rc" = 0 ] && [ -n "$line" ] && [ "$("$P" --ipc count)" = 0 ] &&
		ok "zyapp sweep after it: both gone, and its line says what went and that no process had the segment attached" ||
		bad "zyapp sweep after the app gave $rc, \"$said\", and left: $("$P" --ipc count)"
	$AS rm -f "$I/data/ipc-made" "$I/data/pid"
	$AS "$W/zyapp-zyrun" --folder "$I/Music" Music --app "$I/app" --data "$I/data" -- \
		/app/zyrun-probe /nowhere-outside nonet ipcleft,ipcwait > "$I/out" 2>&1 &
	box=$!
	i=0
	while [ $i -lt 100 ] && [ ! -s "$I/data/pid" ] && kill -0 "$box" 2> /dev/null; do sleep 0.1; i=$((i + 1)); done
	[ -s "$I/data/pid" ] && $AS kill -KILL "$(cat "$I/data/pid")"
	wait "$box" 2> /dev/null
	[ "$("$P" --ipc count)" = "2 held attached 0" ] &&
		ok "the same app ended by a kill, with the segment attached and the semaphore held: both are there after it" ||
		bad "after the app that was killed: $("$P" --ipc count); $(tail -n 3 "$I/out")"
	$AS "$Z" sweep "after the kill" 2> /dev/null
	[ "$("$P" --ipc count)" = 0 ] && ok "zyapp sweep after it: both gone" ||
		bad "zyapp sweep after the killed app left: $("$P" --ipc count)"
	# A segment a process still has attached (none of the system's has one
	# where run_app sweeps; were one there, it must not be left under the
	# key for an app to join): taken from its key, and said
	rm -f "$I/held"
	"$P" --ipc hold "$I/held" &
	holder=$!
	i=0
	while [ $i -lt 50 ] && [ ! -e "$I/held" ] && kill -0 "$holder" 2> /dev/null; do sleep 0.1; i=$((i + 1)); done
	said=$($AS "$Z" sweep "with a holder" 2>&1)
	case $said in
	*"the segment with key 0x400 is still attached by 1 (made by process $holder, "*) line=1 ;;
	*) line= ;;
	esac
	[ -n "$line" ] && [ "$("$P" --ipc count)" = 0 ] && kill -0 "$holder" 2> /dev/null &&
		ok "a segment a process still has attached: taken from its key, so no program that opens the sound next joins it, and the line names who made it" ||
		bad "zyapp sweep with a process attached said \"$said\" and left: $("$P" --ipc count)"
	kill "$holder" 2> /dev/null
	wait "$holder" 2> /dev/null
	# And the app's output in the launcher's log (zyapp log with the app's
	# id): whole lines only, each begun with the id and a bar, so nothing an
	# app writes reads there as a line of the system's; its own log.txt has
	# its bytes as they are
	L=$I/log.txt
	logged() { rm -f "$L"; "$Z" log "$L" block-drop 2> /dev/null; }
	said=$(printf 'hello\nzystore: a line made to look like the system'"'"'s\nno end' | logged)
	[ "$said" = "block-drop| hello
block-drop| zystore: a line made to look like the system's
block-drop| no end" ] && [ "$(cat "$L")" = "hello
zystore: a line made to look like the system's
no end" ] &&
		ok "zyapp log: a line shaped like the system's own after a new line is the app's, marked with its id; output that ends with no new line has one added; log.txt has the output as it was written" ||
		bad "zyapp log passed on: $said"
	said=$(printf 'first\rapp: ended, 0\nred \033[31mtext\033[0m\a\b\ttab\177\n\302\233K csi\n' | logged | od -c | tr -s ' \n' ' ')
	want=$(printf 'block-drop| first?app: ended, 0\nblock-drop| red ?[31mtext?[0m?? tab?\nblock-drop| ?K csi\n' | od -c | tr -s ' \n' ' ')
	[ "$said" = "$want" ] && [ "$(od -c < "$L" | grep -c '033')" -ge 1 ] &&
		ok "a carriage return, an escape sequence, a bell, a backspace, a delete and a control of the second set become \"?\", a tab a space: no byte that moves a terminal's cursor reaches the launcher's log; log.txt keeps them" ||
		bad "zyapp log with control bytes passed on: $said"
	said=$(head -c 102400 /dev/zero | tr '\0' 'x' | logged)
	[ "$(printf '%s\n' "$said" | grep -c '^block-drop|+\{0,1\} x*$')" = "$(printf '%s\n' "$said" | grep -c '^block-drop')" ] &&
		[ "$(printf '%s\n' "$said" | sed -n '1p' | cut -c1-12)" = "block-drop| " ] &&
		[ "$(printf '%s\n' "$said" | sed -n '2p' | cut -c1-13)" = "block-drop|+ " ] &&
		[ "$(printf '%s\n' "$said" | awk '{ if (length($0) > 600) n++ } END { print n + 0 }')" = 0 ] &&
		[ "$(printf '%s\n' "$said" | tail -n 1)" = "zyapp: the rest of its output is in $L" ] &&
		[ "$(wc -c < "$L" | tr -d ' ')" = 102400 ] &&
		ok "a line of 100 KB with no new line: lines of 512 bytes at the most, the first marked, each further one marked as going on, zyapp's own line after the 64 KB it passes, all of it in log.txt" ||
		bad "zyapp log with a line of 100 KB passed on $(printf '%s\n' "$said" | wc -l | tr -d ' ') lines, the first: $(printf '%s\n' "$said" | sed -n '1p' | cut -c1-40)"
	manifest() {
		printf '%s\n' 'zyper-pack 1' "id $1" 'name Block Drop' 'by kaori' 'kind games' 'what Puzzle game' \
			'line Falling blocks.' 'version 3.2.0' 'build 32' 'api 1' 'runtime native' \
			'exec bin/prog' 'license GPL-3.0-or-later' 'source https://git.example.org/kaori/block-drop' \
			'asks internet High scores' 'asks rumble When a line clears' 'folder Books'
	}
	# pack NAME ID: a tree and its squashfs, xz as a pack is
	pack() {
		mkdir -p "$D/$1/bin"
		manifest "$2" > "$D/$1/zyper.manifest"
		cp "$W/zyapp-prog" "$D/$1/bin/prog"
		printf 'icon' > "$D/$1/icon.png"
		echo "About it." > "$D/$1/about.txt"
	}
	squash() { mksquashfs "$D/$1" "$D/$1.zyper" -comp xz -noappend -all-root -quiet > /dev/null 2>&1; }
	loops() { $AS sh -c 'cat /sys/block/loop*/loop/backing_file 2> /dev/null' | grep -c "^$D/"; }

	pack good block-drop && squash good || bad "mksquashfs made no pack"
	mkdir -p "$D/out"
	$AS "$Z" extract "$D/good.zyper" "$D/out" 2> "$D/err"
	rc=$?
	[ "$rc" = 0 ] && cmp -s "$D/good/zyper.manifest" "$D/out/zyper.manifest" &&
		[ "$(cat "$D/out/icon.png")" = icon ] && [ "$(cat "$D/out/about.txt")" = "About it." ] &&
		[ ! -e "$D/out/news.txt" ] && [ -z "$(ls "$D/out" | grep '\.part$')" ] &&
		ok "extract: the manifest, the icon and the text out whole; what the pack has not is not made" ||
		bad "extract gave $rc: $(cat "$D/err"); $(ls "$D/out" | tr '\n' ' ')"
	[ "$(loops)" = 0 ] && ! grep -q "$D" /proc/self/mountinfo && [ ! -e /tmp/app ] &&
		ok "and nothing of it left: no loop device on the pack, no mount, no /tmp/app" ||
		bad "extract left a loop device, a mount or /tmp/app behind"

	pack big block-drop && head -c $((300 * 1024)) /dev/zero > "$D/big/icon.png" &&
		ln -s /etc/hostname "$D/big/about.txt.link" && rm "$D/big/about.txt" &&
		ln -s /etc/hostname "$D/big/about.txt" && squash big
	echo old > "$D/out/news.txt"
	$AS "$Z" extract "$D/big.zyper" "$D/out" 2> "$D/err"
	rc=$?
	[ "$rc" = 125 ] && [ ! -e "$D/out/icon.png" ] && [ ! -e "$D/out/about.txt" ] && [ ! -e "$D/out/news.txt" ] &&
		cmp -s "$D/big/zyper.manifest" "$D/out/zyper.manifest" &&
		ok "extract: an icon over its size and a text that is a link left out and said (125), an older pack's files gone" ||
		bad "extract of a pack with a big icon and a link gave $rc: $(cat "$D/err"); $(ls "$D/out" | tr '\n' ' ')"

	pack broken block-drop && echo "id two" >> "$D/broken/zyper.manifest" && squash broken
	rm -rf "$D/out" && mkdir "$D/out"
	$AS "$Z" extract "$D/broken.zyper" "$D/out" 2> "$D/err"
	rc=$?
	[ "$rc" = 125 ] && [ -z "$(ls -A "$D/out")" ] && grep -q 'zyper.manifest line' "$D/err" &&
		ok "extract: a manifest that breaks a rule gives nothing, with its line and its reason" ||
		bad "extract of a pack with a broken manifest gave $rc: $(cat "$D/err")"
	head -c 8192 /dev/urandom > "$D/noise.zyper"
	$AS "$Z" extract "$D/noise.zyper" "$D/out" 2> "$D/err"
	rc=$?
	[ "$rc" = 125 ] && [ -z "$(ls -A "$D/out")" ] && [ "$(loops)" = 0 ] &&
		ok "extract: a file that is no pack is refused, its loop device let go" ||
		bad "extract of a file that is no pack gave $rc: $(cat "$D/err")"

	# start: the card, an app in it, what the player allowed
	A=$D/card/Apps/block-drop
	mkdir -p "$A" && cp "$D/good.zyper" "$A/app.zyper" && printf 'internet\nfolder\nlights\n' > "$A/allowed"
	$AS sh -c 'echo $$ > "$1/pid.out"; exec "$2" start "$1/card/Apps" block-drop "$1/card" --computer' zyapp-check "$D" "$Z" \
		2> "$D/err"
	rc=$?
	said() { grep -qx "$1" "$A/data/ran" 2> /dev/null; }
	[ "$rc" = 0 ] && said "ZY_ALLOWED=internet folder" && [ -d "$D/card/Books" ] && [ -d "$A/cache" ] &&
		said "ZY_CACHE_DIR=/cache" && said "media=Books" && said "ZY_PICKER=unset" && said "ZY_PICKED=unset" &&
		said "ZY_THEME=unset" &&
		ok "start: the program ran in the box, its folder, its cache and its card folder made, ZY_ALLOWED what it asks for and has" ||
		bad "start gave $rc: $(cat "$D/err"); ran: $(cat "$A/data/ran" 2> /dev/null)"
	pid=$(cat "$D/pid.out" 2> /dev/null)
	[ "$(loops)" = 0 ] && ! grep -q "$D" /proc/self/mountinfo && [ ! -e /tmp/app ] &&
		[ -z "$(ls -d /tmp/.zyrun.* 2> /dev/null)" ] &&
		ok "and nothing of it left: no loop device on the pack, no mount, nothing in /tmp" ||
		bad "start left a loop device, a mount or a folder in /tmp behind (its pid ${pid:-?})"
	rm -f "$A/allowed" "$A/data/ran"
	$AS "$Z" start "$D/card/Apps" block-drop "$D/card" --computer 2> "$D/err"
	rc=$?
	[ "$rc" = 0 ] && said "ZY_ALLOWED=" && said "media=" &&
		ok "start with no allowed file: it runs with its own folder alone" ||
		bad "start with no allowed file gave $rc: $(cat "$D/err"); ran: $(cat "$A/data/ran" 2> /dev/null)"

	# The launcher's file: each line inside its rule, and no other
	printf '%s\n' 'ZY_FACTS /usr/share/zyperos/sdk/facts/r36s.txt' 'ZY_THEME dark' 'ZY_TONE deepblue' \
		'ZY_ACCENT teal' 'ZY_LANG pt-BR' 'ZY_SOUNDS /mnt/SDCARD/ZyperOS/res/sounds/wood' 'ZY_SOUND_LEVEL 80' \
		'ZY_CLOCK 12' 'TZ America/Sao_Paulo' 'ZY_RUMBLE_LEVEL 350' 'ZY_BATTERY_ICON bars' 'LD_PRELOAD /data/evil.so' \
		'ZY_ALLOWED internet rumble' 'card2 1A2B-3C4D' > "$D/env"
	rm -f "$A/data/ran"
	$AS "$Z" start "$D/card/Apps" block-drop "$D/card" --computer --env "$D/env" --picker 2> "$D/err"
	rc=$?
	[ "$rc" = 0 ] && said "ZY_FACTS=/usr/share/zyperos/sdk/facts/r36s.txt" && said "ZY_THEME=dark" &&
		said "ZY_TONE=deepblue" && said "ZY_ACCENT=teal" && said "ZY_LANG=pt-BR" && said "ZY_SOUND_LEVEL=80" &&
		said "ZY_CLOCK=12" && said "TZ=America/Sao_Paulo" && said "ZY_BATTERY_ICON=bars" && said "ZY_PICKER=1" &&
		ok "start with the launcher's file: the theme, the language, the clock and the rest in its environment; --picker says the system has one" ||
		bad "start with the launcher's file gave $rc: $(cat "$D/err"); ran: $(cat "$A/data/ran" 2> /dev/null)"
	said "ZY_SOUNDS=unset" && said "ZY_RUMBLE_LEVEL=unset" && said "LD_PRELOAD=unset" && said "ZY_ALLOWED=" &&
		said "card2=unset" && grep -q '4 of its lines passed over' "$D/err" &&
		ok "a voice's folder on the card, a level over 100, LD_PRELOAD and ZY_ALLOWED in it: passed over, said, and the rest still taken" ||
		bad "a line outside its rule reached the program: $(cat "$A/data/ran" 2> /dev/null); $(cat "$D/err")"
	rm -f "$A/data/ran"
	$AS "$Z" start "$D/card/Apps" block-drop "$D/card" --computer --env "$D/none" 2> "$D/err"
	rc=$?
	[ "$rc" = 0 ] && said "ZY_THEME=unset" && grep -q 'the library.s own defaults' "$D/err" &&
		ok "a file that is not there: the app starts, with the library's own defaults, and the log says so" ||
		bad "start with a file that is not there gave $rc: $(cat "$D/err")"

	# The folders the player picked: those that are folders of the card's
	# own now
	# The folders file is a file of the card's, which anybody can write by
	# hand: the system's own, what it runs programs from, a path into one
	# and a link are each on the card here, and each is named in it
	mkdir -p "$D/card/my comics" "$D/card/Roms/Ports/doom" "$D/card/ZyperOS.next" "$D/card/ZyperOS.bad" \
		"$D/card/Emulators" "$D/card/bios" "$D/card/.userdata" "$D/elsewhere" &&
		ln -s "$D/elsewhere" "$D/card/linked" && ln -s "$D/card/Roms/Ports" "$D/card/shortcut"
	printf '%s\n' 'Roms/Ports' 'Roms/Ports/doom' 'ZyperOS.next' 'ZyperOS.bad' 'Emulators' 'bios' '.userdata' \
		'shortcut' 'my comics' 'Gone' 'linked' 'Roms' > "$A/folders"
	printf 'folder\n' > "$A/allowed"
	rm -f "$A/data/ran"
	$AS "$Z" start "$D/card/Apps" block-drop "$D/card" --computer 2> "$D/err"
	rc=$?
	[ "$rc" = 0 ] && said "media=Books|my comics" && said "ZY_ALLOWED=folder" && said "ZY_PICKED=my comics" &&
		grep -q '"Gone" is no folder' "$D/err" && grep -q '"linked" is no folder' "$D/err" &&
		grep -q '"shortcut" is no folder' "$D/err" &&
		ok "the folders the player picked: one that is there in /media beside its own; one that is gone and a link left out" ||
		bad "start with picked folders gave $rc: $(cat "$D/err"); ran: $(cat "$A/data/ran" 2> /dev/null)"
	said "media=Books|my comics" && ! grep -q 'Roms\|ZyperOS\|Emulators\|bios\|userdata\|shortcut\|doom' "$A/data/ran" &&
		ok "and a folders file written by hand binds nothing of the system's: not Roms, its ports or a folder in them, a staged or set-aside ZyperOS, Emulators, Bios in another case, a dot folder, or a link to the ports" ||
		bad "a folders file written by hand reached the box: $(cat "$A/data/ran" 2> /dev/null)"
	rm -f "$A/folders" "$D/card/shortcut" "$D/card/linked"
	rm -rf "$D/card/Roms" "$D/card/ZyperOS.next" "$D/card/ZyperOS.bad" "$D/card/Emulators" "$D/card/bios" "$D/card/.userdata"

	# The whole card and the second card, in a pack whose program says what
	# it meets (tools/zyrun-probe.c). cardslot's state file, written as
	# cardslot writes it: whole, beside, and renamed in.
	F=$D/card/Apps/files
	S2=$D/second
	img=$D/second.img
	ST=$D/cardslot
	mkdir -p "$D/files/bin" "$F" "$S2" "$ST" "$D/card/Music" "$D/card/ZyperOS" "$D/card/.userdata/shared/.zyperos" "$D/card/.zyperos-twins" \
		"$D/card/Emulators/Flycast/config" "$D/card/Bios/PICO-8" "$D/card/roms/GBA" "$D/card/roms/PORTS" \
		"$D/card/Developer" "$D/card/zyperos.NEXT" "$D/card/a
b"
	echo "#!/bin/sh" > "$D/card/ZyperOS/launch.sh"; echo secret > "$D/card/.userdata/secret"
	echo "another app's save" > "$D/card/.zyperos-twins/.1.zyperos-kept"
	mkdir -p "$D/card/Apps/other/data" && echo save > "$D/card/Apps/other/data/save"
	# Report a Bug's logs, as a version before 1.1.3 left them at the top, and
	# a pack in ZyperOS/logs already, whose name is taken
	mkdir "$D/card/ZyperOS/logs" && echo "older logs" > "$D/card/zyperos-logs.tar.gz" &&
		echo "newer logs" > "$D/card/ZyperOS/logs/zyperos-logs.tar.gz"
	echo "#!/bin/sh" > "$D/card/Emulators/Flycast/Flycast.sh"; echo program > "$D/card/Bios/PICO-8/pico8_64"
	echo "[config]" > "$D/card/Emulators/Flycast/config/emu.cfg"
	echo "#!/bin/sh" > "$D/card/roms/PORTS/port.sh"; echo read > "$D/card/readme.txt"; ln -s /etc "$D/card/etc-link"
	# A system whose games are programs, and the player's Saves with no
	# folder of OpenBOR's in it yet: the keeper makes that folder itself,
	# so that it is never an app's to make and fill
	mkdir -p "$D/card/roms/J2ME" "$D/card/Saves" && echo "a jar" > "$D/card/roms/J2ME/game.jar"
	cp "$W/zyapp-probe" "$D/card/Music/run"
	# Two links the player already had among the files, which no app could
	# have made (the filter refuses a link): into the system's own folder,
	# and to a process's environment. The system's doer follows neither.
	mkdir "$D/card/Music/links" && ln -s ../../ZyperOS "$D/card/Music/links/sys" &&
		ln -s /proc/self/environ "$D/card/Music/links/env.bin"
	manifest files | sed -e 's/^folder Books$/folder Tunes/' -e 's/^asks internet .*/asks card Your files/' \
		> "$D/files/zyper.manifest"
	cp "$W/zyapp-probe" "$D/files/bin/prog"
	squash files && cp "$D/files.zyper" "$F/app.zyper" || bad "mksquashfs made no pack for the card's app"
	state() {
		if [ "$1" = mounted ]; then
			printf '%s\n' 'seq 2' 'state mounted' 'slot TF2' 'serial 1A2B-3C4D' "mount $S2" > "$ST/state.new"
		else
			printf '%s\n' 'seq 3' "state $1" 'slot TF2' > "$ST/state.new"
		fi
		mv "$ST/state.new" "$ST/state"
	}
	loopdev() { $AS losetup -j "$img" 2> /dev/null | sed 's/:.*//'; }
	second_on() {
		if [ -n "$looped" ]; then
			$AS mount -o loop "$img" "$S2"
		else
			# RAM keeps nothing of a card that left: its game again
			$AS mount -t tmpfs second "$S2" && $AS mkdir "$S2/games" &&
				$AS sh -c 'echo link > "$1/games/zelda.gb"' zyapp-check "$S2"
		fi
	}
	looped=
	if command -v mke2fs > /dev/null 2>&1 &&
	   dd if=/dev/zero of="$img" bs=1024 count=4096 2> /dev/null && mke2fs -q -F "$img" 2> /dev/null &&
	   $AS mount -o loop "$img" "$S2" 2> /dev/null; then
		looped=1
	else
		$AS mount -t tmpfs second "$S2"
	fi
	$AS mkdir -p "$S2/games" "$S2/Roms/ports" "$S2/.hidden" "$S2/ZyperOS"
	$AS sh -c 'echo link > "$1/games/zelda.gb"; echo "#!/bin/sh" > "$1/Roms/ports/p.sh"; echo x > "$1/ZyperOS/launch.sh"' \
		zyapp-check "$S2"
	state mounted
	echo outside > "$D/outside"
	stages() { ls -d /run/zyperos/cards.* 2> /dev/null | tr '\n' ' '; }
	# The keeper's own stage, cards.<its app's process>, and nothing else: its
	# folder aside (cards.<process>.aside, tools/zyapp.c) is there for a moment
	# beside it, and is no app's process
	stage() {
		for s in /run/zyperos/cards.*; do
			case ${s##*/cards.} in
			'' | *[!0-9]*) ;;
			*) printf '%s' "$s"; return 0 ;;
			esac
		done
		return 1
	}

	# Without the card permission: no card, no second card, no keeper left.
	# And with the motor's: the pipe launch.sh makes for a run, its reader
	# here as portkeys is on a handheld (the probe's own --pipe)
	printf 'folder\nrumble\n' > "$F/allowed"
	mkdir "$D/rumble" && mkfifo "$D/rumble/ask"
	rm -f "$D/pipe.ready" "$D/rumble.got"
	"$W/zyapp-probe" --pipe "$D" &
	reader=$!
	i=0
	while [ $i -lt 50 ] && [ ! -e "$D/pipe.ready" ] && kill -0 "$reader" 2> /dev/null; do sleep 0.1; i=$((i + 1)); done
	ZYRUN_PROBE_OUTSIDE=$D/outside ZYRUN_PROBE_NET=nonet ZYRUN_PROBE_FOLDER=Tunes ZYRUN_PROBE_MORE=cache,rumble \
		$AS "$Z" start "$D/card/Apps" files "$D/card" --computer --env "$D/env" --card2 "$ST/state" --rumble "$D/rumble" \
		> "$D/probe.out" 2> "$D/err"
	rc=$?
	wait "$reader"
	[ "$rc" = 0 ] && ok "an app that asks for the card and has not been allowed it: no card and no second card in its box" ||
		bad "the card's app without its permission ended with $rc: $(grep -v '^  ok' "$D/probe.out"); $(cat "$D/err")"
	[ "$rc" = 0 ] && grep -q "ZY_RUMBLE names it too, for an app that was allowed the motor" "$D/probe.out" &&
		grep -q "its starter's word for the motor is beside the pipe" "$D/probe.out" &&
		[ "$(cat "$D/rumble/motor" 2> /dev/null)" = motor ] &&
		[ "$(cat "$D/rumble.got" 2> /dev/null)" = 5a64fa005a000000 ] &&
		ok "and with the motor asked for and allowed (--rumble): its pipe in the box, only written, and its wishes read here" ||
		bad "the motor's pipe through zyapp: \"$(cat "$D/rumble.got" 2> /dev/null)\"; $(grep -v '^  ok' "$D/probe.out")"
	i=0
	while [ $i -lt 30 ] && [ -n "$(stages)" ]; do sleep 0.1; i=$((i + 1)); done
	[ -z "$(stages)" ] && ! grep -q '/run/zyperos/cards' /proc/self/mountinfo &&
		ok "and no keeper's stage is there for it, during or after" ||
		bad "a keeper's stage is left: $(stages)"
	[ "$(cat "$D/card/zyperos-logs.tar.gz" 2> /dev/null)" = "older logs" ] &&
		ok "and the saved logs at the card's top are where they were: nothing is moved for an app with no card" ||
		bad "the saved logs were moved for an app that has no card"

	# With it: the card in its layers, and the second card as it goes and
	# comes back
	printf 'folder\ncard\n' > "$F/allowed"
	rm -f "$F/data/card2-in" "$F/data/card2-out"
	# The pipe's folder is the one the app before had, which was allowed the
	# motor: its word is still there, and this app was not allowed the motor
	[ "$(cat "$D/rumble/motor" 2> /dev/null)" = motor ] || bad "the motor's word of the start before is not there to be removed"
	rm -f "$D/pipe.ready" "$D/rumble.got"
	# as root where the script is not: the first start made the pipe another
	# user's, with the one bit that lets it be written
	$AS "$W/zyapp-probe" --pipe "$D" &
	reader2=$!
	i=0
	while [ $i -lt 50 ] && [ ! -e "$D/pipe.ready" ] && kill -0 "$reader2" 2> /dev/null; do sleep 0.1; i=$((i + 1)); done
	ZYRUN_PROBE_OUTSIDE=$D/outside ZYRUN_PROBE_NET=nonet ZYRUN_PROBE_FOLDER=Tunes ZYRUN_PROBE_MORE=cache,card,ask,card2,pipe \
		$AS "$Z" start "$D/card/Apps" files "$D/card" --computer --env "$D/env" --card2 "$ST/state" --rumble "$D/rumble" \
		> "$D/probe.out" 2> "$D/err" &
	box=$!
	i=0
	while [ $i -lt 100 ] && [ ! -e "$F/data/card2-in" ] && kill -0 "$box" 2> /dev/null; do sleep 0.1; i=$((i + 1)); done
	staged=$(stage)
	hid=$($AS sh -c 'ls -A "$1"2/ZyperOS "$1"2/.hidden 2> /dev/null; touch "$1"2/Roms/ports/x.sh 2>&1; touch "$1"2/new 2>&1' zyapp-check "$staged/")
	[ -n "$staged" ] && case $hid in *"Read-only"*"Read-only"*) true ;; *) false ;; esac &&
		! printf '%s' "$hid" | grep -q 'launch.sh' &&
		ok "the second card is on the keeper's stage in its layers: its ZyperOS and its dot folder empty, its ports and its top read only" ||
		bad "the second card on the stage ($staged): $hid"
	# The card leaves the slot: cardslot says so and unmounts it
	state absent
	$AS umount "$S2"
	i=0
	while [ $i -lt 100 ] && [ ! -e "$F/data/card2-out" ] && kill -0 "$box" 2> /dev/null; do sleep 0.1; i=$((i + 1)); done
	if [ -n "$looped" ]; then
		kill -0 "$box" 2> /dev/null && [ -z "$(loopdev)" ] &&
			ok "cardslot's file says the card left: taken off the stage, its filesystem let go of while the app still runs (its loop device is free)" ||
			bad "the second card is still held after cardslot said it left: $(loopdev)"
	else
		echo "  (no mke2fs or no loop device here: the card was a tmpfs, and its being let go of was not looked at)"
	fi
	second_on && state mounted
	wait "$box"
	rc=$?
	wait "$reader2"
	[ ! -e "$D/rumble/motor" ] && grep -q 'no word for the motor is beside the pipe, none left from an app before' "$D/probe.out" &&
		[ "$(cat "$D/rumble.got" 2> /dev/null)" = 5b000000 ] &&
		ok "an app that was not allowed the motor, started in the folder of one that was: zyapp took the word away before it ran, it has the pipe and no motor, and \"the pause is taken\" came out here" ||
		bad "the pipe of an app with no motor after one with it: $(ls "$D/rumble" 2>&1 | tr '\n' ' '), got \"$(cat "$D/rumble.got" 2> /dev/null)\""
	grep -v '^  ok' "$D/probe.out"
	[ "$rc" = 0 ] && grep -q 'put back on its stage outside, it is there again' "$D/probe.out" &&
		grep -q 'the card is at /media/Card' "$D/probe.out" &&
		grep -q 'there is no ZY_RUMBLE: this app was not allowed the motor' "$D/probe.out" &&
		ok "with the card: the whole card in its layers on the keeper's stage, and the second card there, gone when cardslot said so, and back" ||
		bad "the card's app ended with $rc: $(cat "$D/err")"
	[ "$rc" = 0 ] && grep -q 'a folder asked for at the card.s top: done' "$D/probe.out" &&
		grep -q 'a BIOS file removed, and then nothing there by that name' "$D/probe.out" &&
		grep -q '1024 bytes that are no request: dropped' "$D/probe.out" &&
		grep -q 'zyapp: the cards: request .*: done' "$D/err" && grep -q "zyapp: the cards: request .*: the name is ZyperOS's" "$D/err" &&
		ok "what it asked its keeper for: a folder made, renamed and removed at the card's top, each written in the box at once; the system's names, a link, a taken name and a FAT short name refused; a BIOS file put, replaced and removed, your PICO-8 and the system's hidden files never; each said in the log by its number" ||
		bad "the card's app and its keeper: $(grep -v '^  ok' "$D/probe.out" | head -8); $(grep 'the cards' "$D/err" | head -8)"
	[ ! -e "$D/card/ZyperOS.next" ] && [ ! -e "$D/card/Developer/authorized_keys" ] && [ ! -e "$D/card/Fresh" ] &&
		[ ! -e "$D/card/Renamed" ] && [ ! -e "$D/card/Bios/scph5501.bin" ] && [ ! -e "$D/card/Bios/bios7.bin" ] &&
		[ ! -e "$D/card/Bios/.zyperos-bios.zyperos-new" ] && [ "$(cat "$D/card/Bios/PICO-8/pico8_64")" = program ] &&
		[ "$(cat "$D/card/ZyperOS/launch.sh")" = "#!/bin/sh" ] &&
		ok "and on the card itself: no ZyperOS.next, no key in Developer, your PICO-8 and launch.sh as they were, nothing of a copy left" ||
		bad "the card after what the app asked for: $(ls -A "$D/card" "$D/card/Bios" | tr '\n' ' ')"
	[ ! -e "$D/card/zyperos-logs.tar.gz" ] && [ "$(cat "$D/card/ZyperOS/logs/zyperos-logs-2.tar.gz" 2> /dev/null)" = "older logs" ] &&
		[ "$(cat "$D/card/ZyperOS/logs/zyperos-logs.tar.gz")" = "newer logs" ] &&
		grep -q "zyapp: the cards: the saved logs at the card's top are now in ZyperOS/logs" "$D/err" &&
		ok "the saved logs at the card's top went into ZyperOS/logs before the app had the card, beside the ones there" ||
		bad "the saved logs: $(ls "$D/card" "$D/card/ZyperOS/logs" 2>&1 | tr '\n' ' '); $(grep 'saved logs' "$D/err")"
	[ "$($AS cat "$D/card/roms/GBA/x.gba" 2> /dev/null)" = "a game" ] && [ ! -e "$D/card/roms/PORTS/x.sh" ] &&
		ok "the game it wrote is on the card, and nothing in the ports" ||
		bad "what the card's app wrote is not on the card as it should be"
	[ "$($AS ls -A "$D/card/roms/J2ME" | tr '\n' ' ')" = "game.jar " ] && [ "$(cat "$D/card/roms/J2ME/game.jar")" = "a jar" ] &&
		[ -d "$D/card/Saves/openbor" ] && [ -z "$($AS ls -A "$D/card/Saves/openbor")" ] &&
		ok "the Java games are as they were, and Saves has the folder OpenBOR reads beside its saves, made by the keeper and empty: never an app's to make" ||
		bad "the folders of programs after the card's app: $($AS ls -A "$D/card/roms/J2ME" "$D/card/Saves" 2>&1 | tr '\n' ' ')"
	i=0
	while [ $i -lt 30 ] && [ -n "$(stages)" ]; do sleep 0.1; i=$((i + 1)); done
	[ -z "$(stages)" ] && ! grep -q '/run/zyperos/cards' /proc/self/mountinfo &&
		[ "$(grep -c " $S2 " /proc/self/mountinfo)" = 1 ] &&
		ok "the app ended: no keeper's stage and no mount of it left, the second card mounted once, as cardslot has it" ||
		bad "after the app: stages \"$(stages)\", mounts: $(grep -c "$D" /proc/self/mountinfo)"
	# The keeper and the app's end. The keeper is a child of the app's own
	# process and the kernel tells it when that process has ended
	# (PR_SET_PDEATHSIG): however it ended, at once, with nobody to tell it
	# and no file of the app's to stand for it. The app here has the card
	# and ends as each row says (the probe's own ends=KIND).
	after() { # after PID N: the Nth word of PID's stat line after its name (1 its state, 2 its parent, 4 its session)
		read -r line < "/proc/$1/stat" 2> /dev/null || return 1
		line=${line##*) }
		# shellcheck disable=SC2086 # the line's words
		set -- $2 $line
		shift "$1"
		echo "$1"
	}
	keeper_of() { # the child of process $1 that is zyapp still: the app is the pack's program by now
		for p in /proc/[0-9]*; do
			read -r line < "$p/stat" 2> /dev/null || continue
			case $line in *"(zyapp) "*) ;; *) continue ;; esac
			[ "$(after "${p#/proc/}" 2)" = "$1" ] && echo "${p#/proc/}" && return
		done
	}
	ends_run() { # ends_run KIND [MORE]: the card's app, started; its process in $app
		$AS rm -f "$F/data/ends-ready" "$F/data/ends-child" "$F/data/ends-closed" "$F/data/ends-main" "$F/data/keeper.pid" "$F/data/ends-go"
		ZYRUN_PROBE_OUTSIDE=$D/outside ZYRUN_PROBE_NET=nonet ZYRUN_PROBE_FOLDER=Tunes ZYRUN_PROBE_MORE=cache,card,ends=$1${2:+,$2} \
			$AS "$Z" start "$D/card/Apps" files "$D/card" --computer --env "$D/env" --card2 "$ST/state" \
			> "$D/probe.out" 2> "$D/err" &
		box=$!
		i=0
		while [ $i -lt 100 ] && [ -z "$(stage)" ] && kill -0 "$box" 2> /dev/null; do sleep 0.1; i=$((i + 1)); done
		app=$(stage)
		app=${app##*.}
		# No stage is a row's failure below; what was there says why
		[ -n "$app" ] || echo "       ends=$1: no keeper's stage after $i tenths of a second; the start is $(kill -0 "$box" 2> /dev/null && echo running || echo gone); /run/zyperos has \"$(ls -A /run/zyperos 2> /dev/null | tr '\n' ' ')\"; zyapp said: $(head -c 600 "$D/err" 2> /dev/null | tr '\n' ';')"
	}
	there() { # there FILE: the app's own file, waited for while the app runs
		i=0
		while [ $i -lt 100 ] && [ ! -e "$F/data/$1" ] && kill -0 "$box" 2> /dev/null; do sleep 0.1; i=$((i + 1)); done
		[ -e "$F/data/$1" ]
	}
	# After a keeper's end: no stage and no mount of it, and nothing of it
	# holds the second card: taken out of its slot here, the card's loop
	# device is free at once. Then the card is put back.
	let_go() {
		i=0
		while [ $i -lt 30 ] && [ -n "$(stages)" ]; do sleep 0.1; i=$((i + 1)); done
		[ -z "$(stages)" ] && ! grep -q '/run/zyperos/cards' /proc/self/mountinfo || return 1
		[ -n "$looped" ] || return 0
		$AS umount "$S2" || return 1
		held=$(loopdev)
		second_on
		[ -z "$held" ]
	}
	pack_free() { # the pack's own loop device, which goes with the app's last process
		i=0
		while [ $i -lt 30 ] && [ -n "$($AS losetup -j "$F/app.zyper" 2> /dev/null)" ]; do sleep 0.1; i=$((i + 1)); done
		[ -z "$($AS losetup -j "$F/app.zyper" 2> /dev/null)" ]
	}

	ends_run sleep keeperpid
	keeper=$(keeper_of "$app")
	[ -n "$keeper" ] && $AS sh -c 'echo "$1" > "$2"' zyapp-check "$keeper" "$F/data/keeper.pid"
	there ends-ready
	[ -n "$keeper" ] && [ "$(after "$keeper" 2)" = "$app" ] && [ "$(after "$keeper" 4)" = "$keeper" ] &&
		[ "$(after "$app" 4)" != "$keeper" ] &&
		ok "the keeper is a child of the app's own process, in a session of its own" ||
		bad "the keeper of app ${app:-none}: \"${keeper:-none}\", its parent \"$(after "${keeper:-0}" 2)\", its session \"$(after "${keeper:-0}" 4)\""
	grep -q 'a wait for its children says nothing while that one lives' "$D/probe.out" &&
		grep -q '  ok   a signal to its keeper is refused' "$D/probe.out" &&
		grep -q '  ok   and the keeper lives on after them' "$D/probe.out" && ! grep -q FAIL "$D/probe.out" &&
		ok "in the box: a wait for its children says nothing of a keeper that lives, and a signal to the keeper is refused" ||
		bad "what the app can do to its keeper: $(grep -v '^  ok' "$D/probe.out" | tr '\n' ' ')"
	$AS kill -TERM "$app"
	wait "$box"
	let_go && [ ! -e "/proc/$keeper" ] && pack_free &&
		ok "the app ended by a signal (TERM): its keeper ended with it, no stage and no mount left, the second card and the pack's loop device let go of" ||
		bad "after a TERM of the app: stages \"$(stages)\", the keeper $([ -e "/proc/$keeper" ] && echo there || echo gone), the second card's device \"${held:-}\""

	ends_run sleep
	there ends-ready
	keeper=$(keeper_of "$app")
	$AS kill -KILL "$app"
	wait "$box"
	let_go && [ -n "$keeper" ] && [ ! -e "/proc/$keeper" ] && pack_free &&
		ok "the app killed (KILL), with no moment of its own to end in: the same" ||
		bad "after a KILL of the app: stages \"$(stages)\", the keeper \"${keeper:-none}\" $([ -e "/proc/$keeper" ] && echo there || echo gone), the second card's device \"${held:-}\""

	ends_run child
	there ends-ready
	keeper=$(keeper_of "$app")
	$AS sh -c ': > "$1"' zyapp-check "$F/data/ends-go"
	wait "$box"
	child=$(cat "$F/data/ends-child" 2> /dev/null)
	let_go && [ -n "$child" ] && [ -e "/proc/$child" ] && [ -n "$keeper" ] && [ ! -e "/proc/$keeper" ] &&
		ok "the app's process ended while a child of it lives on: seen at once, the stage gone with that child still running" ||
		bad "an app that ended with a child left: stages \"$(stages)\", its child \"${child:-none}\" $([ -e "/proc/${child:-0}" ] && echo there || echo gone), the keeper $([ -e "/proc/${keeper:-0}" ] && echo there || echo gone)"
	[ -n "$child" ] && $AS kill -KILL "$child"
	pack_free && ok "and once that child has ended too, the pack's loop device is free" ||
		bad "the pack's loop device is held after the app's last process: $($AS losetup -j "$F/app.zyper" 2>&1)"

	# "These files moved" at the keeper's own program (src/movedkeep.h): the
	# app really moves files and says each move through the stage's pipe,
	# and the list on the card (src/movedlist.h) is read here by its lines'
	# kinds: i a run's head, f a file's pair, e its end with the count of
	# its pairs, n "not whole". The launcher says nothing of a list that is
	# not whole, so each row asks: is the list whole exactly where every
	# move that was said is in it?
	L=$D/card/.userdata/shared/.zyperos/moved-by-apps
	kinds() { $AS cut -c10 "$L" 2> /dev/null | tr -d '\n'; }
	pairs() { $AS cut -c10 "$L" 2> /dev/null | grep -c '^[fd]$'; }
	counted() { $AS tail -n 1 "$L" 2> /dev/null | cut -f3; }
	whole() { # one run: its head first, its end last with the count of its pairs, and no "not whole"
		k=$(kinds)
		[ "${k%"${k#?}"}" = i ] && [ "${k#"${k%?}"}" = e ] && [ "$(counted)" = "$(pairs)" ] && case $k in *n*) false ;; *) true ;; esac
	}
	moves_run() { # moves_run HOW: the card's app that says its moves (the probe's ends=movesHOW), started
		$AS rm -f "$L" "$F/data/ends-ready" "$F/data/ends-go" "$F/data/moves-said"
		$AS rm -rf "$D/card/Music/Moves"
		# A card's top is not an app's to write: its Music is there before the start
		$AS mkdir -p "$D/card/Music" && $AS chmod 777 "$D/card/Music"
		ZYRUN_PROBE_OUTSIDE=$D/outside ZYRUN_PROBE_NET=nonet ZYRUN_PROBE_FOLDER=Tunes ZYRUN_PROBE_MORE=cache,card,ends=moves$1 \
			$AS "$Z" start "$D/card/Apps" files "$D/card" --computer --env "$D/env" --card2 "$ST/state" \
			> "$D/probe.out" 2> "$D/err" &
		box=$!
	}
	moved() { $AS sh -c 'ls "$1" 2> /dev/null | grep -c "^b"' zyapp-check "$D/card/Music/Moves"; }

	# 1. Forty moves, and the app's end right after the last record: the
	# keeper learns of the end while the records are still in the pipe, and
	# reads the pipe empty before it writes the run's end
	moves_run 40
	wait "$box"
	let_go
	[ "$(cat "$F/data/moves-said" 2> /dev/null)" = "40 40 0" ] && whole && [ "$(pairs)" = 40 ] && [ "$(moved)" = 40 ] &&
		ok "an app that says 40 moves and ends at once: all 40 are in the list, with the run's end after them" ||
		bad "40 moves and the end at once: the app said \"$(cat "$F/data/moves-said" 2> /dev/null)\", the list has \"$(kinds | cut -c1-60)\" with $(pairs) pairs counted as \"$(counted)\"; $(grep -i 'moved\|moves' "$D/err" | head -4)"

	# 2. A person ends the app in the middle of its moves (TERM, as MENU's
	# Quit sends it): the run has its end, every pair in it is a move that
	# was made, and it lacks at the most the one move that was made and not
	# yet said when the signal came
	moves_run cut
	there ends-ready
	app=$(stage)
	app=${app##*.}
	sleep 0.3
	[ -n "$app" ] && $AS kill -TERM "$app"
	wait "$box"
	let_go
	p=$(pairs)
	m=$(moved)
	whole && [ "${p:-0}" -ge 10 ] && [ "${m:-0}" -ge "$p" ] && [ $((m - p)) -le 1 ] &&
		ok "an app ended in the middle of its moves: the run has its end, its $p pairs are moves that were made ($m), none said is missing" ||
		bad "an app ended in the middle of its moves: the list has \"$(kinds | cut -c1-60)\" with ${p:-no} pairs counted as \"$(counted)\", $m files were moved; $(grep -i 'moved\|moves' "$D/err" | head -4)"

	# 3. A keeper that does not get to read (a slow card holds its writes;
	# here it is stopped for four seconds) while the app says more moves
	# than the pipe holds: the app waits two seconds for room, then says
	# only that a move could not be said. The list must not be whole then:
	# it has "not whole", and no run's end that makes its pairs a true go.
	# Where every move did get through, it is whole with all of them.
	moves_run flood
	there ends-ready
	app=$(stage)
	app=${app##*.}
	keeper=$(keeper_of "$app")
	[ -n "$keeper" ] && $AS kill -STOP "$keeper"
	$AS sh -c ': > "$1"' zyapp-check "$F/data/ends-go"
	sleep 4
	[ -n "$keeper" ] && $AS kill -CONT "$keeper"
	wait "$box"
	let_go
	said=$(cat "$F/data/moves-said" 2> /dev/null)
	k=$(kinds)
	case $said in
	*" 1")
		case $k in i*n*) true ;; *) false ;; esac && ! whole && [ -n "$keeper" ] &&
			ok "more moves than the pipe holds while the keeper cannot read: the app said that a move could not be said ($said), and the list says \"not whole\"" ||
			bad "moves that could not be said ($said): the list has \"$(printf '%s' "$k" | cut -c1-40)...$(printf '%s' "$k" | tail -c 8)\" with $(pairs) pairs counted as \"$(counted)\""
		;;
	"3000 3000 0")
		whole && [ "$(pairs)" = 3000 ] && [ -n "$keeper" ] &&
			ok "3000 moves against a keeper stopped for four seconds: the pipe held them all here, and the list is whole with all of them" ||
			bad "3000 moves that were all said: the list has $(pairs) pairs counted as \"$(counted)\", and \"$(printf '%s' "$k" | tail -c 8)\" at its end"
		;;
	*)
		bad "the app that says 3000 moves ended with \"$said\": $(grep -v '^  ok' "$D/probe.out" | head -3)"
		;;
	esac
	$AS rm -rf "$D/card/Music/Moves"
	$AS rm -f "$L"

	# An app's own group of processes (src/zyrun.h, "How many processes").
	# Where this kernel has the pids controller for cgroup v2, every row
	# below must hold; where it has none, zyapp says so at the start, the
	# app runs with no limit, and that is the row. Nothing here mounts
	# cgroup2 where a system's start did; on a kernel with the controller
	# and no such mount (a bare one, with no system of ZyperOS's around it)
	# the check makes the mount the system's start makes, once, and leaves
	# it.
	GM=/sys/fs/cgroup
	GP=$GM/zyperos-apps
	limit=
	if grep -q "^pids	0	[0-9]*	1\$" /proc/cgroups 2> /dev/null && [ -d "$GM" ]; then
		grep -q "^[^ ]* $GM cgroup2 " /proc/mounts ||
			$AS mount -t cgroup2 -o nosuid,nodev,noexec cgroup2 "$GM" 2> /dev/null
		grep -q "^[^ ]* $GM cgroup2 " /proc/mounts && grep -qw pids "$GM/cgroup.controllers" && limit=1
		# A container's own top group is no root group: it holds the
		# container's processes, and the kernel lets no group under such a
		# one take a process once it hands a controller on. A handheld's is
		# the kernel's root; a container shows that one when it is run in
		# the host's cgroup namespace, as tools/linux-run.py --root runs it.
		if [ -n "$limit" ] && [ -e "$GM/cgroup.type" ]; then
			bad "$GM is a container's own group, not the kernel's root group: the rows of an app's process limit cannot run here (docker run --cgroupns host, as tools/linux-run.py --root does)"
			limit=container
		fi
	fi
	# A handheld's start (--kernel, as launch.sh's always is): the level its
	# apps need of the kernel is asked of the kernel that runs, whatever
	# launch.sh had kept, and an app with no limit on its processes does not
	# start. handheld VERSION-TEXT LEVEL: the check's app on such a kernel.
	cp "$D/good.zyper" "$A/app.zyper"
	one='#1 zyapps=1 SMP PREEMPT Thu Dec 24 00:00:00 UTC 2026'
	handheld() {
		rm -f "$A/data/ran"
		$AS env ZYPEROS_CHECK_UNAME="$1" "$W/zyapp-said" start "$D/card/Apps" block-drop "$D/card" --kernel "$2" 2> "$D/err"
		rc=$?
	}
	if [ "$limit" = 1 ]; then
		handheld "$one" 1
		[ "$rc" = 0 ] && [ -e "$A/data/ran" ] && grep -q 'processes and threads at the most' "$D/err" &&
			ok "start --kernel 1 on a kernel that states level 1: the app runs, with its limit" ||
			bad "start --kernel 1 on a kernel that states level 1 gave $rc: $(cat "$D/err")"
	elif [ -z "$limit" ]; then
		handheld "$one" 1
		[ "$rc" = 125 ] && [ ! -e "$A/data/ran" ] && grep -q 'an app does not start without one here' "$D/err" &&
			ok "start --kernel 1 on a kernel with no limit for an app's processes: refused (125), nothing of the app ran" ||
			bad "start --kernel 1 on a kernel with no limit gave $rc: $(cat "$D/err")"
	fi
	handheld "#1 SMP PREEMPT Thu Dec 24 00:00:00 UTC 2026" 1
	[ "$rc" = 125 ] && [ ! -e "$A/data/ran" ] && grep -q 'block-drop does not start: its kernel states no level for apps' "$D/err" &&
		ok "on a kernel with no word for apps: refused (125), nothing of the app ran, and the reason is said" ||
		bad "start --kernel 1 on a kernel with no word gave $rc: $(cat "$D/err")"
	handheld "$one" 2
	[ "$rc" = 125 ] && [ ! -e "$A/data/ran" ] && grep -q 'states level 1 for apps, and apps on this handheld need level 2' "$D/err" &&
		ok "on a kernel that states less than is asked: refused" ||
		bad "start --kernel 2 on a kernel that states level 1 gave $rc: $(cat "$D/err")"
	handheld "$one" ""
	[ "$rc" = 125 ] && [ ! -e "$A/data/ran" ] && grep -q 'names no level' "$D/err" &&
		ok "asked with an empty level, as a device.sh with no line gives: refused" ||
		bad "start --kernel '' gave $rc: $(cat "$D/err")"
	rm -f "$A/data/ran"
	$AS "$Z" start "$D/card/Apps" block-drop "$D/card" 2> "$D/err"
	rc=$?
	[ "$rc" = 125 ] && [ ! -e "$A/data/ran" ] && grep -q 'named no level for this kernel' "$D/err" &&
		ok "asked with no word at all, as a launch.sh from before the level would: refused" ||
		bad "start with neither --kernel nor --computer gave $rc: $(cat "$D/err")"
	$AS "$Z" start "$D/card/Apps" block-drop "$D/card" --kernel 1 --computer 2> "$D/err"
	rc=$?
	[ "$rc" = 125 ] && [ ! -e "$A/data/ran" ] && grep -q '^usage' "$D/err" &&
		ok "with both words: refused, the usage" ||
		bad "start --kernel 1 --computer gave $rc: $(cat "$D/err")"
	rm -f "$A/data/ran"
	$AS "$Z" start "$D/card/Apps" block-drop "$D/card" --kernel 1 2> "$D/err"
	rc=$?
	[ "$rc" = 125 ] && [ ! -e "$A/data/ran" ] &&
		ok "and zyapp as the image has it reads this computer's own kernel, which states none: refused" ||
		bad "start --kernel 1 on this computer's own kernel ($(uname -v)) gave $rc: $(cat "$D/err")"
	group_of() { sed -n 's/^0:://p' "/proc/$1/cgroup" 2> /dev/null; }
	mounts_now() { grep -c " cgroup2\{0,1\} " /proc/mounts; }
	# limit_run KIND: the card's app in a session of its own, as launch.sh
	# starts one (setsid), filling its group with threads or processes
	limit_run() {
		$AS rm -f "$F/data/ends-ready" "$F/data/ends-limit"
		ZYRUN_PROBE_OUTSIDE=$D/outside ZYRUN_PROBE_NET=nonet ZYRUN_PROBE_FOLDER=Tunes ZYRUN_PROBE_MORE=cache,card,ends=$1 \
			$AS setsid "$Z" start "$D/card/Apps" files "$D/card" --computer --env "$D/env" --card2 "$ST/state" \
			> "$D/probe.out" 2> "$D/err" &
		box=$!
		i=0
		while [ $i -lt 100 ] && [ -z "$(stage)" ] && kill -0 "$box" 2> /dev/null; do sleep 0.1; i=$((i + 1)); done
		app=$(stage)
		app=${app##*.}
		i=0
		while [ $i -lt 300 ] && [ ! -e "$F/data/ends-ready" ] && kill -0 "$box" 2> /dev/null; do sleep 0.1; i=$((i + 1)); done
		made=$(cat "$F/data/ends-limit" 2> /dev/null)
	}
	# The tasks of the processes in the app's group, counted from /proc:
	# every thread of every process its cgroup.procs lists
	tasks_of() {
		n=0
		for p in $(cat "$GP/app.$1/cgroup.procs" 2> /dev/null); do
			t=$(sed -n 's/^Threads:[[:space:]]*//p' "/proc/$p/status" 2> /dev/null)
			n=$((n + ${t:-0}))
		done
		echo "$n"
	}
	emptied() { # the app's group with no process left, looked at for 3 s
		i=0
		while [ $i -lt 30 ] && ! grep -q '^populated 0$' "$GP/app.$1/cgroup.events" 2> /dev/null; do sleep 0.1; i=$((i + 1)); done
		grep -q '^populated 0$' "$GP/app.$1/cgroup.events" 2> /dev/null
	}
	if [ "$limit" = container ]; then
		:
	elif [ -z "$limit" ]; then
		limit_run threads
		grep -q '^zyapp: no process limit for this app: ' "$D/err" && [ "${made#* }" = none ] && [ ! -d "$GP/app.$app" ] &&
			ok "this kernel has no pids controller for cgroup v2: zyapp says \"no process limit for this app\" with the reason, makes no group, and the app runs (it made ${made% *} threads and was refused none)" ||
			bad "on a kernel with no pids controller: the app's threads \"$made\", zyapp said: $(grep 'process' "$D/err" | head -3)"
		$AS kill -KILL -"$app" 2> /dev/null
		wait "$box" 2> /dev/null
		let_go
		echo "  skipped: the rows of an app's process limit (this kernel has no pids controller for cgroup v2)"
	else
		most=$(sed -n 's/^#define ZYRUN_TASKS_MOST  *\([0-9]*\)$/\1/p' src/zyrun.h)
		own=$(group_of $$)
		before=$(mounts_now)
		$AS "$Z" sweep "before the limit's rows" 2> /dev/null

		limit_run threads
		cur=$(cat "$GP/app.$app/pids.current" 2> /dev/null)
		grep -q "^zyapp: $most processes and threads at the most ($GP/app.$app)\$" "$D/err" &&
			[ "$(cat "$GP/app.$app/pids.max" 2> /dev/null)" = "$most" ] &&
			[ "${made#* }" = EAGAIN ] && [ "${made% *}" -ge $((most - 16)) ] && [ "${made% *}" -lt "$most" ] && [ "$cur" = "$most" ] &&
			ok "an app that makes threads without end: the kernel refuses the next one (EAGAIN) when its group has $most tasks, and the app goes on with those it has" ||
			bad "an app that makes threads without end: it made \"$made\", its group has \"$cur\" of \"$(cat "$GP/app.$app/pids.max" 2> /dev/null)\"; $(grep 'process' "$D/err" | head -3)"
		[ "$(tasks_of "$app")" = "$cur" ] && [ "$(wc -l < "$GP/app.$app/cgroup.procs" | tr -d ' ')" -lt 8 ] &&
			ok "what the kernel counts is tasks, threads too: its count is every thread of the few processes in the group, as /proc has them" ||
			bad "the group's count is $cur, and /proc has $(tasks_of "$app") threads in its $(wc -l < "$GP/app.$app/cgroup.procs" | tr -d ' ') processes"
		n=0
		for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29 30 31 32 33 34 35 36 37 38 39 40 \
			41 42 43 44 45 46 47 48 49 50; do
			sh -c 'exit 0' && n=$((n + 1))
		done
		[ "$n" = 50 ] && ok "with the app at its limit the system has all its room: a shell outside starts 50 processes, one after the other, and each runs" ||
			bad "with an app at its limit, $n of 50 processes started outside"
		keeper=$(keeper_of "$app")
		sleep 30 &
		beside=$!
		[ -n "$keeper" ] && [ "$(group_of "$app")" = "/zyperos-apps/app.$app" ] && [ "$(group_of "$keeper")" = "$own" ] &&
			[ "$(group_of $$)" = "$own" ] && [ "$(group_of "$beside")" = "$own" ] &&
			ok "the app's process is in its group, and nothing else is: its keeper, the shell that started it and a program that shell starts beside it are where they were (\"$own\"; on a handheld the root group, \"/\")" ||
			bad "groups: the app \"$(group_of "$app")\", its keeper ${keeper:-none} \"$(group_of "${keeper:-0}")\", this shell \"$(group_of $$)\" (before: \"$own\"), a program beside it \"$(group_of "$beside")\""
		kill "$beside" 2> /dev/null
		wait "$beside" 2> /dev/null
		[ -z "$(cat "$GP/cgroup.procs")" ] && [ "$(cat "$GP/pids.max" 2> /dev/null)" = max ] &&
			case " $(cat "$GP/cgroup.subtree_control") " in *" pids "*) true ;; *) false ;; esac &&
			[ "$(ls -d "$GP"/app.* | wc -l | tr -d ' ')" = 1 ] &&
			ok "the parent of the apps' groups holds no process, has no limit of its own, hands the pids controller on, and has the one group of this run" ||
			bad "the parent of the apps' groups: processes \"$(cat "$GP/cgroup.procs" | tr '\n' ' ')\", pids.max \"$(cat "$GP/pids.max" 2> /dev/null)\", hands on \"$(cat "$GP/cgroup.subtree_control")\", groups: $(ls -d "$GP"/app.* | tr '\n' ' ')"
		# The end launch.sh gives an app at Quit: TERM to its process group
		$AS kill -TERM -"$app"
		wait "$box" 2> /dev/null
		emptied "$app" && ok "ended as Quit ends it (TERM to its process group): every thread is gone, the group has no process left" ||
			bad "after a TERM to the app's process group its group still has: $(cat "$GP/app.$app/cgroup.procs" 2> /dev/null | tr '\n' ' ')"
		said=$($AS "$Z" sweep "after the app" 2>&1)
		rc=$?
		case $said in *"message queues removed, 1 groups of an app's processes"*) line=1 ;; *) line= ;; esac
		[ "$rc" = 0 ] && [ -n "$line" ] && [ ! -e "$GP/app.$app" ] && [ -d "$GP" ] && [ "$(mounts_now)" = "$before" ] &&
			ok "zyapp sweep after it: the group is gone, said in its line; the parent and the cgroup2 mount are as they were" ||
			bad "zyapp sweep after the app gave $rc, \"$said\"; the group $([ -e "$GP/app.$app" ] && echo there || echo gone), cgroup mounts $(mounts_now) (before: $before)"
		let_go

		limit_run forks
		cur=$(cat "$GP/app.$app/pids.current" 2> /dev/null)
		[ "${made#* }" = EAGAIN ] && [ "${made% *}" -ge $((most - 16)) ] && [ "${made% *}" -lt "$most" ] && [ "$cur" = "$most" ] &&
			[ "$(wc -l < "$GP/app.$app/cgroup.procs" | tr -d ' ')" = "$most" ] &&
			ok "an app that makes processes without end, a fork bomb: the same refusal (EAGAIN) at $most, each of them in the group" ||
			bad "an app that makes processes without end: it made \"$made\", its group has \"$cur\" tasks in $(wc -l < "$GP/app.$app/cgroup.procs" | tr -d ' ') processes"
		n=0
		for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29 30 31 32 33 34 35 36 37 38 39 40 \
			41 42 43 44 45 46 47 48 49 50; do
			sh -c 'exit 0' && n=$((n + 1))
		done
		[ "$n" = 50 ] && ok "and the system starts its 50 processes beside it" || bad "with a fork bomb at its limit, $n of 50 processes started outside"
		# The kernel's own kill of a group, where it has one (Linux 5.14):
		# what launch.sh writes beside its signals. Without it, the kill
		# launch.sh sends the process group, which no process of an app
		# can leave.
		if [ -f "$GP/app.$app/cgroup.kill" ]; then
			$AS sh -c 'echo 1 > "$1"' zyapp-check "$GP/app.$app/cgroup.kill"
			wait "$box" 2> /dev/null
			emptied "$app" && ok "ended by the kernel's kill of the group (cgroup.kill), which launch.sh writes where there is one: every process of it is gone" ||
				bad "after cgroup.kill the group still has: $(cat "$GP/app.$app/cgroup.procs" 2> /dev/null | head -5 | tr '\n' ' ')"
		else
			$AS kill -KILL -"$app"
			wait "$box" 2> /dev/null
			emptied "$app" && ok "this kernel has no kill of a group (cgroup.kill, Linux 5.14); ended by the kill launch.sh sends its process group: every process of it is gone" ||
				bad "after a KILL to the app's process group its group still has: $(cat "$GP/app.$app/cgroup.procs" 2> /dev/null | head -5 | tr '\n' ' ')"
		fi
		$AS "$Z" sweep "after the fork bomb" 2> /dev/null
		[ ! -e "$GP/app.$app" ] && [ -z "$(ls -d "$GP"/app.* 2> /dev/null)" ] && [ "$(mounts_now)" = "$before" ] &&
			ok "zyapp sweep after it: no group of an app is left, and the cgroup2 mount is as it was" ||
			bad "after the fork bomb's end and a sweep: $(ls -d "$GP"/app.* 2> /dev/null | tr '\n' ' '), cgroup mounts $(mounts_now) (before: $before)"
		let_go

		# A run cut short (the system's own end in the middle of an app)
		# leaves a group with its processes: the sweep before the next
		# start ends them where the kernel has the group's kill, and says
		# that the group stays where it has not
		limit_run forks
		said=$($AS "$Z" sweep "before a start" 2>&1)
		rc=$?
		if [ -f "$GP/app.$app/cgroup.kill" ] || [ ! -e "$GP/app.$app" ]; then
			wait "$box" 2> /dev/null
			[ "$rc" = 0 ] && [ ! -e "$GP/app.$app" ] &&
				ok "a group left with its processes by a run cut short: the sweep before the next start ends them by the kernel's kill of the group and removes it" ||
				bad "a sweep with a group still full gave $rc, \"$said\"; the group $([ -e "$GP/app.$app" ] && echo there || echo gone)"
		else
			case $said in *"the group $GP/app.$app still has processes; it stays"*) line=1 ;; *) line= ;; esac
			[ "$rc" != 0 ] && [ -n "$line" ] && [ -d "$GP/app.$app" ] &&
				ok "a group left with its processes, on a kernel with no kill of a group: the sweep says that it stays, and fails" ||
				bad "a sweep with a group still full, on a kernel with no cgroup.kill, gave $rc, \"$said\""
			$AS kill -KILL -"$app"
			wait "$box" 2> /dev/null
			emptied "$app"
			$AS "$Z" sweep "after its kill" 2> /dev/null
			[ ! -e "$GP/app.$app" ] && ok "and once its processes are killed, the next sweep removes it" ||
				bad "the group is there after its processes' kill and a sweep"
		fi
		let_go
	fi

	ends_run closefds
	wait "$box"
	[ "$(cat "$F/data/ends-closed" 2> /dev/null)" = there ] &&
		ok "an app that closes every file it has ends nothing early: a second later its card is there still" ||
		bad "an app that closed its files: its card then \"$(cat "$F/data/ends-closed" 2> /dev/null)\"; $(tail -n 3 "$D/err")"
	let_go && pack_free && ok "and when it ends, by itself (exit), its keeper does: no stage, nothing held" ||
		bad "after an app that closed its files and ended: stages \"$(stages)\", the second card's device \"${held:-}\""

	ends_run mainexit
	wait "$box"
	[ "$(cat "$F/data/ends-main" 2> /dev/null)" = gone ] &&
		ok "an app whose first thread ends while another goes on (pthread_exit in main): the kernel tells the keeper then, and the app has no card for the rest of that run" ||
		bad "an app whose first thread ended: its card then \"$(cat "$F/data/ends-main" 2> /dev/null)\"; $(tail -n 3 "$D/err")"
	let_go && pack_free && ok "and nothing of it is left after that app either" ||
		bad "after an app whose first thread ended: stages \"$(stages)\", the second card's device \"${held:-}\""

	# The second card asked about, before and after it goes
	rm -f "$F/data/card2-in" "$F/data/card2-out"
	ZYRUN_PROBE_OUTSIDE=$D/outside ZYRUN_PROBE_NET=nonet ZYRUN_PROBE_FOLDER=Tunes ZYRUN_PROBE_MORE=cache,ask2 \
		$AS "$Z" start "$D/card/Apps" files "$D/card" --computer --env "$D/env" --card2 "$ST/state" \
		> "$D/probe.out" 2> "$D/err" &
	box=$!
	i=0
	while [ $i -lt 100 ] && [ ! -e "$F/data/card2-in" ] && kill -0 "$box" 2> /dev/null; do sleep 0.1; i=$((i + 1)); done
	state absent
	$AS umount "$S2"
	i=0
	while [ $i -lt 100 ] && [ ! -e "$F/data/card2-out" ] && kill -0 "$box" 2> /dev/null; do sleep 0.1; i=$((i + 1)); done
	held=$(loopdev)
	wait "$box"
	rc=$?
	grep -v '^  ok' "$D/probe.out"
	[ "$rc" = 0 ] && grep -q 'a request that names it now: the card went away' "$D/probe.out" && [ -z "$held" ] &&
		ok "the second card: a folder made at its top and a file of it put into Bios while it is in; once cardslot says it left, a request that names it is answered \"the card went away\", and nothing of the keeper's holds its filesystem" ||
		bad "the second card and the keeper gave $rc, its device then \"$held\": $(grep -v '^  ok' "$D/probe.out" | head -5); $(cat "$D/err" | tail -5)"
	second_on && [ -d "$S2/On Two" ] && ok "and the folder it asked for is on the second card itself" ||
		bad "no On Two on the second card"
	$AS rm -rf "$S2/On Two" "$S2/games/dump.bin"
	$AS umount "$S2" 2> /dev/null
	state absent

	# A Bios with no room: one page of RAM in its place, as the system has
	# the card (the app's view of the card was made of the card's own
	# folder and stays that)
	if $AS mount -t tmpfs -o size=4k,mode=0755 full "$D/card/Bios"; then
		ZYRUN_PROBE_OUTSIDE=$D/outside ZYRUN_PROBE_NET=nonet ZYRUN_PROBE_FOLDER=Tunes ZYRUN_PROBE_MORE=cache,askfull \
			$AS "$Z" start "$D/card/Apps" files "$D/card" --computer --env "$D/env" > "$D/probe.out" 2> "$D/err"
		rc=$?
		[ "$rc" = 0 ] && grep -q 'the card is full' "$D/err" && [ -z "$($AS ls -A "$D/card/Bios")" ] &&
			ok "a BIOS file put where the card has no room: \"the card is full\", and nothing of the copy left in Bios" ||
			bad "a full Bios gave $rc: $(grep -v '^  ok' "$D/probe.out" | head -5); $(cat "$D/err" | tail -5); left: $($AS ls -A "$D/card/Bios")"
		$AS umount "$D/card/Bios"
	else
		bad "no tmpfs of one page for a full Bios"
	fi
	i=0
	while [ $i -lt 30 ] && [ -n "$(stages)" ]; do sleep 0.1; i=$((i + 1)); done
	[ -z "$(stages)" ] && ! grep -q '/run/zyperos/cards' /proc/self/mountinfo &&
		ok "after each of them: no keeper's stage and no mount of it left" ||
		bad "after the app: stages \"$(stages)\", mounts: $(grep -c "$D" /proc/self/mountinfo)"

	# A script for the buttons, which only a start for the catalog's test
	# is given (--keys): read only in the box, its pictures in the cache
	printf 'folder\n' > "$F/allowed"
	printf '5 A press\n+2 quit\n' > "$D/start.keys"
	ZYRUN_PROBE_OUTSIDE=$D/outside ZYRUN_PROBE_NET=nonet ZYRUN_PROBE_FOLDER=Tunes ZYRUN_PROBE_MORE=cache,keys \
		ZY_KEYS=/elsewhere $AS "$Z" start "$D/card/Apps" files "$D/card" --computer --env "$D/env" --keys "$D/start.keys" \
		> "$D/probe.out" 2> "$D/err"
	rc=$?
	[ "$rc" = 0 ] && grep -q 'ZY_KEYS names the script' "$D/probe.out" && [ "$(cat "$F/cache/shots/one.bmp" 2> /dev/null)" = "a picture" ] &&
		ok "start with a script (--keys): in the box read only where ZY_KEYS names it, its picture in the app's cache here" ||
		bad "start with a script gave $rc: $(grep -v '^  ok' "$D/probe.out" | head -5); $(cat "$D/err")"
	ZYRUN_PROBE_OUTSIDE=$D/outside ZYRUN_PROBE_NET=nonet ZYRUN_PROBE_FOLDER=Tunes ZYRUN_PROBE_MORE=cache \
		ZY_KEYS=$D/start.keys ZY_SHOTS=/cache $AS "$Z" start "$D/card/Apps" files "$D/card" --computer --env "$D/env" \
		> "$D/probe.out" 2> "$D/err"
	rc=$?
	[ "$rc" = 0 ] && grep -q 'no script, and no ZY_KEYS or ZY_SHOTS left from its starter' "$D/probe.out" &&
		ok "and a start with no such word gives the app no script, whatever its starter's environment says" ||
		bad "a start with ZY_KEYS in its environment gave $rc: $(grep -v '^  ok' "$D/probe.out" | head -5)"
	$AS "$Z" start "$D/card/Apps" files "$D/card" --computer --keys /tmp/start.keys 2> "$D/err"
	rc=$?
	[ "$rc" = 125 ] && grep -q 'a script under /tmp is not there once the pack is mounted' "$D/err" &&
		ok "a script under /tmp, which zyapp covers before the box is built: refused in words (125)" ||
		bad "a script under /tmp gave $rc: $(cat "$D/err")"
	mkdir -p "$D/card/Apps/dice-tray" && cp "$D/good.zyper" "$D/card/Apps/dice-tray/app.zyper"
	$AS "$Z" start "$D/card/Apps" dice-tray "$D/card" --computer 2> "$D/err"
	rc=$?
	[ "$rc" = 125 ] && [ ! -e "$D/card/Apps/dice-tray/data" ] && grep -q 'holds the pack of block-drop' "$D/err" &&
		ok "start of a folder that holds another app's pack: refused (125), nothing made" ||
		bad "start of another app's pack gave $rc: $(cat "$D/err")"
	$AS "$Z" start "$D/card/Apps" ../Apps/block-drop "$D/card" --computer 2> "$D/err"
	rc=$?
	[ "$rc" = 125 ] && grep -q "not an app's id" "$D/err" &&
		ok "start by a name that is no id: refused before anything is opened" ||
		bad "start by ../Apps/block-drop gave $rc: $(cat "$D/err")"
	# What the starts above left of groups (run_app sweeps after each end;
	# the rows here start an app without it), and the apps' parent, which
	# the system keeps and a computer that ran a check has no use for
	$AS "$Z" sweep "at the check's end" 2> /dev/null
	[ ! -d /sys/fs/cgroup/zyperos-apps ] || $AS rmdir /sys/fs/cgroup/zyperos-apps 2> /dev/null
	$AS rm -rf "$D"
fi

echo "zyapp: $fails failed"
[ "$fails" = 0 ]
