#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-pmmod: ZyperOS's mod file for PortMaster
# (res/portmaster/mod_ZyperOS.txt) keeps PortMaster's own
# pm_platform_helper, which closes PortMaster's message before the game.
#
# A port script sources control.txt (and PortMaster's funcs.txt with it),
# then mod_ZyperOS.txt, puts up a message with pm_message on a first start
# ("Extracting game data..."), and calls pm_platform_helper just before its
# game. funcs.txt's closes the message's window there (PortMasterDialogExit
# in PortMaster 2026.06.23-0015, pm_message_close too since 2026.10). The
# mod file's empty one in its place (1.0.0 to 1.1.2) left the window open
# under the game, the two drawing on the panel in turns: on the Brick the
# message flashed over the title of each port's first start.
#
# Each case runs the port scripts' own order in bash, over a funcs.txt shaped
# as each PortMaster's (its pm_platform_helper and the calls it makes, which
# say what they did), with the mod file under test: funcs.txt's helper must
# run, and close the window; with a PortMaster whose funcs.txt has none
# (before 2025-10-25) the helper must still be there, do nothing and return
# 0. The 1.1.2 mod file is run too, and must fail the first two.
set -u
cd "$(dirname "$0")/.."
MOD=res/portmaster/mod_ZyperOS.txt
command -v bash > /dev/null || { echo "check-pmmod: bash is needed (the ports' shell)"; exit 1; }
[ -f "$MOD" ] || { echo "check-pmmod: no $MOD"; exit 1; }

T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
fails=0
ok() { echo "  ok   $1"; }
fail() { echo "  FAIL $1"; fails=$((fails + 1)); }

# PortMaster 2026.06.23-0015 (PM_FUNCS_VERSION 3): pugwash's fifo, closed
# when the pipe is there
cat > "$T/funcs-3.txt" << 'EOF'
PM_PIPE="$PMT/pm_input"
PortMasterDialogExit() { echo "dialog closed"; rm -f "$PM_PIPE"; }
pm_message() { echo "$1"; : > "$PM_PIPE"; }
pm_platform_helper() {
    if [ -e "$PM_PIPE" ]; then
        PortMasterDialogExit
    fi
    printf ""
}
EOF
# PortMaster-GUI main since 2026.10 (PM_FUNCS_VERSION 6): portmsg, closed by
# pm_message_close, and pugwash's fifo as before
cat > "$T/funcs-6.txt" << 'EOF'
PM_PIPE="$PMT/pm_input"
PM_MSG_PID=""
pm_message_close() { [ -n "$PM_MSG_PID" ] && echo "portmsg closed"; PM_MSG_PID=""; }
PortMasterDialogExit() { echo "dialog closed"; rm -f "$PM_PIPE"; }
pm_message() { echo "$1"; PM_MSG_PID=4242; }
pm_platform_helper() {
    pm_message_close
    if [ -e "$PM_PIPE" ]; then
        PortMasterDialogExit
    fi
    printf ""
}
EOF
# Before PortMaster-GUI bfa72ee9 (2025-10-25): pm_message only prints, and
# there is no pm_platform_helper
cat > "$T/funcs-old.txt" << 'EOF'
pm_message() { echo "$1"; }
EOF
# 1.1.2's mod file, the empty helper in funcs.txt's place
cat > "$T/mod-112.txt" << 'EOF'
pm_platform_helper() {
  printf ""
}
EOF

# run FUNCS MOD: a port's first start, as its script does it; the helper's
# output, then its status
run() {
	rm -f "$T/pm_input"
	PMT=$T bash -c '
		source "$1"
		[ -f "$2" ] && source "$2"
		pm_message "Extracting game data, this can take a few minutes..." > /dev/null
		pm_platform_helper "$PMT/game.aarch64"
		echo "rc=$?"' run "$1" "$2" 2>&1
}

# case NAME FUNCS MOD WANT: the helper's output is WANT, word for word
case_is() {
	out=$(run "$3" "$4")
	if [ "$out" = "$5" ]; then
		[ "$1" = ok ] && ok "$2" || fail "$2: passed, and it must not"
	else
		[ "$1" = ok ] && fail "$2: $(printf '%s' "$out" | tr '\n' ' ')" || ok "$2"
	fi
}

echo "check-pmmod: $MOD over PortMaster's funcs.txt"
case_is ok "PortMaster 2026.06.23-0015: its helper closes the message's window" \
	"$T/funcs-3.txt" "$MOD" "dialog closed
rc=0"
case_is ok "PortMaster since 2026.10: its helper closes portmsg and the window" \
	"$T/funcs-6.txt" "$MOD" "portmsg closed
rc=0"
case_is ok "a PortMaster before 2025-10-25: a helper that does nothing, rc 0" \
	"$T/funcs-old.txt" "$MOD" "rc=0"
case_is bad "1.1.2's mod file over 2026.06.23-0015: the window left open, fails" \
	"$T/funcs-3.txt" "$T/mod-112.txt" "dialog closed
rc=0"
case_is bad "1.1.2's mod file over 2026.10: portmsg left open, fails" \
	"$T/funcs-6.txt" "$T/mod-112.txt" "portmsg closed
rc=0"

[ "$fails" -eq 0 ] && { echo "check-pmmod: ok"; exit 0; }
echo "check-pmmod: $fails failure(s)"
exit 1
