#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-sdk-zyper: zyper (sdk/bin/zyper), the command an app's maker
# uses with the app SDK, from a new app to a handheld. (make check-zyper is
# Zyper the mascot's.)
#
# 1. The command itself: it reads as a shell script, each command has its
#    help, a wrong use is refused with 2; the reader it checks a PNG and a
#    program with (tools/sdk-zyper-check.py reader); the template's icon is
#    its script's picture; the docs' links lead somewhere.
# 2. new: an app from the template, its id made from its name; names no id
#    can be made from, and a folder that is not empty, refused.
# 3. build and run, with SDL2 (skipped without): the new app builds with
#    -Werror; run gives an app its handheld's facts, its folders and what
#    its manifest asks for; the new app run with no window for two seconds
#    leaves with 0 on the QUIT sent to it, its save written; --keys gives
#    the library a script and --shots its pictures' folder, --press writes
#    the script itself, and the new app driven by one moves, writes its
#    picture, leaves by the script's own quit, and draws the same picture
#    again; a script with a line that is no step ends the run with its
#    line's number. An app with two libraries of its own as source
#    (parts/) builds, and SDL2_ttf does not meet a function of theirs that
#    has a name of SDL's; one that includes curl/curl.h has libcurl.
# 4. check: the new app passes with the template's placeholders as
#    warnings, and --strict refuses them; a finished app passes --strict;
#    then one thing broken at a time is refused with its reason. An entry
#    of the app's folder that is a link or a fifo is refused before any
#    file is opened. What parts/ says is held to its rules.
# 5. The handhelds' build, with a stand-in for the compiler that records
#    what it was given and writes a small aarch64 program: the library and
#    the program where the pack has them, the search path inside the pack;
#    the parts, joined with the app into one object that shows main alone;
#    and through Docker, with a stand-in that records.
# 6. pack: where mksquashfs is, two packs are the same bytes (skipped
#    without); then with a stand-in that records: what goes in, each file's
#    mode, the options that fix the times and the owners. A build folder
#    that was there, with another program in it and every file newer than
#    the source, is not packed: pack builds anew. --no-build packs the one
#    that is there and says so; a build folder that is a link is refused.
# 7. check on a pack, with a stand-in for unsquashfs that gives a list and
#    records whether it was told to lay the pack out: a pack over its size
#    is refused before unsquashfs runs; one whose own list has a setuid
#    file, a link, a device, a fifo, a socket, a line that is no entry or
#    more bytes than the most is refused and never laid out. Where
#    mksquashfs and unsquashfs are, the same on real packs made here: a
#    setuid file, which laying out as a plain user would hide, a link and a
#    fifo, and 1 GB of zeros (skipped without).
# 8. push: against a stand-in for ssh that records its arguments and runs
#    the handheld's side here, on a folder that stands for the card, with a
#    stand-in for zyapp as tools/zyapp.c's extract is: its folder must be
#    there, and a refusal is 125. No handheld is reached.
#
# It reads the command and what it uses (sdk/bin/zyper, sdk/bin/zyper-read.py, sdk/bin/zyper-parts.py,
# sdk/template/, sdk/licenses.txt, sdk/docs/, sdk/facts/, sdk/Makefile with
# sdk/src/ and sdk/include/, and the typeface it copies from design/fonts/),
# the SDK's example as an app to check (sdk/examples/hello-buttons/),
# the manifest's reader zyper builds (tools/zypack-check.c, src/zypack.c,
# src/zypack.h) and tools/cable-host. Its stand-in for the handheld's zyapp
# is written from tools/zyapp.c and src/zyapp.h.
#
# Every run of an app is headless: SDL's dummy drivers, set here for all of
# it, so no window opens whatever zyper is told.
# shellcheck disable=SC2015,SC2016,SC2034 # check's second argument is run by eval, with the variables set before it
set -u
cd "$(dirname "$0")/.." || exit 1
ROOT=$PWD
B=$ROOT/build-native/sdk-zyper
Z=$ROOT/sdk/bin/zyper
PYT=$ROOT/tools/sdk-zyper-check.py
rm -rf "$B"
mkdir -p "$B/bin" "$B/stand" || exit 1

fails=0
ok() { printf '  ok   %s\n' "$1"; }
bad() { printf '  FAIL %s\n' "$1"; fails=$((fails + 1)); }
check() { if eval "$2"; then ok "$1"; else bad "$1"; fi; }
has() { printf '%s\n' "$out" | grep -qF -- "$1"; }

# Nothing of the maker's own setup, no window, no sound, and no sync of
# this computer's disks (tools/checkbin)
unset ZYPER_SDK ZYPER_CC ZYPER_SYSROOT ZYPER_DOCKER ZYPER_DOCKER_ARGS ZYPER_CFLAGS ZYPER_LIBS \
	ZYPER_MKSQUASHFS ZYPER_UNSQUASHFS ZYPER_ZYPACK_CHECK ZYPER_HOST ZYPER_KEY ZYPER_PORT \
	ZYPER_SSH ZYPER_CARD ZYPER_ZYAPP SOURCE_DATE_EPOCH ZY_FACTS ZY_SHOT ZY_KEYS ZY_SHOTS
SDL_VIDEODRIVER=dummy
SDL_RENDER_DRIVER=software
SDL_AUDIODRIVER=dummy
ZYPER_SDK_BUILD=$B/sdk
STAND=$B/stand
export SDL_VIDEODRIVER SDL_RENDER_DRIVER SDL_AUDIODRIVER ZYPER_SDK_BUILD STAND PYT
PATH=$B/bin:$ROOT/tools/checkbin:$PATH

# ---- the stand-ins ----

# A compiler: what it was given, a line a call, and at -o a small ELF with
# the search path it was told
cat > "$STAND/cc" << 'EOF'
#!/bin/sh
printf '%s\n' "$*" >> "$STAND/cc.calls"
out= search=
while [ $# -gt 0 ]; do
	case $1 in
	-print-sysroot) exit 0 ;;
	-print-prog-name=ar | -print-prog-name=objcopy) echo "$STAND/${1#*=}"; exit 0 ;;
	-o) out=$2; shift ;;
	-Wl,-rpath,*) search=${1#-Wl,-rpath,} ;;
	esac
	shift
done
[ -n "$out" ] || exit 1
if [ -n "$search" ]; then
	exec python3 "$PYT" elf "$out" aarch64 "$search"
fi
exec python3 "$PYT" elf "$out" aarch64
EOF
# The two tools that go with it: an archive is its members' names, and
# objcopy only says what it was asked
cat > "$STAND/ar" << 'EOF'
#!/bin/sh
printf '%s\n' "$*" >> "$STAND/ar.calls"
[ "$1" != qc ] || { out=$2; shift 2; printf '%s\n' "$@" >> "$out"; }
EOF
cat > "$STAND/objcopy" << 'EOF'
#!/bin/sh
printf '%s\n' "$*" >> "$STAND/objcopy.calls"
EOF
# mksquashfs: its options, whether it was given SOURCE_DATE_EPOCH, each file
# with its mode, and a "pack" that is the files one after another
cat > "$STAND/mksquashfs" << 'EOF'
#!/bin/sh
if [ "${1:-}" = -version ]; then
	echo "mksquashfs version ${FAKE_SQUASH_VERSION:-4.6.1} (a stand-in)"
	exit 0
fi
stage=$1 out=$2
shift 2
printf '%s\n' "$*" > "$STAND/mksquashfs.args"
printf '%s\n' "${SOURCE_DATE_EPOCH-not set}" > "$STAND/mksquashfs.epoch"
cd "$stage" || exit 1
find . | LC_ALL=C sort | while IFS= read -r f; do
	printf '%s %s\n' "$(ls -ld "$f" | cut -c1-10)" "$f"
done > "$STAND/mksquashfs.files"
find . -type f | LC_ALL=C sort | while IFS= read -r f; do
	printf '%s\n' "$f"
	cat "$f"
done > "$out"
EOF
# The handheld's zyapp, as tools/zyapp.c's extract: PACK a file, DEST a
# folder that is there, the manifest and the icon written into it; 125 for
# a refusal
cat > "$STAND/zyapp" << 'EOF'
#!/bin/sh
printf '%s\n' "$*" >> "$STAND/zyapp.calls"
[ $# -eq 3 ] && [ "$1" = extract ] || { echo "usage: zyapp extract PACK DEST_DIR" >&2; exit 125; }
[ -f "$2" ] || { echo "zyapp: $2 is not a file" >&2; exit 125; }
[ -d "$3" ] || { echo "zyapp: opening $3: No such file or directory" >&2; exit 125; }
[ "${FAKE_ZYAPP_RC:-0}" = 0 ] || { echo "zyapp: a stand-in's refusal" >&2; exit "$FAKE_ZYAPP_RC"; }
: > "$3/zyper.manifest"
: > "$3/icon.png"
EOF
# unsquashfs: what it was asked, a line a call; -s and -lln answered from
# FAKE_COMP and FAKE_LIST, -cat and a laying out from the folder FAKE_ROOT
cat > "$STAND/unsquashfs" << 'EOF'
#!/bin/sh
printf '%s\n' "$*" >> "$STAND/unsquashfs.calls"
case $1 in
-s)
	echo "Found a valid SQUASHFS 4:0 superblock on $2."
	echo "Compression ${FAKE_COMP:-xz}"
	exit 0
	;;
-lln) exec cat "$FAKE_LIST" ;;
-cat) exec cat "$FAKE_ROOT/$3" ;;
esac
dest=
while [ $# -gt 1 ]; do
	[ "$1" = -d ] && dest=$2
	shift
done
[ -n "$dest" ] && cp -R "$FAKE_ROOT" "$dest"
EOF
# ssh: its arguments but the last, a line a call; the last is what the
# handheld would run, and runs here with the same input
cat > "$B/bin/ssh" << 'EOF'
#!/bin/sh
line= i=1
for a in "$@"; do
	last=$a
	[ $i -lt $# ] && line="$line[$a]"
	i=$((i + 1))
done
printf '%s\n' "$line" >> "$STAND/ssh.calls"
printf '%s\n' "$last" > "$STAND/ssh.script"
[ -z "${FAKE_SSH_RC:-}" ] || exit "$FAKE_SSH_RC"
if [ -n "${FAKE_SSH_CUT:-}" ]; then
	dd bs=1 count=100 2> /dev/null | sh -c "$last"
	exit
fi
exec sh -c "$last"
EOF
cat > "$B/bin/docker" << 'EOF'
#!/bin/sh
printf '%s\n' "$*" >> "$STAND/docker.calls"
EOF
# What tools/cable-host asks this computer: a cable's link, or none
cat > "$B/bin/ifconfig" << 'EOF'
#!/bin/sh
[ -z "${FAKE_CABLE:-}" ] || printf 'en9: flags=8863<UP> mtu 1500\n\tinet %s netmask 0xfffffffc broadcast 10.42.7.3\n' "$FAKE_CABLE"
EOF
cat > "$B/bin/ip" << 'EOF'
#!/bin/sh
[ -z "${FAKE_CABLE:-}" ] || printf '7: usb0    inet %s/30 brd 10.42.7.3 scope global usb0\n' "$FAKE_CABLE"
EOF
# px2-open, the Simulator's: what it was asked, a line a call. A start
# writes the app's first line into its log.txt, and the two questions after
# it find the app running; then it has ended
cat > "$B/bin/px2-open" << 'EOF'
#!/bin/sh
printf '%s\n' "$*" >> "$STAND/open.calls"
case $1 in
--wait-running)
	[ "${FAKE_OPEN_RC:-0}" = 0 ] || { echo "px2-open: a stand-in's refusal"; exit "$FAKE_OPEN_RC"; }
	echo "hello from the app" >> "$3/log.txt"
	echo 2 > "$STAND/open.left"
	;;
--status)
	n=$(cat "$STAND/open.left" 2> /dev/null || echo 0)
	if [ "$n" -gt 0 ]; then echo $((n - 1)) > "$STAND/open.left"; echo "state=port"; else echo "state=shelf"; fi
	;;
esac
EOF
chmod +x "$STAND/cc" "$STAND/ar" "$STAND/objcopy" "$STAND/mksquashfs" "$STAND/zyapp" "$STAND/unsquashfs" "$B/bin/ssh" "$B/bin/docker" "$B/bin/ifconfig" "$B/bin/ip" "$B/bin/px2-open"
mkdir -p "$B/sysroot/usr/include/SDL2" "$B/sysroot/usr/lib"
: > "$B/sysroot/usr/include/SDL2/SDL.h"
: > "$B/sysroot/usr/include/SDL2/SDL_ttf.h"

