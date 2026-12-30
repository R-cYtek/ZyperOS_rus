#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Host-only check of the actual driver functions on both sides of patch 045.
# They are kept whole in the patch, so the check needs no kernel tree.
set -eu
cd "$(dirname "$0")/.."
P=plastron/buildroot/board/px2/patches/linux/2-rk3326-045-dwc2-vbus-off-once-the-role-is-device.patch
T=$(mktemp -d)
on_exit() {
	exit_rc=$?
	rm -rf "$T"
	[ "$exit_rc" != 0 ] || [ "${DONE-}" = 1 ] || { echo "$0: stopped before its end" >&2; exit_rc=1; }
	exit "$exit_rc"
}
trap on_exit EXIT
# The whole-function hunks are inside files. GNU patch can interpret
# unequal context as an anchor at the start or end of a file. The host
# extraction below would still compile those rejected hunks.
awk '
	function check() {
		if (hunk && lead != tail) {
			print "dwc2-vbus-check: unequal context at patch line " hunk " (" lead " before, " tail " after)"
			bad = 1
		}
	}
	/^diff / { check(); hunk = 0; next }
	/^@@ / { check(); hunk = NR; lead = tail = changed = 0; next }
	hunk && /^ / { if (!changed) lead++; tail++; next }
	hunk && /^[+-]/ { changed = 1; tail = 0 }
	END { check(); exit bad }
' "$P" >&2
for v in new old; do
	mkdir "$T/$v"
	[ $v = new ] && away=- || away=+
	awk -v away="$away" '/^diff /{on = 0} /^@@ /{on = 1; next} on && substr($0, 1, 1) != away {print substr($0, 2)}' \
		"$P" > "$T/$v/side.c"
	# Keep the helpers ahead of their users regardless of file order.
	{
		sed -n '/^int dwc2_vbus_supply_exit_locked(.*)$/,/^}/p' "$T/$v/side.c"
		sed -n -E '/^static (int|bool) dwc2_(vbus_supply_(init|exit)(_locked)?|role_device)\(/,/^}/p' "$T/$v/side.c"
		sed -n '/^static int dwc2_drd_role_sw_set(/,/^}/p' "$T/$v/side.c"
		sed -n '/^static int _dwc2_hcd_start(.*)$/,/^}/p' "$T/$v/side.c"
		sed -n '/^static int _dwc2_hcd_resume(/,/^}/p' "$T/$v/side.c"
	} > "$T/$v/driver.h"
	${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -O1 -pthread -I"$T/$v" -o "$T/$v/check" tools/dwc2-vbus-check.c
done
"$T/new/check"
if "$T/old/check" > "$T/old/out"; then
	echo "dwc2-vbus-check: the driver without the patch passes too: this check sees nothing" >&2
	exit 1
fi
cat > "$T/expected" <<'EOF'
FAIL the hub's resume left a device's 5 V on
FAIL the 5 V on their way on stayed on in a device
FAIL host reinit without spinlock
FAIL host register written in device mode
FAIL resume lost the role interrupt
FAIL device still powered before interrupt delivery
FAIL stale A ID powered a forced device
FAIL powered before host mode
FAIL failed disable did not stop the role switch
FAIL NONE retained host power
FAIL valid session hid a mode change
EOF
diff -u "$T/expected" "$T/old/out"
echo "dwc2-vbus-check: ok (unpatched driver fails 11 regression checks)"
DONE=1
