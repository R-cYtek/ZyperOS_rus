#!/bin/sh
# The card script's half of the device's late work (sd/zyperos/launch.sh): its own lines, taken from the script,
# with a stand-in device_late and a stand-in launcher's word. device_late runs once, only when the word comes,
# its output goes to the log, and the FIFO is gone after it.
set -u
cd "$(dirname "$0")/.."
T=$(mktemp -d "${TMPDIR:-/tmp}/latehook.XXXXXX") || exit 1
trap 'rm -rf "$T"' EXIT
fails=0
ck() { if [ "$1" = "$2" ]; then :; else echo "  FAIL $3 (got '$1', want '$2')"; fails=$((fails + 1)); fi; }
# The lines of launch.sh, from LATE= to the job's line, with the FIFO's place in the test's folder
LINES=$(sed -n '/^LATE=\/run\/zyperos-late$/,/^mkfifo "\$LATE"/p' sd/zyperos/launch.sh)
ck "$(printf '%s\n' "$LINES" | wc -l | tr -d ' ')" 3 "launch.sh has the three lines of the hook"
LINES=$(printf '%s\n' "$LINES" | sed "s|^LATE=.*|LATE=$T/late|")
grep -q '^device_late() { :; }' sd/zyperos/launch.sh; ck $? 0 "launch.sh has device_late's default, nothing"
LOG=$T/log; : > "$LOG"
device_late() { echo "the device's late work ran"; echo ran >> "$T/ran"; }
eval "$LINES"
sleep 1
ck "$(cat "$T/ran" 2> /dev/null | wc -l | tr -d ' ')" 0 "nothing runs before the launcher's word"
[ -p "$T/late" ]; ck $? 0 "the FIFO is there, and the job waits on it"
echo 1 > "$T/late"          # the launcher's word (src/latework.h, latework_hook_start)
i=0; while [ ! -s "$T/ran" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
wait
ck "$(cat "$T/ran" 2> /dev/null | wc -l | tr -d ' ')" 1 "device_late ran once after the word"
ck "$(grep -c "the device's late work ran" "$LOG")" 1 "and its output is in the log"
[ -e "$T/late" ]; ck $? 1 "the FIFO is gone after it"
if [ $fails -gt 0 ]; then echo "FAIL: $fails of the device's late hook in launch.sh"; exit 1; fi
echo "ok: launch.sh runs device_late once, on the launcher's word"