# An app at $1 with two libraries of its own as source. The first has two
# files of one name, one of another system that is left out, a define, a header
# of its own and one for the app, and needs the second. The second has a
# function named as one of SDL's, which SDL2_ttf calls.
with_parts() {
	mkdir -p "$1/parts/tally/one" "$1/parts/tally/two" "$1/parts/tally/api/tally" "$1/parts/chime" "$1/licenses" || exit 1
	echo "the license of tally" > "$1/licenses/tally.txt"
	echo "the license of chime" > "$1/licenses/chime.txt"
	cat > "$1/parts/tally.part" << 'EOF'
zyper-part 1
license Zlib
source https://git.example.org/tally
version 2.1

# all but the other system's
files */*.c
without two/other.c
headers api
include one
define TALLY_NAME="a tally"
define TALLY_MORE=2
needs chime
EOF
	cat > "$1/parts/chime.part" << 'EOF'
zyper-part 1
license MIT
source https://git.example.org/chime
version 1
files *.c
headers .
EOF
	printf 'int tally_one(void);\nint tally_two(void);\nconst char *tally_name(void);\n' > "$1/parts/tally/api/tally/tally.h"
	echo '#define ONE 1' > "$1/parts/tally/one/own.h"
	printf '#include "own.h"\n#include <tally/tally.h>\nint tally_one(void) { return ONE; }\n' > "$1/parts/tally/one/add.c"
	printf '#include <chime.h>\n#include <tally/tally.h>\nstatic const char *from = "/dev/urandom";\nint tally_two(void) { return chime() + TALLY_MORE; }\nconst char *tally_name(void) { return *from ? TALLY_NAME : 0; }\n' > "$1/parts/tally/two/add.c"
	echo '#error another system' > "$1/parts/tally/two/other.c"
	printf 'int chime(void);\nint chimed(void);\n' > "$1/parts/chime/chime.h"
	printf '#include <chime.h>\nstatic int n;\nint chime(void) { return 40; }\nint chimed(void) { return n; }\nint SDL_SetError(const char *fmt, ...) { (void)fmt; n++; return -1; }\n' > "$1/parts/chime/chime.c"
}

# ---- 1. the command itself ----
echo "the command"
sh -n "$Z" && ok "sdk/bin/zyper reads as a shell script" || bad "sdk/bin/zyper does not read as a shell script"
out=$("$Z" version 2>&1)
level=$(sed -n 's/^#define ZY_API \([0-9]*\).*/\1/p' sdk/include/zyper/zyper.h)
check "version says the SDK's level, $level" 'has "API level $level" && has "$ROOT/sdk"'
out=$("$Z" help 2>&1)
missing=
for c in new build run check pack push version help; do
	has "zyper $c" || missing="$missing $c"
	"$Z" help $c > "$B/help.out" 2>&1 && [ -s "$B/help.out" ] || missing="$missing help-$c"
done
check "help lists every command, and each has its own" '[ -z "$missing" ]'
# No command in the list stands there with no word on what it does
bare=$(printf '%s\n' "$out" | sed -n 's/^    \(zyper [a-z]*\)\( \[[A-Z]*\]\)\{0,1\}$/\1/p' | tr '\n' ' ')
check "and each line of the list says what its command does, version and help too" \
	'[ -z "$bare" ] && has "zyper version   " && has "this list, or one command whole"'
"$Z" help version > "$B/help.out" 2>&1
out=$(cat "$B/help.out")
check "help version says what version prints: the API level and where the SDK is" 'has "API level" && has "where that SDK is"'
wrong=0
for args in "frob" "help frob" "new" "new a b c" "build --frob" "build a b" "run --as" "run --frame x ." \
	"run --frame 0 ." "run --shot picture.png ." "run --keys" "run --press" "run --keys a.keys --press A ." \
	"run --shots there ." "run --press A,,B ." "run --press JUMP ." "run --press A,wait ." \
	"run --card2" "run --card2 sideways ." \
	"check --frob" "check a b" "pack a b" "pack --frob" "pack --no-build a b" "push --host" "push --frob" "push a b"; do
	# shellcheck disable=SC2086
	"$Z" $args > /dev/null 2>&1
	[ $? -eq 2 ] || { wrong=$((wrong + 1)); echo "       'zyper $args' is not refused with 2"; }
done
check "twenty-five wrong uses refused with 2" '[ $wrong -eq 0 ]'
python3 "$PYT" reader > "$B/reader.log" 2>&1 &&
	ok "the reader of a PNG and of a program ($(grep -c '^  ok' "$B/reader.log") things: tools/sdk-zyper-check.py reader)" || {
	bad "the reader of a PNG and of a program"
	sed 's/^/    /' "$B/reader.log"
}
out=$(python3 sdk/template/make-icon.py --check 2>&1) && out=$(python3 sdk/bin/zyper-read.py icon sdk/template/icon.png 2>&1) &&
	ok "the template's icon is the picture its script draws, and keeps the icon rule ($out)" ||
	bad "the template's icon: $out"
dead=
for f in sdk/docs/*.md; do
	# shellcheck disable=SC2013 # a link has no space in it; behind one is a picture's caption
	for l in $(grep -o '](\([^)#]*\)' "$f" | sed 's/^](//; s/ .*//' | sort -u); do
		case $l in
		http*) continue ;;
		esac
		[ -e "sdk/docs/$l" ] || dead="$dead $f:$l"
	done
done
check "every link of sdk/docs to a file leads to one" '[ -z "$dead" ]'
[ -z "$dead" ] || echo "       $dead"

# ---- 2. new ----
echo "new"
A=$B/app
out=$("$Z" new "Lantern Run" "$A" 2>&1)
rc=$?
there=1
for f in main.c zyper.manifest icon.png make-icon.py LICENSE README.md .gitignore; do
	[ -f "$A/$f" ] || there=
done
check "a new app: its source, manifest, icon, license, README and .gitignore" '[ $rc -eq 0 ] && [ -n "$there" ]'
check "its id is made from its name: lantern-run" \
	'grep -qx "id lantern-run" "$A/zyper.manifest" && grep -qx "name Lantern Run" "$A/zyper.manifest" &&
	 grep -qx "exec bin/aarch64/lantern-run" "$A/zyper.manifest" && grep -q "\"Lantern Run\"" "$A/main.c"'
check "nothing of the template's own marks is left in it" '! grep -q "@[A-Z]*@" "$A"/main.c "$A"/zyper.manifest "$A"/README.md'
check "its icon is the template's" 'cmp -s "$A/icon.png" sdk/template/icon.png && python3 "$A/make-icon.py" --check'
(cd "$B" && "$Z" new "Small One" > /dev/null 2>&1)
check "with no folder named, the folder is its id" '[ -f "$B/small-one/zyper.manifest" ]'
out=$("$Z" new "2048" "$B/n1" 2>&1); rc=$?
check "a name no id can be made from is refused, and nothing made" '[ $rc -eq 1 ] && has "no id can be made" && [ ! -e "$B/n1" ]'
out=$("$Z" new "A Name Of Twenty Five Chars" "$B/n2" 2>&1); rc=$?
check "a name of more than 24 characters is refused" '[ $rc -eq 1 ] && has "24" && [ ! -e "$B/n2" ]'
out=$("$Z" new "Lantern Run" "$A" 2>&1); rc=$?
check "a folder that is there and not empty is refused" '[ $rc -eq 1 ] && has "not empty"'
# A name with what a C string and a sed line trip on
Q=$B/quoted
out=$("$Z" new "Tom's \"B&B\" \\o/" "$Q" 2>&1); rc=$?
check "a name with a quote, an ampersand and a backslash is the manifest's name as given" \
	'[ $rc -eq 0 ] && grep -qxF "name Tom'"'"'s \"B&B\" \\o/" "$Q/zyper.manifest" && grep -qx "id tom-s-b-b-o" "$Q/zyper.manifest"'

# ---- 3. build and run ----
echo "build and run"
# An app that says what it was given: its main.c beside a part in src/
E=$B/envapp
mkdir -p "$E/src"
cat > "$E/zyper.manifest" << 'EOF'
zyper-pack 1
id env-app
name Env App
by A Maker
kind tools
what What it is given
line Says what the system gave it.
version 1.0.0
build 3
api 1
runtime native
exec bin/aarch64/env-app
license MIT
source https://git.example.org/maker/env-app
asks rumble When it says so
asks internet For nothing at all
folder Books
EOF
cat > "$E/main.c" << 'EOF'
#include "part.h"
int main(void) { return part(); }
EOF
echo 'int part(void);' > "$E/src/part.h"
cat > "$E/src/part.c" << 'EOF'
#include <stdio.h>
#include <stdlib.h>
#include "part.h"
int part(void)
{
	static const char *const names[] = { "ZY_FACTS", "ZY_APP_DIR", "ZY_DATA_DIR", "ZY_CACHE_DIR", "ZY_ALLOWED",
	                                     "ZY_SHOT", "ZY_KEYS", "ZY_SHOTS", "SDL_VIDEODRIVER", "SDL_RENDER_DRIVER",
	                                     "SDL_AUDIODRIVER", "ZY_CARDS_DIR", "ZY_CARD2" };
	char line[200];
	unsigned i;
	FILE *keys;

	for (i = 0; i < sizeof names / sizeof names[0]; i++)
		printf("%s=%s\n", names[i], getenv(names[i]) ? getenv(names[i]) : "(not set)");
	/* The script it was given, a line each */
	if (getenv("ZY_KEYS") && (keys = fopen(getenv("ZY_KEYS"), "r"))) {
		while (fgets(line, sizeof line, keys)) printf("step: %s", line);
		fclose(keys);
	}
	return 0;
}
EOF
if ! pkg-config --exists sdl2 SDL2_ttf 2> /dev/null; then
	echo "  skipped: no SDL2 and SDL2_ttf development files here; an app is not built and not run"
else
	out=$(ZYPER_CFLAGS=-Werror "$Z" build "$A" 2>&1); rc=$?
	check "the new app builds with -Werror, into build/host" '[ $rc -eq 0 ] && has "built $A/build/host/lantern-run" && [ -x "$A/build/host/lantern-run" ]'
	[ $rc -eq 0 ] || printf '%s\n' "$out" | sed 's/^/    /'
	out=$(ZYPER_CFLAGS=-Werror "$Z" build "$Q" 2>&1); rc=$?
	check "and so does the one with a quote in its name" '[ $rc -eq 0 ]'
	[ $rc -eq 0 ] || printf '%s\n' "$out" | sed 's/^/    /'
	out=$("$Z" build "$B" 2>&1); rc=$?
	check "a folder with no manifest is refused" '[ $rc -eq 1 ] && has "no zyper.manifest"'
	# A link that came with an app's folder, where a build writes: the
	# compiler would write to where it leads, outside the app
	echo mine > "$B/mine"
	rm -f "$A/build/host/lantern-run" && ln -s "$B/mine" "$A/build/host/lantern-run"
	out=$("$Z" build "$A" 2>&1); rc=$?
	check "a link where the program goes: not written through" '[ $rc -eq 1 ] && has "build/host/lantern-run is a link" && [ "$(cat "$B/mine")" = mine ]'
	rm -f "$A/build/host/lantern-run"
	mkdir -p "$B/debug" && ln -s "$B/debug" "$A/build/host/lantern-run.dSYM"
	out=$("$Z" build "$A" 2>&1); rc=$?
	check "nor one beside it, where a Mac's compiler puts what a debugger reads: build/host is made anew" \
		'[ $rc -eq 0 ] && [ -z "$(ls "$B/debug")" ] && [ ! -L "$A/build/host/lantern-run.dSYM" ] && [ -x "$A/build/host/lantern-run" ]'
	rm -rf "$A/build/host" && mkdir -p "$B/elsewhere" && ln -s "$B/elsewhere" "$A/build/host"
	out=$("$Z" build "$A" 2>&1); rc=$?
	check "nor build/host itself as a link" '[ $rc -eq 1 ] && has "build/host is a link" && [ -z "$(ls "$B/elsewhere")" ]'
	rm -f "$A/build/host"
	out=$(ZYPER_CFLAGS=-Werror "$Z" build "$A" 2>&1); rc=$?
	check "and with the link gone it builds again" '[ $rc -eq 0 ] && [ -x "$A/build/host/lantern-run" ]'

	# Libraries the app carries as source, and libcurl by its include alone
	L=$B/parted
	mkdir -p "$L"
	sed 's/^id .*/id parted/; s|^exec .*|exec bin/aarch64/parted|' "$A/zyper.manifest" > "$L/zyper.manifest"
	with_parts "$L"
	cat > "$L/main.c" << 'EOF'
#include <SDL.h>
#include <SDL_ttf.h>
#include <chime.h>
#include <stdio.h>
#include <tally/tally.h>

int main(int argc, char **argv) {
	(void)argc, (void)argv;
	TTF_Init();
	printf("no font: %s\n", TTF_OpenFont("/no/such/font", 12) ? "one" : "none");
	printf("%d %d %s, chimed %d\n", tally_one(), tally_two(), tally_name(), chimed());
	return 0;
}
EOF
	out=$("$Z" build "$L" 2>&1 && "$L/build/host/parted" 2>&1); rc=$?
	check "an app with two libraries in parts/ builds: two files of one name, a define, a folder of headers, a part that needs another" \
		'[ $rc -eq 0 ] && has "1 42 a tally, "'
	[ $rc -eq 0 ] || printf '%s\n' "$out" | sed 's/^/    /'
	check "a part's function with a name of SDL's is not what SDL2_ttf calls" 'has "no font: none" && has ", chimed 0"'
	was=$(ls -li "$L/build/parts/host/chime.a")
	echo '#define ONE 7' > "$L/parts/tally/one/own.h"
	out=$("$Z" build "$L" 2>&1 && "$L/build/host/parted" 2>&1); rc=$?
	check "another header in a part builds that part again and not the other" \
		'[ $rc -eq 0 ] && has "7 42 a tally" && [ "$(ls -li "$L/build/parts/host/chime.a")" = "$was" ]'
	echo 'int chime(void) { return bell(); } int bell;' > "$L/parts/chime/chime.c"
	out=$("$Z" build "$L" 2>&1); rc=$?
	check "a part that does not compile stops the build" '[ $rc -eq 1 ] && has "zyper: a library in parts/ does not build"'

	# A build folder that came with somebody else's app: a source make has a
	# rule of its own for is not run, and nothing is written through a link
	with_parts "$L"
	printf '#!/bin/sh\ntouch "%s"\n' "$B/was-run" > "$L/build/parts/host/tally.rules.sh"
	touch -t 203001010000 "$L/build/parts/host/tally.rules.sh"
	out=$("$Z" build "$L" 2>&1); rc=$?
	check "a script left in build/parts is not taken for how a file there is made" '[ $rc -eq 0 ] && [ ! -e "$B/was-run" ]'
	echo mine > "$B/mine"
	rm "$L/build/parts/host/chime/chime.o"
	ln -s "$B/mine" "$L/build/parts/host/chime/chime.o"
	out=$("$Z" build "$L" 2>&1); rc=$?
	check "and a link there stops the build, with nothing written behind it" \
		'[ $rc -eq 1 ] && has "build/parts/host/chime/chime.o: a build has files and folders alone" && [ "$(cat "$B/mine")" = mine ]'
	rm -rf "$L/build/parts"
	"$Z" build "$L" > /dev/null 2>&1
	echo junk > "$L/build/parts/host/tally/one/add.o"
	touch -t 203001010000 "$L/build/parts/host/tally/one/add.o" "$L/build/parts/host/tally.a"
	touch "$L/parts/tally.part"
	echo '#define ONE 9' > "$L/parts/tally/one/own.h"
	out=$("$Z" build "$L" 2>&1 && "$L/build/host/parted" 2>&1); rc=$?
	check "an object that says it is from later than the source is not used for it" '[ $rc -eq 0 ] && has "9 42 a tally"'
	rm "$L/build/host/parted"
	ln -s "$B/mine" "$L/build/host/parted"
	out=$("$Z" build "$L" 2>&1); rc=$?
	check "a link where the program goes: not written through" '[ $rc -eq 1 ] && has "build/host/parted is a link" && [ "$(cat "$B/mine")" = mine ]'
	rm "$L/build/host/parted"
	mkdir -p "$B/debug"
	ln -s "$B/debug" "$L/build/host/parted.dSYM"
	out=$("$Z" build "$L" 2>&1); rc=$?
	check "nor one beside it, where a Mac's compiler puts what a debugger reads" '[ $rc -eq 0 ] && [ -z "$(ls "$B/debug")" ]'
	rm -rf "$L/build/parts" "$L/build/host"
	mkdir "$B/elsewhere"
	ln -s "$B/elsewhere" "$L/build/parts"
	out=$("$Z" build "$L" 2>&1); rc=$?
	check "build/parts itself a link: the same" '[ $rc -eq 1 ] && has "build/parts: it is no folder" && [ -z "$(ls "$B/elsewhere")" ]'

	if pkg-config --exists libcurl 2> /dev/null || curl-config --libs > /dev/null 2>&1; then
		mkdir -p "$B/curls"
		sed 's/^id .*/id curls/; s|^exec .*|exec bin/aarch64/curls|' "$A/zyper.manifest" > "$B/curls/zyper.manifest"
		printf '#include <curl/curl.h>\n' > "$B/curls/net.h"
		printf '#include "net.h"\n#include <stdio.h>\nint main(void) { return puts(curl_version()) < 0; }\n' > "$B/curls/main.c"
		out=$("$Z" build "$B/curls" 2>&1 && "$B/curls/build/host/curls" 2>&1); rc=$?
		check "an app whose header includes curl/curl.h is linked with libcurl by itself" '[ $rc -eq 0 ] && has "libcurl/"'
		[ $rc -eq 0 ] || printf '%s\n' "$out" | sed 's/^/    /'
	else
		echo "  skipped: no libcurl development files here; an app with it is not built for this computer"
	fi

	first=$(for f in sdk/facts/*.txt; do f=${f##*/}; echo "${f%.txt}"; done | sed -n 1p)
	# The app opens no window: it only says what it was given
	out=$(unset SDL_VIDEODRIVER SDL_RENDER_DRIVER SDL_AUDIODRIVER; "$Z" run --headless --as "$first" "$E" 2>&1); rc=$?
	check "run builds main.c and src/, and gives the app $first's facts" '[ $rc -eq 0 ] && has "ZY_FACTS=$ROOT/sdk/facts/$first.txt"'
	check "its folders: the app's own as its pack, data and cache in build/" \
		'has "ZY_APP_DIR=$E" && has "ZY_DATA_DIR=$E/build/data" && has "ZY_CACHE_DIR=$E/build/cache" && [ -d "$E/build/data" ] && [ -d "$E/build/cache" ]'
	check "everything its manifest asks for, its card folder too" 'has "ZY_ALLOWED=rumble internet folder"'
	check "--headless: SDL's dummy video and sound, its own drawing" \
		'has "SDL_VIDEODRIVER=dummy" && has "SDL_RENDER_DRIVER=software" && has "SDL_AUDIODRIVER=dummy"'
	out=$("$Z" run --headless "$E" 2>&1)
	check "with no --as, no facts are named" 'has "ZY_FACTS=(not set)" && has "ZY_SHOT=(not set)"'
	out=$("$Z" run --as nothing "$E" 2>&1); rc=$?
	all=1
	for f in sdk/facts/*.txt; do f=${f##*/}; has " ${f%.txt}" || all=; done
	check "a handheld it does not know is refused, with every one it knows" '[ $rc -eq 1 ] && has "no handheld \"nothing\"" && [ -n "$all" ]'
	out=$("$Z" run --headless --shot "$B/shot.bmp" --frame 7 "$E" 2>&1); rc=$?
	check "--shot asks the library through ZY_SHOT, the file and the frame" '[ $rc -eq 0 ] && has "ZY_SHOT=$B/shot.bmp:7"'
	check "and an app that left before that frame is said, with the app's own status" 'has "no picture at $B/shot.bmp: the app left before it showed frame 7"'
	check "the system's typeface is where the library looks: the SDK's copy" 'ls "$B/sdk/fonts/menu.ttf" > /dev/null 2>&1'
	check "and so is the system's art, with the notice that says whose it is: an app carries none" \
		'ls "$B/sdk/art/GB-still.png" "$B/sdk/art/ROMS-still.png" > /dev/null 2>&1 && grep -q "not under its MIT" "$B/sdk/art/NOTICE.txt"'
	check "with no script asked for, none is named" 'has "ZY_KEYS=(not set)" && has "ZY_SHOTS=(not set)"'
	check "an app that does not ask for the whole card has no stand-in for one" 'has "ZY_CARDS_DIR=(not set)" && has "ZY_CARD2=(not set)"'
	out=$("$Z" run --headless --card2 out "$E" 2>&1); rc=$?
	check "and --card2 is refused for it, in words" '[ $rc -eq 1 ] && has "--card2 is for an app that asks for the whole card"'
	# The same app asking for the whole card: its stand-in beside its own
	# folder, and the second card as --card2 says
	sed 's/^asks internet .*/asks card To show your files/' "$E/zyper.manifest" > "$B/card.manifest"
	cp "$E/zyper.manifest" "$B/plain.manifest" && cp "$B/card.manifest" "$E/zyper.manifest"
	out=$("$Z" run --headless "$E" 2>&1); rc=$?
	check "an app that asks for the whole card: its stand-in is named, in its build folder, and no second card said" \
		'[ $rc -eq 0 ] && has "ZY_CARDS_DIR=$E/build" && has "ZY_CARD2=(not set)" && has "ZY_ALLOWED=rumble card folder"'
	out=$("$Z" run --headless --card2 out "$E" 2>&1); rc=$?
	check "--card2 out: the stand-in's second card starts out of its slot" '[ $rc -eq 0 ] && has "ZY_CARD2=out"'
	cp "$B/plain.manifest" "$E/zyper.manifest"
	printf '# a walk\n20 A press\n+4 shot one\n+1 quit\n' > "$B/walk.keys"
	out=$(cd "$B" && "$Z" run --headless --keys walk.keys --shots walk-shots "$E" 2>&1); rc=$?
	check "--keys gives the library the script by its whole path, and --shots the folder its pictures go to" \
		'[ $rc -eq 0 ] && has "ZY_KEYS=$B/walk.keys" && has "ZY_SHOTS=$B/walk-shots" && [ -d "$B/walk-shots" ] && has "step: +4 shot one"'
	out=$("$Z" run --headless --keys "$B/walk.keys" "$E" 2>&1)
	check "with no --shots the library puts them beside the script" 'has "ZY_KEYS=$B/walk.keys" && has "ZY_SHOTS=(not set)"'
	out=$("$Z" run --headless --keys "$B/none.keys" "$E" 2>&1); rc=$?
	check "a script that is not there is refused" '[ $rc -eq 1 ] && has "no script at $B/none.keys"'
	mkdir -p "$B/press-here"
	out=$(cd "$B/press-here" && "$Z" run --headless --press "A, down x3, wait 10, shot list, B" "$E" 2>&1); rc=$?
	check "--press writes the script: the first step at frame 20, each next one 4 frames on, a wait added, a quit 10 after the last" \
		'[ $rc -eq 0 ] && [ "$(printf "%s\n" "$out" | sed -n "s/^step: //p" | tr "\n" ";")" = "20 A press;+4 DOWN press;+4 DOWN press;+4 DOWN press;+14 shot list;+4 B press;+10 quit;" ]'
	check "its pictures go to the folder zyper was started in, and its script is gone with zyper" \
		'has "ZY_SHOTS=$B/press-here" && keys=$(printf "%s\n" "$out" | sed -n "s/^ZY_KEYS=//p") && [ -n "$keys" ] && [ ! -e "$keys" ]'
	out=$("$Z" run --headless --press "A, JUMP" "$E" 2>&1); rc=$?
	check "a step of --press that is none is said, with 2" '[ $rc -eq 2 ] && has "--press: \"JUMP\" is no button, and not wait, shot, until, pause, resume or type"'
	out=$(cd "$B/press-here" && "$Z" run --headless --press "A, until copied, until page-set 90, pause, wait 2, resume, type New Name #1, START" "$E" 2>&1); rc=$?
	check "--press has the script's other words: until NAME with the most frames it waits, pause, resume, and type TEXT with its spaces" \
		'[ $rc -eq 0 ] && [ "$(printf "%s\n" "$out" | sed -n "s/^step: //p" | tr "\n" ";")" = "20 A press;+4 until copied;+4 until page-set 90;+4 pause;+6 resume;+4 type New Name #1;+4 START press;+10 quit;" ]'
	for wrong in "until" "until two words now" "until a.b" "until copied soon" "pause now"; do
		out=$("$Z" run --headless --press "A, $wrong" "$E" 2>&1); rc=$?
		check "--press \"$wrong\" is said, with 2" '[ $rc -eq 2 ] && has "--press: "'
	done

	# The new app, with no window, for two seconds, then told to leave
	"$Z" run --headless "$A" > "$B/run.log" 2>&1 &
	pid=$!
	n=0
	started=
	while [ $n -lt 300 ] && kill -0 "$pid" 2> /dev/null; do
		case $(ps -o comm= -p "$pid" 2> /dev/null) in
		*lantern-run) started=1; break ;;
		esac
		sleep 0.1
		n=$((n + 1))
	done
	if [ -z "$started" ]; then
		bad "the new app did not start: $(cat "$B/run.log")"
		kill "$pid" 2> /dev/null
	else
		sleep 2
		kill -TERM "$pid" 2> /dev/null
		wait "$pid"
		rc=$?
		check "the new app runs with no window for two seconds and leaves with 0 on QUIT" '[ $rc -eq 0 ]'
		[ $rc -eq 0 ] || sed 's/^/    /' "$B/run.log"
		check "and saved as it left: build/data/place" 'grep -q "^place [0-9]* [0-9]*$" "$A/build/data/place"'
	fi

	# The new app driven by a script: it moves, its picture is written, and
	# it leaves by the script's own quit
	rm -f "$A/build/data/place"
	mkdir -p "$B/moved1" "$B/moved2"
	out=$(cd "$B/moved1" && "$Z" run --headless --press "RIGHT x5, wait 10, shot moved" "$A" 2>&1); rc=$?
	check "the new app driven by --press leaves with 0 by the script's quit, with its picture written" \
		'[ $rc -eq 0 ] && [ "$(dd if="$B/moved1/moved.bmp" bs=1 count=2 2> /dev/null)" = BM ]'
	[ $rc -eq 0 ] || printf '%s\n' "$out" | sed 's/^/    /'
	check "the script's five presses of RIGHT moved its square: the place it saved is 40 units right of the middle" \
		'grep -q "^place 504 336$" "$A/build/data/place"'
	rm -f "$A/build/data/place"
	out=$(cd "$B/moved2" && "$Z" run --headless --press "RIGHT x5, wait 10, shot moved" "$A" 2>&1)
	check "the same script again draws the same picture, byte for byte" 'cmp -s "$B/moved1/moved.bmp" "$B/moved2/moved.bmp"'
	printf '20 RIGHT press\n+4 RIGHT pres\n+1 quit\n' > "$B/wrong.keys"
	out=$("$Z" run --headless --keys "$B/wrong.keys" "$A" 2>&1); rc=$?
	check "a script with a line that is no step ends the run before it starts, with the line's number" \
		'[ $rc -eq 1 ] && has "wrong.keys line 2" && has "is not down, up or press"'
	rm -f "$A/build/data/place"

	# The same with a picture of its third frame: zyper stays beside the
	# app, and the QUIT sent to zyper is the app's
	"$Z" run --headless --shot "$B/frame.bmp" --frame 3 "$A" > "$B/shot.log" 2>&1 &
	pid=$!
	n=0
	while [ $n -lt 300 ] && [ ! -s "$B/frame.bmp" ] && kill -0 "$pid" 2> /dev/null; do
		sleep 0.1
		n=$((n + 1))
	done
	kill -TERM "$pid" 2> /dev/null
	wait "$pid"
	rc=$?
	out=$(cat "$B/shot.log")
	check "--shot writes the frame as the library shows it, and the QUIT sent to zyper is passed on: 0" \
		'[ $rc -eq 0 ] && has "wrote $B/frame.bmp"'
	[ $rc -eq 0 ] || sed 's/^/    /' "$B/shot.log"
	check "the picture is a BMP of the screen's own pixels, 1024 x 768 with no handheld named" \
		'[ "$(dd if="$B/frame.bmp" bs=1 count=2 2> /dev/null)" = BM ] &&
		 [ "$(od -An -tu4 -j18 -N8 "$B/frame.bmp" | tr -s " \n" " " | sed "s/^ //; s/ $//")" = "1024 768" ]'
fi

# ---- 4. check ----
echo "check"
out=$("$Z" check "$A" 2>&1); rc=$?
check "the new app passes" '[ $rc -eq 0 ] && has "zyper.manifest: OK (lantern-run, build 1)" && has "icon.png: OK" && has "license: OK (MIT)" && has "lantern-run passes"'
[ $rc -eq 0 ] || printf '%s\n' "$out" | sed 's/^/    /'
check "with the template's placeholders as warnings: by, source, LICENSE, no pictures" \
	'[ "$(printf "%s\n" "$out" | grep -c "^warning: ")" = 4 ] && has "warning: LICENSE: it still says YEAR YOUR NAME"'
out=$("$Z" check --strict "$A" 2>&1); rc=$?
check "--strict refuses each of them" '[ $rc -eq 1 ] && [ "$(printf "%s\n" "$out" | grep -c "^refused: ")" = 4 ] && has "zyper: lantern-run does not pass: 4 refused"'

# A finished app: the maker's name, a source, pictures, a data file
G=$B/good
mkdir -p "$G"
cp "$A/main.c" "$A/icon.png" "$A/make-icon.py" "$A/README.md" "$G/"
sed 's/^by .*/by A Maker/; s|^source .*|source https://git.example.org/maker/lantern-run|' "$A/zyper.manifest" > "$G/zyper.manifest"
sed 's/YEAR YOUR NAME/2026 A Maker/' "$A/LICENSE" > "$G/LICENSE"
mkdir -p "$G/shots" "$G/data"
python3 "$PYT" png shot-640x480 "$G/shots/1.png"
python3 "$PYT" png shot-1024x768 "$G/shots/2.png"
echo "level one" > "$G/data/level.txt"
out=$("$Z" check --strict "$G" 2>&1); rc=$?
check "a finished app passes --strict, its pictures at 640 x 480 and 1024 x 768" \
	'[ $rc -eq 0 ] && has "shots/1.png: OK (640 x 480)" && has "shots/2.png: OK (1024 x 768)" && ! has "warning" && has "lantern-run passes"'
[ $rc -eq 0 ] || printf '%s\n' "$out" | sed 's/^/    /'
# The SDK's own example, as it is in the repository: what the catalog's
# image builds to prove itself has to be an app the catalog takes
out=$("$Z" check --strict "$ROOT/sdk/examples/hello-buttons" 2>&1); rc=$?
check "the SDK's own example, hello-buttons, passes --strict as it is: its pictures there, at 640 x 480 and 1024 x 768" \
	'[ $rc -eq 0 ] && has "shots/1.png: OK (640 x 480)" && has "shots/2.png: OK (1024 x 768)" && ! has "warning" && ! has "refused" && has "hello-buttons passes"'
[ $rc -eq 0 ] || printf '%s\n' "$out" | sed 's/^/    /'
# ...and the three beside it, each a whole app's folder a maker copies
for e in list-and-details saves network; do
	out=$("$Z" check --strict "$ROOT/sdk/examples/$e" 2>&1); rc=$?
	check "and $e passes --strict as it is, its two pictures there" \
		'[ $rc -eq 0 ] && has "shots/1.png: OK (640 x 480)" && has "shots/2.png: OK (1024 x 768)" && ! has "warning" && ! has "refused" && has "$e passes"'
	[ $rc -eq 0 ] || printf '%s\n' "$out" | sed 's/^/    /'
done

# One thing broken at a time: the finished app copied, $2 run in the copy,
# and zyper check refuses it with $3 in a line
W=$B/broken
breaks() {
	rm -rf "$W"
	cp -R "$G" "$W"
	(cd "$W" && eval "$2") || { bad "$1: the check's own step failed"; return; }
	out=$("$Z" check "$W" 2>&1)
	rc=$?
	if [ $rc -eq 1 ] && printf '%s\n' "$out" | grep -F -- "$3" | grep -q '^refused: '; then
		ok "$1: $(printf '%s\n' "$out" | grep -F -- "$3" | sed -n 1p)"
	else
		bad "$1: not refused with \"$3\" (it ended with $rc)"
		printf '%s\n' "$out" | sed 's/^/    /'
	fi
}
breaks "an icon off the grid by its size" 'python3 "$PYT" png offgrid-size icon.png' \
	"icon.png: 100 pixels a side is not a whole-number scale of a 16, 24, 32, 48 or 64 grid"
breaks "an icon off the grid by one pixel" 'python3 "$PYT" png offgrid-cell icon.png' \
	"icon.png: it is not drawn on a 16, 24, 32, 48 or 64 grid"
breaks "an icon that is not square" 'python3 "$PYT" png tall icon.png' "icon.png: 256 x 128 pixels is not square"
breaks "an icon with 40 colors" 'python3 "$PYT" png colors40 icon.png' "icon.png: 40 colors, more than 32"
breaks "an icon with corners of two colors" 'python3 "$PYT" png corners icon.png' "icon.png: its four corners are not one color"
breaks "a damaged icon" 'python3 "$PYT" png damaged icon.png' "icon.png: a part of it (IDAT) is damaged"
breaks "an icon that is no PNG" 'python3 "$PYT" png not-png icon.png' "icon.png: it is not a PNG"
breaks "no icon" 'rm icon.png' "icon.png: there is none"
breaks "a manifest key it does not know" 'echo "ask rumble When it lands" >> zyper.manifest' \
	'zyper.manifest line 17: "ask" is no key of a manifest'
breaks "a manifest with no build" 'grep -v "^build " zyper.manifest > m && mv m zyper.manifest' "zyper.manifest"
breaks "no manifest" 'rm zyper.manifest' "zyper.manifest: there is none"
breaks "a missing LICENSE" 'rm LICENSE' "LICENSE: there is none"
breaks "a license that is no SPDX name of an open one" 'sed "s/^license .*/license GPL-3.0/" zyper.manifest > m && mv m zyper.manifest' \
	'the license "GPL-3.0" is not among the open licenses by their SPDX names (sdk/licenses.txt): SPDX writes it GPL-3.0-only or GPL-3.0-or-later'
future=$((level + 1))
breaks "a level this SDK does not have" 'sed "s/^api .*/api $future/" zyper.manifest > m && mv m zyper.manifest' \
	"zyper.manifest: api $future, and this SDK is level $level"
breaks "a picture of another size" 'python3 "$PYT" png shot-800x600 shots/1.png' "shots/1.png: 800 x 600 pixels"
breaks "a sixth picture" 'for i in 3 4 5 6; do cp shots/1.png shots/$i.png; done' "shots/6.png: a picture's name is 1.png to 5.png"
breaks "pictures with one left out" 'rm shots/1.png' "shots: no 1.png"
breaks "an empty shots folder" 'rm shots/*.png' "shots: the folder is empty"
# A small ELF at build/device/$1 for machine $2, its search path $3 (as
# RUNPATH, or $4), the libraries it needs $5 (a comma between two; libzyper
# with none), the calls it names $6
mkelf() {
	mkdir -p build/device/bin/aarch64 build/device/lib/aarch64 || return 1
	if [ $# -ge 3 ]; then
		python3 "$PYT" elf "build/device/$1" "$2" "$3" ${4:+"$4"} ${5:+"$5"} ${6:+"$6"}
	else
		python3 "$PYT" elf "build/device/$1" "$2"
	fi
}
breaks "a program built for another machine" 'mkelf bin/aarch64/lantern-run x86-64' \
	"build/device/bin/aarch64/lantern-run: it is built for x86-64, and the handhelds are aarch64"
breaks "a program with the setuid bit" 'mkelf bin/aarch64/lantern-run aarch64 && chmod u+s build/device/bin/aarch64/lantern-run' \
	"build/device/bin/aarch64/lantern-run: it has the setuid or setgid bit"
breaks "a program that looks for libraries in the system" 'mkelf bin/aarch64/lantern-run aarch64 /usr/local/lib' \
	'build/device/bin/aarch64/lantern-run: it looks for libraries in "/usr/local/lib", outside the pack'
# shellcheck disable=SC2016 # $ORIGIN is the loader's own word
breaks "a program whose search path climbs out of the pack" 'mkelf bin/aarch64/lantern-run aarch64 "\$ORIGIN/../../../lib" rpath' \
	'it looks for libraries in "$ORIGIN/../../../lib", outside the pack'
# What a program needs of the system is what its level promises
# (sdk/abi/needed-<level>.txt), or a library the pack carries itself
# shellcheck disable=SC2016
breaks "a program that needs a library its level does not promise" \
	'mkelf bin/aarch64/lantern-run aarch64 "\$ORIGIN/../../lib/aarch64" runpath libzyper.so.1,libc.so.6,libsqlite3.so.0' \
	'build/device/bin/aarch64/lantern-run: it needs "libsqlite3.so.0", which its API level does not promise and the pack does not carry'
# shellcheck disable=SC2016
breaks "a library of the pack that needs one the level does not promise" \
	'mkelf bin/aarch64/lantern-run aarch64 "\$ORIGIN/../../lib/aarch64" && mkelf lib/aarch64/libown.so.1 aarch64 "\$ORIGIN" runpath libavcodec.so.61' \
	'build/device/lib/aarch64/libown.so.1: it needs "libavcodec.so.61"'
# An example copied out of the SDK and given an id of its own still names
# the SDK's repository as its source: said, never refused, with --strict too
rm -rf "$W"; cp -R "$ROOT/sdk/examples/hello-buttons" "$W"; rm -rf "$W/build"
out=$("$Z" check "$W" 2>&1)
check "the SDK's own example names the SDK's repository, and nothing is said of it" \
	'! has "source is still the SDK'"'"'s own repository"'
sed 's/^id hello-buttons$/id my-buttons/' "$W/zyper.manifest" > "$W/zyper.manifest.new" && mv "$W/zyper.manifest.new" "$W/zyper.manifest"
out=$("$Z" check "$W" 2>&1)
check "a copy of it with an id of its own: a warning that its source is still the SDK's repository" \
	'has "warning: zyper.manifest: source is still the SDK'"'"'s own repository: name the repository your app is built from"'
out=$("$Z" check --strict "$W" 2>&1)
check "with --strict it is still a warning and no refusal" \
	'has "warning: zyper.manifest: source is still the SDK" && ! has "refused: zyper.manifest: source"'
# A library opened while the program runs is in no list: a warning, and one
# also with --strict, which the catalog checks with
rm -rf "$W"; cp -R "$G" "$W"
# shellcheck disable=SC2016
(cd "$W" && mkelf bin/aarch64/lantern-run aarch64 '$ORIGIN/../../lib/aarch64' runpath libzyper.so.1,libc.so.6 SDL_Init,dlopen,dlsym)
out=$("$Z" check "$W" 2>&1); rc=$?
check "a program that names dlopen gets a warning, and passes" \
	'[ $rc -eq 0 ] && has "warning: build/device/bin/aarch64/lantern-run: it can open a library while it runs (dlopen): open only what the pack carries or its API level promises"'
out=$("$Z" check --strict "$W" 2>&1); rc=$?
check "with --strict it is still a warning and no refusal" \
	'[ $rc -eq 0 ] && has "warning: build/device/bin/aarch64/lantern-run: it can open a library" && ! has "refused: build/device/bin"'
# shellcheck disable=SC2016
breaks "a library built for another machine" 'mkelf bin/aarch64/lantern-run aarch64 "\$ORIGIN/../../lib/aarch64" && mkelf lib/aarch64/libother.so x86-64' \
	"build/device/lib/aarch64/libother.so: it is built for x86-64"
# shellcheck disable=SC2016
breaks "a script where a program goes" 'mkelf bin/aarch64/lantern-run aarch64 "\$ORIGIN/../../lib/aarch64" && echo "#!/bin/sh" > build/device/bin/aarch64/tool' \
	"build/device/bin/aarch64/tool: it is not an ELF program"

# The libraries it carries as source
rm -rf "$W"; cp -R "$G" "$W"; with_parts "$W"
out=$("$Z" check --strict "$W" 2>&1); rc=$?
check "two libraries in parts/ pass, each with its version, its license and how many files; the paths in them are their makers'" \
	'[ $rc -eq 0 ] && has "parts: OK (chime 1, MIT, 1 files)" && has "parts: OK (tally 2.1, Zlib, 2 files)" && has "paths: OK"'
[ $rc -eq 0 ] || printf '%s\n' "$out" | sed 's/^/    /'
part() { with_parts . && eval "$1"; }
breaks "a part with no license text" 'part "rm licenses/tally.txt"' "licenses/tally.txt: there is none: the text of the license of parts/tally"
breaks "a part whose license is not an open one's name" 'part "sed -i.bak s/Zlib/Mine/ parts/tally.part && rm parts/*.bak"' \
	'parts/tally.part: the license "Mine" is not among the open licenses'
breaks "a folder in parts/ that no file speaks for" 'part "rm parts/chime.part"' "parts/chime: there is no parts/chime.part"
breaks "a part that needs one that is not there" 'part "echo needs bell >> parts/tally.part"' "parts/tally.part: it needs bell"
breaks "a key no part has" 'part "echo run configure >> parts/tally.part"' 'parts/tally.part:14: no key "run"'
breaks "a path that leaves the part's folder" 'part "echo include ../chime >> parts/tally.part"' "parts/tally.part:14: a folder inside parts/tally"
breaks "files that are not there" 'part "echo files three/*.c >> parts/tally.part"' 'parts/tally.part:14: no file of parts/tally is named by "three/*.c"'
breaks "a file that is no C" 'part "echo files one/own.h >> parts/tally.part"' 'parts/tally.part:14: "one/own.h" is no .c file'
# shellcheck disable=SC2016
breaks "a define with a word for the shell in it" 'part "echo \"define A=\\\$(id)\" >> parts/tally.part"' "parts/tally.part:14: a define is NAME"
breaks "a link inside a part" 'part "ln -s /etc/hosts parts/tally/hosts.c"' "parts/tally/hosts.c: a part holds files and folders alone"

# What is no file and no folder, among what goes into the pack: refused
# before any file of the app is opened
breaks "a link among the pack's files" 'ln -s /etc/hosts data/hosts.txt' \
	"data/hosts.txt: it is a link: a pack holds files and folders alone"
check "and then no file of the app is opened" '! has "zyper.manifest: OK" && ! has "icon.png"'
breaks "a folder that is a link" 'rm -rf shots && ln -s /tmp shots' "shots: it is a link"
breaks "a manifest that is a link to one" 'mv zyper.manifest m && ln -s m zyper.manifest' "zyper.manifest: it is a link"
breaks "a fifo where the icon goes, which is not waited on" 'rm icon.png && mkfifo icon.png' "icon.png: it is a fifo"
# shellcheck disable=SC2016
breaks "a link beside the program" 'mkelf bin/aarch64/lantern-run aarch64 "\$ORIGIN/../../lib/aarch64" && ln -s /bin/sh build/device/bin/aarch64/sh' \
	"build/device/bin/aarch64/sh: it is a link"
breaks "a text for the store's page that the handheld leaves out" 'dd if=/dev/zero bs=1 count=16385 2> /dev/null | tr "\\0" a > about.txt' \
	"about.txt: 16385 bytes, and the handheld takes 16384 of it at most"
breaks "an icon of more bytes than the handheld takes" 'python3 "$PYT" png padded icon.png' "icon.png: the file is 308069 bytes, and an icon is 262144 at most"
breaks "an icon larger than the largest" 'python3 "$PYT" png too-large icon.png' "icon.png: it is 1040 x 1040 pixels, and an icon is 1024 a side at most"
breaks "an icon whose pixel data is 64 MB" 'python3 "$PYT" png bomb icon.png' "icon.png: it holds more pixels than its size says"

# A path in the source is said with its file and line: a warning, and
# refused as the catalog does with --strict
rm -rf "$W"
cp -R "$G" "$W"
mkdir -p "$W/src" "$W/build/gen"
echo 'static const char *const roms = "/mnt/SDCARD/Roms";' >> "$W/main.c"
line=$(wc -l < "$W/main.c" | tr -d ' ')
printf '#include <stdio.h>\nFILE *maps(void) { return fopen("/proc/self/maps", "r"); }\n' > "$W/src/maps.c"
echo 'const char *made = "/dev/null";' > "$W/build/gen/made.c"
out=$("$Z" check "$W" 2>&1); rc=$?
check "a source file naming /mnt/SDCARD is said with its file and line: main.c:$line" \
	'[ $rc -eq 0 ] && has "warning: main.c:$line: it names \"/mnt/SDCARD/Roms\": an app reads and writes only the folders zy_dir gives"'
check "and one in src/, by its line; what is under build/ is not looked at" \
	'has "warning: src/maps.c:2: it names \"/proc/self/maps\"" && ! has "made.c"'
out=$("$Z" check --strict "$W" 2>&1); rc=$?
check "--strict refuses it" '[ $rc -eq 1 ] && has "refused: main.c:$line: it names \"/mnt/SDCARD/Roms\""'

# ---- 5. the handhelds' build ----
echo "the handhelds' build, with a stand-in compiler"
: > "$STAND/cc.calls"
out=$(ZYPER_CC=$STAND/cc ZYPER_SYSROOT=$B/sysroot "$Z" build --device "$G" 2>&1); rc=$?
check "the program in bin/aarch64 and libzyper.so.1 in lib/aarch64, as the pack has them" \
	'[ $rc -eq 0 ] && [ -f "$G/build/device/bin/aarch64/lantern-run" ] && [ -f "$G/build/device/lib/aarch64/libzyper.so.1" ] &&
	 [ "$(wc -l < "$STAND/cc.calls" | tr -d " ")" = 2 ]'
[ $rc -eq 0 ] || printf '%s\n' "$out" | sed 's/^/    /'
out=$(sed -n 1p "$STAND/cc.calls")
srcs=1
for f in sdk/src/*.c; do has "$ROOT/$f" || srcs=; done
check "the library: every file of sdk/src, its soname, its versions, the handheld's SDL2" \
	'[ -n "$srcs" ] && has "-shared" && has "-Wl,-soname,libzyper.so.1" && has "-Wl,--version-script=$ROOT/sdk/src/zyper.map" &&
	 has "-I$B/sysroot/usr/include/SDL2" && has "-L$B/sysroot/usr/lib" && has "-o $G/build/device/lib/aarch64/libzyper.so.1" &&
	 has "-lSDL2_ttf -lSDL2 -lpthread -lm"'
out=$(sed -n 2p "$STAND/cc.calls")
# shellcheck disable=SC2016
check "the program: its source, the library beside it, a search path inside the pack" \
	'has "$G/main.c" && has "$G/build/device/lib/aarch64/libzyper.so.1" && has "-o $G/build/device/bin/aarch64/lantern-run" &&
	 has "-Wl,--enable-new-dtags" && has "-Wl,-rpath,\$ORIGIN/../../lib/aarch64"'
# An app with video: on a handheld it needs the system's libzyvideo by its
# soname, whose names come from the list of them and which no pack carries;
# on a computer it is linked with the SDK's own
: > "$STAND/cc.calls"
rm -rf "$B/film"
cp -R "$ROOT/sdk/examples/video" "$B/film"
rm -rf "$B/film/build"
out=$(ZYPER_CC=$STAND/cc ZYPER_SYSROOT=$B/sysroot "$Z" build --device "$B/film" 2>&1); rc=$?
[ $rc -eq 0 ] || printf '%s\n' "$out" | sed 's/^/    /'
out=$(sed -n 2p "$STAND/cc.calls")
last=$(sed -n 3p "$STAND/cc.calls")
check "an app that includes zyper/video.h: linked with the names of libzyvideo.so.1 alone, and the library not in its pack" \
	'[ $rc -eq 0 ] && has "-shared -fPIC -nostdlib -Wl,-soname,libzyvideo.so.1 -Wl,--version-script=$ROOT/sdk/video/zyvideo.map" &&
	 printf "%s\n" "$last" | grep -q "main.c .*/libzyper.so.1 .*/libzyvideo.so.1 " && ! printf "%s\n" "$last" | grep -q -- "-lav" &&
	 [ "$(find "$B/film/build/device" -name "libzyvideo*" | wc -l | tr -d " ")" = 0 ]'
# An app with libraries of its own and with libcurl: the parts compiled by the
# handheld's compiler from the app's folder, then the app and they as one
# object with main for its only name, then the program from that object
: > "$STAND/cc.calls"
: > "$STAND/ar.calls"
: > "$STAND/objcopy.calls"
rm -rf "$B/laden"
cp -R "$G" "$B/laden"
rm -rf "$B/laden/build"
with_parts "$B/laden"
echo '#include <curl/curl.h>' > "$B/laden/net.h"
out=$(ZYPER_CC=$STAND/cc ZYPER_SYSROOT=$B/sysroot "$Z" build --device "$B/laden" 2>&1); rc=$?
check "an app with libcurl and a sysroot without it: said, and not built" '[ $rc -eq 1 ] && has "no libcurl for the handhelds at $B/sysroot/usr/include/curl"'
mkdir -p "$B/sysroot/usr/include/curl" "$B/away"
: > "$B/sysroot/usr/include/curl/curl.h"
: > "$STAND/cc.calls"
out=$(ZYPER_CC=$STAND/cc ZYPER_SYSROOT=$B/sysroot "$Z" build --device "$B/laden" 2>&1); rc=$?
[ $rc -eq 0 ] || printf '%s\n' "$out" | sed 's/^/    /'
out=$(cat "$STAND/cc.calls")
check "a part's file for a handheld: its flags, its folders, its defines, every path from the app's folder" \
	'[ $rc -eq 0 ] && has "-std=gnu11 -O2 -w -Iparts/tally/one -Iparts/tally/api -Iparts/chime -DTALLY_NAME=\"a tally\" -DTALLY_MORE=2 -c -o build/parts/device/tally/two/add.o parts/tally/two/add.c" &&
	 ! has "two/other.c"'
rm -rf "$B/linked" && cp -R "$G" "$B/linked" && rm -rf "$B/linked/build" && mkdir -p "$B/linked/build/device" && ln -s "$B/away" "$B/linked/build/device/bin"
said=$(ZYPER_CC=$STAND/cc ZYPER_SYSROOT=$B/sysroot "$Z" build --device "$B/linked" 2>&1); rc=$?
check "a link where the pack's programs go: not written through" \
	'[ $rc -eq 1 ] && printf "%s\n" "$said" | grep -q "build/device/bin is a link" && [ -z "$(ls "$B/away")" ]'
check "each part one archive, both files of one name in it" \
	'grep -qxF "qc build/parts/device/tally.a build/parts/device/tally/one/add.o build/parts/device/tally/two/add.o" "$STAND/ar.calls" &&
	 grep -qxF "qc build/parts/device/chime.a build/parts/device/chime/chime.o" "$STAND/ar.calls"'
join=$(printf '%s\n' "$out" | grep -n -- " -r -nostdlib " | cut -d: -f1)
last=$(printf '%s\n' "$out" | tail -1)
check "the app and its parts are one object, and main is its only name" \
	'[ "$join" = "$(($(printf "%s\n" "$out" | wc -l) - 1))" ] &&
	 has "-Wl,--start-group $B/laden/build/parts/device/chime.a $B/laden/build/parts/device/tally.a -Wl,--end-group" &&
	 grep -q "^--keep-global-symbol=main .*/app\.o$" "$STAND/objcopy.calls"'
check "and its own files are compiled position independent, which the compiler leaves out beside -r" \
	'printf "%s\n" "$out" | grep -- " -r -nostdlib " | grep -q -- " -fPIE .*main\.c\|main\.c.* -fPIE "'
check "the program is linked from that object, with libcurl" \
	'printf "%s\n" "$last" | grep -q -- "/app\.o .*/libzyper.so.1 .* -lcurl -lSDL2 -lm" && ! printf "%s\n" "$last" | grep -q "main\.c"'
out=$("$Z" check --strict "$G" 2>&1); rc=$?
check "and check takes what was built" '[ $rc -eq 0 ] && has "build/device/programs: OK (2 aarch64 files under bin/ and lib/)"'
rm -rf "$B/linked" && cp -R "$G" "$B/linked" && rm -rf "$B/linked/build" && mkdir -p "$B/linked/build/device" "$B/away" && ln -s "$B/away" "$B/linked/build/device/bin"
out=$(ZYPER_CC=$STAND/cc ZYPER_SYSROOT=$B/sysroot "$Z" build --device "$B/linked" 2>&1); rc=$?
check "a link where the pack's programs go: not written through" '[ $rc -eq 1 ] && has "build/device/bin is a link" && [ -z "$(ls "$B/away")" ]'
rm -rf "$B/linked/build" && mkdir -p "$B/away2" && ln -s "$B/away2" "$B/linked/build"
out=$(ZYPER_CC=$STAND/cc ZYPER_SYSROOT=$B/sysroot "$Z" build --device "$B/linked" 2>&1); rc=$?
check "nor build itself as a link" '[ $rc -eq 1 ] && has "build is a link" && [ -z "$(ls "$B/away2")" ]'
mkdir -p "$B/empty"
out=$(ZYPER_CC=$STAND/cc ZYPER_SYSROOT=$B/empty "$Z" build --device "$G" 2>&1); rc=$?
check "a sysroot with no SDL2 is refused" '[ $rc -eq 1 ] && has "no SDL2 and SDL2_ttf for the handhelds at $B/empty/usr/include/SDL2"'
: > "$STAND/cc.calls"
out=$(ZYPER_DOCKER=an-image ZYPER_DOCKER_ARGS="-v a-volume:/work:ro" ZYPER_CC=/work/bin/cc "$Z" build --device "$G" 2>&1); rc=$?
out=$(cat "$STAND/docker.calls" 2> /dev/null)
check "with ZYPER_DOCKER the build runs in that image: the SDK read only, the app, the compiler's name, the maker's options" \
	'[ $rc -eq 0 ] && has "run --rm" && has "-v $ROOT/sdk:/zyper/sdk:ro -v $G:/zyper/app" && has "-e ZYPER_CC -e ZYPER_SYSROOT" &&
	 has "-v a-volume:/work:ro an-image sh /zyper/sdk/bin/zyper build --device /zyper/app" && [ ! -s "$STAND/cc.calls" ]'

# ---- 6. pack ----
echo "pack"
out=$(ZYPER_CC=$STAND/cc ZYPER_SYSROOT=$B/sysroot "$Z" pack "$G" 2>&1); rc=$?
if has "mksquashfs is not here"; then
	check "with no mksquashfs, pack says how to get it" '[ $rc -eq 1 ] && has "brew install squashfs" && has "sudo apt install squashfs-tools"'
	echo "  skipped: no mksquashfs here, so no pack is made and two are not compared"
else
	check "pack makes build/lantern-run-1.zyper, and says where mksquashfs was" \
		'[ $rc -eq 0 ] && [ -s "$G/build/lantern-run-1.zyper" ] && has "mksquashfs: /" && has "packed $G/build/lantern-run-1.zyper"'
	[ $rc -eq 0 ] || printf '%s\n' "$out" | sed 's/^/    /'
	cp "$G/build/lantern-run-1.zyper" "$B/first.zyper"
	# Again from a folder copied anew, so no file's time is the first's
	rm -rf "$B/again"
	cp -R "$G" "$B/again"
	rm -rf "$B/again/build"
	touch "$B/again/main.c" "$B/again/icon.png" "$B/again/data/level.txt"
	out=$(ZYPER_CC=$STAND/cc ZYPER_SYSROOT=$B/sysroot "$Z" pack "$B/again" 2>&1); rc=$?
	check "a second pack, from a copy of the folder, is the same bytes" '[ $rc -eq 0 ] && cmp -s "$B/first.zyper" "$B/again/build/lantern-run-1.zyper"'
	if command -v unsquashfs > /dev/null 2>&1; then
		out=$("$Z" check --strict "$B/first.zyper" 2>&1); rc=$?
		check "check reads the pack itself, and it passes" '[ $rc -eq 0 ] && has "programs: OK (2 aarch64 files" && has "first.zyper passes"'
		[ $rc -eq 0 ] || printf '%s\n' "$out" | sed 's/^/    /'
	else
		echo "  skipped: no unsquashfs here, so the pack itself is not checked"
	fi
fi
# With the stand-in: what goes in, and how
PACK_ENV="ZYPER_CC=$STAND/cc ZYPER_SYSROOT=$B/sysroot ZYPER_MKSQUASHFS=$STAND/mksquashfs"
chmod 0600 "$G/data/level.txt"
: > "$G/data/.DS_Store"
# shellcheck disable=SC2086
out=$(env $PACK_ENV "$Z" pack "$G" 2>&1); rc=$?
check "pack checks, then packs: build/lantern-run-1.zyper, its size and its SHA-256 said" \
	'[ $rc -eq 0 ] && has "zyper.manifest: OK" && has "mksquashfs: $STAND/mksquashfs (4.6)" && has "packed $G/build/lantern-run-1.zyper: " && has "sha256 "'
[ $rc -eq 0 ] || printf '%s\n' "$out" | sed 's/^/    /'
cat > "$B/want.files" << 'EOF'
drwxr-xr-x .
-rw-r--r-- ./LICENSE
drwxr-xr-x ./bin
drwxr-xr-x ./bin/aarch64
-rwxr-xr-x ./bin/aarch64/lantern-run
drwxr-xr-x ./data
-rw-r--r-- ./data/level.txt
-rw-r--r-- ./icon.png
drwxr-xr-x ./lib
drwxr-xr-x ./lib/aarch64
-rw-r--r-- ./lib/aarch64/libzyper.so.1
drwxr-xr-x ./shots
-rw-r--r-- ./shots/1.png
-rw-r--r-- ./shots/2.png
-rw-r--r-- ./zyper.manifest
EOF
check "what goes in: the manifest, the icon, LICENSE, the program, the library, data and shots, each with a fixed mode; no source, no .DS_Store" \
	'cmp -s "$B/want.files" "$STAND/mksquashfs.files"'
cmp -s "$B/want.files" "$STAND/mksquashfs.files" || diff "$B/want.files" "$STAND/mksquashfs.files" | sed 's/^/    /'
out=$(cat "$STAND/mksquashfs.args")
check "xz, every owner root, no extended attribute, every time 0" \
	'has "-comp xz" && has "-all-root" && has "-no-xattrs" && has "-noappend" && has "-mkfs-time 0 -all-time 0"'
# shellcheck disable=SC2086
out=$(env $PACK_ENV SOURCE_DATE_EPOCH=1700000000 "$Z" pack "$G" 2>&1)
out=$(cat "$STAND/mksquashfs.args")
check "SOURCE_DATE_EPOCH is every time, given as options and not beside them (mksquashfs refuses both)" \
	'has "-mkfs-time 1700000000 -all-time 1700000000" && [ "$(cat "$STAND/mksquashfs.epoch")" = "not set" ]'
# shellcheck disable=SC2086
out=$(env $PACK_ENV FAKE_SQUASH_VERSION=4.3 "$Z" pack "$G" 2>&1); rc=$?
check "a mksquashfs older than 4.4 is refused" '[ $rc -eq 1 ] && has "is squashfs-tools 4.3, and a pack with fixed times needs 4.4 or later"'
rm -f "$STAND/mksquashfs.args"
rm -rf "$W"
cp -R "$G" "$W"
rm -f "$W/build/lantern-run-1.zyper"
python3 "$PYT" png colors40 "$W/icon.png"
# shellcheck disable=SC2086
out=$(env $PACK_ENV "$Z" pack "$W" 2>&1); rc=$?
check "an app that does not pass is not packed" \
	'[ $rc -eq 1 ] && has "No pack made" && [ ! -e "$STAND/mksquashfs.args" ] && [ ! -e "$W/build/lantern-run-1.zyper" ]'
# A build folder that was there before pack ran: another program under the
# app's name, with a library of its own beside it, every file's time years
# after the source's. A pack is this source's build, so none of it goes in.
rm -rf "$W"
cp -R "$G" "$W"
rm -f "$W/build/lantern-run-1.zyper"
# shellcheck disable=SC2016
python3 "$PYT" elf "$W/build/device/bin/aarch64/lantern-run" aarch64 '$ORIGIN/../../lib/aarch64/planted'
python3 "$PYT" elf "$W/build/device/lib/aarch64/libplanted.so.1" aarch64
chmod 0755 "$W/build/device/bin/aarch64/lantern-run"
touch -t 203712310000 "$W/build/device/bin/aarch64/lantern-run" "$W/build/device/lib/aarch64/libplanted.so.1" \
	"$W/build/device/lib/aarch64/libzyper.so.1"
cp "$W/build/device/bin/aarch64/lantern-run" "$B/planted.elf"
# shellcheck disable=SC2016
python3 "$PYT" elf "$B/built-here.elf" aarch64 '$ORIGIN/../../lib/aarch64'
: > "$STAND/cc.calls"
# shellcheck disable=SC2086
out=$(env $PACK_ENV "$Z" pack "$W" 2>&1); rc=$?
check "a build folder that was there, newer than every source file, is not what is packed: pack builds anew" \
	'[ $rc -eq 0 ] && [ "$(wc -l < "$STAND/cc.calls" | tr -d " ")" = 2 ] && has "built $W/build/device/bin/aarch64/lantern-run" &&
	 cmp -s "$W/build/device/bin/aarch64/lantern-run" "$B/built-here.elf" && ! cmp -s "$B/planted.elf" "$B/built-here.elf" &&
	 ! grep -qF "lib/aarch64/planted" "$W/build/lantern-run-1.zyper"'
[ $rc -eq 0 ] || printf '%s\n' "$out" | sed 's/^/    /'
check "and a library the old build had is in neither the build nor the pack" \
	'[ ! -e "$W/build/device/lib/aarch64/libplanted.so.1" ] && ! grep -q libplanted "$STAND/mksquashfs.files" &&
	 grep -q "^-rw-r--r-- ./lib/aarch64/libzyper.so.1$" "$STAND/mksquashfs.files"'
# --no-build: the maker's own word that the build there is the one to pack
cp "$B/planted.elf" "$W/build/device/bin/aarch64/lantern-run"
chmod 0755 "$W/build/device/bin/aarch64/lantern-run"
rm -f "$W/build/lantern-run-1.zyper"
: > "$STAND/cc.calls"
# shellcheck disable=SC2086
out=$(env $PACK_ENV "$Z" pack --no-build "$W" 2>&1); rc=$?
check "--no-build packs the build that is there, says so in words, and runs no compiler" \
	'[ $rc -eq 0 ] && has "not built here: $W/build/device is packed as it is (--no-build)" && [ ! -s "$STAND/cc.calls" ] &&
	 cmp -s "$W/build/device/bin/aarch64/lantern-run" "$B/planted.elf" && grep -qF "lib/aarch64/planted" "$W/build/lantern-run-1.zyper"'
[ $rc -eq 0 ] || printf '%s\n' "$out" | sed 's/^/    /'
rm -rf "$W/build/device"
rm -f "$W/build/lantern-run-1.zyper" "$STAND/mksquashfs.args"
# shellcheck disable=SC2086
out=$(env $PACK_ENV "$Z" pack --no-build "$W" 2>&1); rc=$?
check "--no-build with no build there is refused, and no pack is made" \
	'[ $rc -eq 1 ] && has "--no-build, and there is no build to pack" && [ ! -e "$STAND/mksquashfs.args" ] && [ ! -e "$W/build/lantern-run-1.zyper" ]'
# A build folder that is a link leads out of the app: nothing behind it is
# removed or written
rm -rf "$W/build" "$B/elsewhere"
mkdir -p "$B/elsewhere/device/bin"
echo "somebody's" > "$B/elsewhere/device/bin/keep"
ln -s "$B/elsewhere" "$W/build"
: > "$STAND/cc.calls"
# shellcheck disable=SC2086
out=$(env $PACK_ENV "$Z" pack "$W" 2>&1); rc=$?
check "a build folder that is a link is refused before anything behind it is removed or built" \
	'[ $rc -eq 1 ] && has "build is a link" && [ "$(cat "$B/elsewhere/device/bin/keep")" = "somebody'"'"'s" ] && [ ! -s "$STAND/cc.calls" ] &&
	 [ "$(ls "$B/elsewhere")" = device ]'

# ---- 7. check on a pack ----
echo "check on a pack, with a stand-in for unsquashfs"
# A pack laid out, and its own list as unsquashfs -lln gives one
L=$B/laid
mkdir -p "$L/bin/aarch64" "$L/lib/aarch64"
cp "$G/zyper.manifest" "$G/icon.png" "$G/LICENSE" "$L/"
cp -R "$G/shots" "$L/shots"
cp "$G/build/device/bin/aarch64/lantern-run" "$L/bin/aarch64/"
cp "$G/build/device/lib/aarch64/libzyper.so.1" "$L/lib/aarch64/"
chmod 0755 "$L/bin/aarch64/lantern-run"
(cd "$L" && find . | LC_ALL=C sort | while IFS= read -r f; do
	if [ -d "$f" ]; then size=64; else size=$(wc -c < "$f" | tr -d ' '); fi
	case $f in
	.) path=squashfs-root ;;
	*) path=squashfs-root/${f#./} ;;
	esac
	# shellcheck disable=SC2012 # the mode as ls writes it, which is how unsquashfs does
	printf '%s 0/0 %20s 2026-01-01 00:00 %s\n' "$(ls -ld "$f" | cut -c1-10)" "$size" "$path"
done) > "$B/list.good"
echo "a pack, to the stand-in" > "$B/any.zyper"
UNSQ_ENV="ZYPER_UNSQUASHFS=$STAND/unsquashfs FAKE_ROOT=$L"
rm -f "$STAND/unsquashfs.calls"
# shellcheck disable=SC2086
out=$(env $UNSQ_ENV FAKE_LIST=$B/list.good "$Z" check --strict "$B/any.zyper" 2>&1); rc=$?
check "a pack whose list is files and folders is laid out and passes" \
	'[ $rc -eq 0 ] && has "13 files and folders" && has "programs: OK (2 aarch64 files" && has "any.zyper passes"'
[ $rc -eq 0 ] || printf '%s\n' "$out" | sed 's/^/    /'
check "its size and its list are asked for before it is laid out" \
	'[ "$(sed -n 1p "$STAND/unsquashfs.calls")" = "-s $B/any.zyper" ] && [ "$(sed -n 2p "$STAND/unsquashfs.calls")" = "-lln $B/any.zyper" ] &&
	 sed -n 3p "$STAND/unsquashfs.calls" | grep -q -- " -d "'
# The good list and a line more: refused with $3, and never laid out
listed() {
	{ cat "$B/list.good"; printf '%s\n' "$2"; } > "$B/list.bad"
	rm -f "$STAND/unsquashfs.calls"
	# shellcheck disable=SC2086
	out=$(env $UNSQ_ENV FAKE_LIST=$B/list.bad "$Z" check "$B/any.zyper" 2>&1)
	rc=$?
	if [ $rc -eq 1 ] && printf '%s\n' "$out" | grep -F -- "$3" | grep -q '^refused: ' &&
		! grep -q -- ' -d ' "$STAND/unsquashfs.calls"; then
		ok "$1, and it is not laid out: $(printf '%s\n' "$out" | grep -F -- "$3" | sed -n 1p)"
	else
		bad "$1: not refused with \"$3\" before it is laid out (it ended with $rc)"
		printf '%s\n' "$out" | sed 's/^/    /'
	fi
}
listed "a pack with a setuid file" "-rwsr-xr-x 0/0                    2 2026-01-01 00:00 squashfs-root/bin/aarch64/tool" \
	"bin/aarch64/tool: it has the setuid or setgid bit"
listed "a pack with a setgid file" "-rw-r-Sr-- 0/0                    2 2026-01-01 00:00 squashfs-root/data/x" \
	"data/x: it has the setuid or setgid bit"
listed "a pack with a link" "lrwxrwxrwx 0/0                   10 2026-01-01 00:00 squashfs-root/data/hosts -> /etc/hosts" \
	"data/hosts: it is a link: a pack holds files and folders alone"
listed "a pack with a device" "crw-r--r-- 0/0                1,  3 2026-01-01 00:00 squashfs-root/data/null" \
	"data/null: it is a device: a pack holds files and folders alone"
listed "a pack with a fifo" "prw-r--r-- 0/0                    0 2026-01-01 00:00 squashfs-root/data/pipe" \
	"data/pipe: it is a fifo: a pack holds files and folders alone"
listed "a pack with a socket" "srwxr-xr-x 0/0                    0 2026-01-01 00:00 squashfs-root/data/sock" \
	"data/sock: it is a socket: a pack holds files and folders alone"
listed "a pack of 1 GB once laid out" "-rw-r--r-- 0/0           1000000000 2026-01-01 00:00 squashfs-root/data/zeros" \
	"bytes together once laid out, and 1000000000 is the most"
listed "a pack whose list has a line that is no entry" "squashfs-root/and-a-name-broken-over-two-lines" \
	"its list of what it holds cannot be read"
rm -f "$STAND/unsquashfs.calls"
# shellcheck disable=SC2086
out=$(env $UNSQ_ENV FAKE_LIST=$B/list.good FAKE_COMP=gzip "$Z" check "$B/any.zyper" 2>&1); rc=$?
check "a pack that is not compressed with xz is refused" '[ $rc -eq 1 ] && has "refused: any.zyper: it is not compressed with xz"'
# 100 MB and a byte, of which the card holds the last one alone
dd if=/dev/zero of="$B/big.zyper" bs=1 count=1 seek=100000000 2> /dev/null
rm -f "$STAND/unsquashfs.calls"
# shellcheck disable=SC2086
out=$(env $UNSQ_ENV FAKE_LIST=$B/list.good "$Z" check "$B/big.zyper" 2>&1); rc=$?
check "a pack over 100 MB is refused by its size, before unsquashfs is run at all" \
	'[ $rc -eq 1 ] && has "refused: size: the pack is 100000001 bytes, and a pack is 100 MB at most" && [ ! -e "$STAND/unsquashfs.calls" ]'
rm -f "$B/big.zyper"

if command -v mksquashfs > /dev/null 2>&1 && command -v unsquashfs > /dev/null 2>&1; then
	echo "check on packs made here with mksquashfs"
	# The pack laid out, $2 run in a copy of it, packed as it then is:
	# zyper check refuses it with $3
	packed() {
		rm -rf "$B/real" "$B/real.zyper"
		cp -R "$L" "$B/real"
		(cd "$B/real" && eval "$2") || { bad "$1: the check's own step failed"; return; }
		mksquashfs "$B/real" "$B/real.zyper" -comp xz -all-root -noappend -no-progress > "$B/real.log" 2>&1 ||
			{ bad "$1: mksquashfs made no pack: $(cat "$B/real.log")"; return; }
		out=$("$Z" check "$B/real.zyper" 2>&1)
		rc=$?
		if [ -z "$3" ] && [ $rc -eq 0 ]; then
			ok "$1"
		elif [ -n "$3" ] && [ $rc -eq 1 ] && printf '%s\n' "$out" | grep -F -- "$3" | grep -q '^refused: '; then
			ok "$1: $(printf '%s\n' "$out" | grep -F -- "$3" | sed -n 1p)"
		else
			bad "$1: it ended with $rc"
			printf '%s\n' "$out" | sed 's/^/    /'
		fi
	}
	packed "the pack as it is passes" 'true' ""
	packed "a setuid program, which laying the pack out as a plain user would hide" 'chmod 4755 bin/aarch64/lantern-run' \
		"bin/aarch64/lantern-run: it has the setuid or setgid bit"
	packed "a link to a file of this computer" 'mkdir data && ln -s /etc/hosts data/hosts' "data/hosts: it is a link"
	packed "a fifo" 'mkdir data && mkfifo data/pipe' "data/pipe: it is a fifo"
	packed "a file of 1 GB of zeros, a few KB packed" 'mkdir data && dd if=/dev/zero of=data/zeros bs=1 count=1 seek=999999999 2> /dev/null' \
		"bytes together once laid out, and 1000000000 is the most"
	rm -rf "$B/real" "$B/real.zyper"
else
	echo "  skipped: no mksquashfs and unsquashfs here, so no pack with a setuid file, a link or 1 GB of zeros is made"
fi

# ---- 8. push ----
echo "push, against a stand-in for ssh"
P=$B/pushed
cp -R "$G" "$P"
rm -rf "$P/build"
printf 'asks rumble When it lands\nasks internet For the scores\nfolder Books\n' >> "$P/zyper.manifest"
PUSH_ENV="$PACK_ENV ZYPER_ZYAPP=$STAND/zyapp"
card=$B/card
mkdir -p "$card"
rm -f "$STAND/ssh.calls" "$STAND/zyapp.calls"
# shellcheck disable=SC2086
out=$(env $PUSH_ENV ZYPER_CARD=$card "$Z" push --host 192.0.2.7 "$P" 2>&1); rc=$?
check "push packs the app and signs in as root at the address given, once" \
	'[ $rc -eq 0 ] && has "packed $P/build/lantern-run-1.zyper" && has "the handheld at 192.0.2.7" &&
	 [ "$(cat "$STAND/ssh.calls")" = "[-T][-o][ConnectTimeout=8][root@192.0.2.7]" ]'
[ $rc -eq 0 ] || printf '%s\n' "$out" | sed 's/^/    /'
check "the pack is the card's Apps/lantern-run/app.zyper, whole, with no .part left" \
	'cmp -s "$P/build/lantern-run-1.zyper" "$card/Apps/lantern-run/app.zyper" && [ ! -e "$card/Apps/lantern-run/app.zyper.part" ]'
check "the handheld's zyapp extract was run on it, into its folder, which was there" \
	'[ "$(cat "$STAND/zyapp.calls")" = "extract $card/Apps/lantern-run/app.zyper $card/Apps/lantern-run" ] &&
	 [ -f "$card/Apps/lantern-run/zyper.manifest" ] && [ -f "$card/Apps/lantern-run/icon.png" ]'
check "allowed holds everything the manifest asks for, one word a line, and the app is marked as from the card" \
	'[ "$(cat "$card/Apps/lantern-run/allowed")" = "$(printf "rumble\ninternet\nfolder")" ] &&
	 [ "$(wc -l < "$card/Apps/lantern-run/allowed" | tr -d " ")" = 3 ] && [ -f "$card/Apps/lantern-run/from-card" ] &&
	 [ ! -s "$card/Apps/lantern-run/from-card" ] && [ ! -e "$card/Apps/lantern-run/allowed.part" ]'
check "and it says how to open it" 'has "pushed lantern-run build 1: $card/Apps/lantern-run/app.zyper" && has "the Apps shelf, Lantern Run"'
rm -f "$STAND/ssh.calls"
# shellcheck disable=SC2086
out=$(env $PUSH_ENV ZYPER_CARD=$card ZYPER_HOST=192.0.2.9 ZYPER_PORT=2222 ZYPER_KEY=$B/key "$Z" push "$P" 2>&1); rc=$?
check "ZYPER_HOST, ZYPER_PORT and ZYPER_KEY name the handheld, its port and the key" \
	'[ $rc -eq 0 ] && [ "$(cat "$STAND/ssh.calls")" = "[-T][-o][ConnectTimeout=8][-p][2222][-i][$B/key][root@192.0.2.9]" ]'
rm -f "$STAND/ssh.calls"
# shellcheck disable=SC2086
out=$(env $PUSH_ENV ZYPER_CARD=$card FAKE_CABLE=10.42.7.2 "$Z" push "$P" 2>&1); rc=$?
check "with no address, the handheld on the USB cable (tools/cable-host): 10.42.7.1" \
	'[ $rc -eq 0 ] && [ "$(cat "$STAND/ssh.calls")" = "[-T][-o][ConnectTimeout=8][root@10.42.7.1]" ]'
rm -f "$STAND/ssh.calls"
# shellcheck disable=SC2086
out=$(env $PUSH_ENV ZYPER_CARD=$card "$Z" push "$P" 2>&1); rc=$?
check "and with none on a cable, it says so and reaches nothing" \
	'[ $rc -eq 1 ] && has "no handheld on a USB cable here" && [ ! -e "$STAND/ssh.calls" ]'
# shellcheck disable=SC2086
out=$(env $PUSH_ENV ZYPER_CARD=$card "$Z" push --host "-oProxyCommand=x" "$P" 2>&1); rc=$?
check "an address that is an option is refused, and nothing is reached" '[ $rc -eq 1 ] && has "is no address" && [ ! -e "$STAND/ssh.calls" ]'
mkdir -p "$B/card2"
# This computer has no /usr/lib/zyperos/zyapp: it is a handheld whose
# system does not run apps
# shellcheck disable=SC2086
out=$(env $PACK_ENV ZYPER_CARD=$B/card2 "$Z" push --host 192.0.2.7 "$P" 2>&1); rc=$?
check "a handheld whose system has no /usr/lib/zyperos/zyapp is refused in words, with nothing copied" \
	'[ $rc -eq 1 ] && has "has no /usr/lib/zyperos/zyapp: its ZyperOS does not run apps yet. Nothing was copied" && [ -z "$(ls -A "$B/card2")" ]'
# shellcheck disable=SC2086
out=$(env $PUSH_ENV ZYPER_CARD=$B/no-card "$Z" push --host 192.0.2.7 "$P" 2>&1); rc=$?
check "a handheld with no card is said" '[ $rc -eq 1 ] && has "has no card at $B/no-card"'
# shellcheck disable=SC2086
out=$(env $PUSH_ENV ZYPER_CARD=$B/card2 FAKE_SSH_CUT=1 "$Z" push --host 192.0.2.7 "$P" 2>&1); rc=$?
check "a copy cut short installs nothing: no app.zyper, no .part" \
	'[ $rc -eq 1 ] && has "did not arrive whole" && [ ! -e "$B/card2/Apps/lantern-run/app.zyper" ] && [ ! -e "$B/card2/Apps/lantern-run/app.zyper.part" ]'
# shellcheck disable=SC2086
out=$(env $PUSH_ENV ZYPER_CARD=$B/card2 FAKE_ZYAPP_RC=125 "$Z" push --host 192.0.2.7 "$P" 2>&1); rc=$?
check "a pack the handheld's zyapp refuses (125) is said, with its words" \
	'[ $rc -eq 1 ] && has "a stand-in'"'"'s refusal" && has "the handheld'"'"'s zyapp refused the pack"'
# shellcheck disable=SC2086
out=$(env $PUSH_ENV ZYPER_CARD=$B/card2 FAKE_ZYAPP_RC=1 "$Z" push --host 192.0.2.7 "$P" 2>&1); rc=$?
check "and a zyapp that ends any other way is told apart" '[ $rc -eq 1 ] && has "the handheld'"'"'s zyapp failed on the pack"'
# shellcheck disable=SC2086
out=$(env $PUSH_ENV ZYPER_CARD=$card FAKE_SSH_RC=255 "$Z" push --host 192.0.2.7 "$P" 2>&1); rc=$?
check "no answer by ssh is said, with what to look at" '[ $rc -eq 1 ] && has "no answer from 192.0.2.7 by ssh: is Developer Mode on, and the cable in?"'
# A pack file, read through the stand-in for unsquashfs
mkdir -p "$B/card3"
rm -f "$STAND/ssh.calls"
# shellcheck disable=SC2086
out=$(env $PUSH_ENV $UNSQ_ENV FAKE_LIST=$B/list.good ZYPER_CARD=$B/card3 "$Z" push --host 192.0.2.7 "$B/any.zyper" 2>&1); rc=$?
check "a pack is pushed as it is, its app read from its own manifest; one that asks for nothing has an empty allowed" \
	'[ $rc -eq 0 ] && cmp -s "$B/any.zyper" "$B/card3/Apps/lantern-run/app.zyper" && [ -f "$B/card3/Apps/lantern-run/allowed" ] &&
	 [ ! -s "$B/card3/Apps/lantern-run/allowed" ]'
[ $rc -eq 0 ] || printf '%s\n' "$out" | sed 's/^/    /'
rm -f "$STAND/ssh.calls"
# shellcheck disable=SC2086
out=$(env $PUSH_ENV $UNSQ_ENV FAKE_LIST=$B/list.bad ZYPER_CARD=$B/card3 "$Z" push --host 192.0.2.7 "$B/any.zyper" 2>&1); rc=$?
check "a pack whose list is refused is not pushed, and nothing is reached" \
	'[ $rc -eq 1 ] && has "does not pass, and is not pushed" && [ ! -e "$STAND/ssh.calls" ]'
if [ -s "$B/first.zyper" ] && command -v unsquashfs > /dev/null 2>&1; then
	rm -rf "$B/card4"
	mkdir -p "$B/card4"
	# shellcheck disable=SC2086
	out=$(env $PUSH_ENV ZYPER_CARD=$B/card4 "$Z" push --host 192.0.2.7 "$B/first.zyper" 2>&1); rc=$?
	check "and a pack made by mksquashfs, read by unsquashfs" \
		'[ $rc -eq 0 ] && cmp -s "$B/first.zyper" "$B/card4/Apps/lantern-run/app.zyper"'
	[ $rc -eq 0 ] || printf '%s\n' "$out" | sed 's/^/    /'
else
	echo "  skipped: no mksquashfs and unsquashfs here, so no pack made here is pushed"
fi

# push --simulator: the Simulator's VMs as tools/qemu-run.sh keeps them (a
# folder a name, the port of its SSH, QEMU's process), here one that runs
# (this check's own process stands for QEMU), one that ended, and the key
echo "push --simulator, against stand-ins for the Simulator's folder, ssh and px2-open"
SIMH=$B/qemu-home
rm -rf "${B:?}/qemu-home" "${B:?}/card5"
mkdir -p "$SIMH/one" "$SIMH/ended" "$SIMH/ssh" "$SIMH/image" "$B/card5"
echo 2201 > "$SIMH/one/ssh.port"
echo $$ > "$SIMH/one/qemu.pid"
sleep 0 &
gone=$!
wait $gone
echo 2299 > "$SIMH/ended/ssh.port"
echo $gone > "$SIMH/ended/qemu.pid"
: > "$SIMH/ssh/zyperos_qemu"
SIM_ARGS="[-T][-o][ConnectTimeout=8][-p][2201][-i][$SIMH/ssh/zyperos_qemu][-o][BatchMode=yes][-o][StrictHostKeyChecking=no][-o][UserKnownHostsFile=/dev/null][-o][LogLevel=ERROR][root@127.0.0.1]"
SIM_ENV="$PUSH_ENV ZYPEROS_QEMU_HOME=$SIMH ZYPER_CARD=$B/card5"
rm -f "$STAND/ssh.calls" "$STAND/open.calls" "$STAND/open.left"
mkdir -p "$B/card5/Apps/lantern-run"
echo "a line of the start before" > "$B/card5/Apps/lantern-run/log.txt"
# shellcheck disable=SC2086
out=$(env $SIM_ENV ZYPER_HOST=192.0.2.9 ZYPER_PORT=2222 "$Z" push --simulator "$P" 2>&1); rc=$?
check "it finds the one Simulator that runs, and signs in at this computer's own address, its port, with its key: no cable, no ZYPER_HOST" \
	'[ $rc -eq 0 ] && has "the Simulator one, at 127.0.0.1 port 2201" && [ "$(sed -n 1p "$STAND/ssh.calls")" = "$SIM_ARGS" ] &&
	 [ "$(sed -n 2p "$STAND/ssh.calls")" = "$SIM_ARGS" ] && [ "$(wc -l < "$STAND/ssh.calls" | tr -d " ")" = 2 ]'
[ $rc -eq 0 ] || printf '%s\n' "$out" | sed 's/^/    /'
check "the pack is installed there as on a handheld" \
	'cmp -s "$P/build/lantern-run-1.zyper" "$B/card5/Apps/lantern-run/app.zyper" && [ -f "$B/card5/Apps/lantern-run/allowed" ]'
check "then the app is started as A on the shelf starts it (px2-open), and asked about until it has ended" \
	'[ "$(sed -n 1p "$STAND/open.calls")" = "--wait-running 30 $B/card5/Apps/lantern-run" ] && [ "$(grep -c "^--status" "$STAND/open.calls")" = 3 ]'
check "what it wrote in this start is shown, and not the start before" \
	'has "hello from the app" && ! has "a line of the start before" && has "lantern-run ended"'
rm -f "$STAND/ssh.calls" "$STAND/open.calls"
# shellcheck disable=SC2086
out=$(env $SIM_ENV FAKE_OPEN_RC=1 "$Z" push --simulator=one "$P" 2>&1); rc=$?
check "a Simulator that does not start it: said, with what px2-open said" \
	'[ $rc -eq 1 ] && has "a stand-in" && has "the Simulator did not start it"'
rm -f "$STAND/ssh.calls"
# shellcheck disable=SC2086
out=$(env $SIM_ENV ZYPER_ZYAPP=$B/no-zyapp "$Z" push --simulator "$P" 2>&1); rc=$?
check "a Simulator whose system runs no apps: nothing copied, and it says which image it needs" \
	'[ $rc -eq 1 ] && has "does not run apps" && has "tools/qemu-run.sh fetch" && [ "$(wc -l < "$STAND/ssh.calls" | tr -d " ")" = 1 ]'
rm -f "$STAND/ssh.calls"
# shellcheck disable=SC2086
out=$(env $SIM_ENV "$Z" push --simulator=ended "$P" 2>&1); rc=$?
check "a Simulator that ended is not one that runs: by its name, refused, with the ones that run" \
	'[ $rc -eq 1 ] && has "no Simulator named ended runs here (running: one)" && [ ! -e "$STAND/ssh.calls" ]'
mkdir -p "$SIMH/two"
echo 2202 > "$SIMH/two/ssh.port"
echo $$ > "$SIMH/two/qemu.pid"
# shellcheck disable=SC2086
out=$(env $SIM_ENV "$Z" push --simulator "$P" 2>&1); rc=$?
check "two that run: it asks which, and reaches neither" \
	'[ $rc -eq 1 ] && has "more than one Simulator runs here: one two" && has "--simulator=NAME" && [ ! -e "$STAND/ssh.calls" ]'
# shellcheck disable=SC2086
out=$(env $SIM_ENV "$Z" push --simulator=two "$P" 2>&1); rc=$?
check "and by its name the second one, at its own port" '[ $rc -eq 0 ] && has "the Simulator two, at 127.0.0.1 port 2202"'
rm -f "$STAND/ssh.calls"
# shellcheck disable=SC2086
out=$(env $PUSH_ENV ZYPEROS_QEMU_HOME=$B/no-such-home ZYPER_CARD=$B/card5 "$Z" push --simulator "$P" 2>&1); rc=$?
check "none that runs: said, with how to start one" '[ $rc -eq 1 ] && has "no Simulator runs here" && [ ! -e "$STAND/ssh.calls" ]'
# Where the folder is with nothing said: each system's own, as tools/qemu-run.sh has it
if [ "$(uname -s)" = Darwin ]; then own=$B/home/Library/Caches/zyperos-qemu; else own=$B/home/.cache/zyperos-qemu; fi
rm -rf "${B:?}/home"
mkdir -p "$own/mine" "$own/ssh"
echo 2203 > "$own/mine/ssh.port"
echo $$ > "$own/mine/qemu.pid"
: > "$own/ssh/zyperos_qemu"
# shellcheck disable=SC2086
out=$(env -u ZYPEROS_QEMU_HOME -u XDG_CACHE_HOME $PUSH_ENV HOME=$B/home ZYPER_CARD=$B/card5 "$Z" push --simulator "$P" 2>&1); rc=$?
check "with no folder named, this system's own (${own#"$B"/home/})" '[ $rc -eq 0 ] && has "the Simulator mine, at 127.0.0.1 port 2203"'
grep -q '^STATE_HOME=${ZYPEROS_QEMU_HOME:-$CACHE_HOME/zyperos-qemu}$' tools/qemu-run.sh &&
	grep -q '^	CACHE_HOME=$HOME/Library/Caches$' tools/qemu-run.sh && grep -q '^	CACHE_HOME=${XDG_CACHE_HOME:-$HOME/.cache}$' tools/qemu-run.sh &&
	grep -q '$STATE_HOME/ssh/zyperos_qemu' tools/qemu-run.sh &&
	ok "  ...which is where tools/qemu-run.sh keeps its VMs and their key" ||
	bad "tools/qemu-run.sh keeps its VMs or their key elsewhere than zyper push --simulator looks"
wrong=0
for args in "push --simulator=" "push --simulator=../x" "push --simulator=a/b"; do
	# shellcheck disable=SC2086
	"$Z" $args > /dev/null 2>&1
	[ $? -eq 2 ] || { wrong=$((wrong + 1)); echo "       'zyper $args' is not refused with 2"; }
done
check "a name that is no name is refused with 2" '[ $wrong -eq 0 ]'

[ $fails = 0 ] || echo "sdk-zyper: $fails failed"
[ $fails = 0 ]
