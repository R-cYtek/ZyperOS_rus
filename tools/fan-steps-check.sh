#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The TrimUI Smart Pro S's fan near one of its steps (Board 476: bursts on
# the charger). Its device tree's active trips, by the rule its kernel patch
# puts in step_wise, taken out of the patch: Linux 5.15's own step_wise never
# reads a trip's hysteresis, so the tree's value and the patch are one thing.
# Host compiler only, no kernel.
#
#   tools/fan-steps-check.sh
set -eu
cd "$(dirname "$0")/.."
DTS=plastron/buildroot/board/smartpros/dts/sun55iw3p1-trimui-smartpros.dts
PATCH=plastron/buildroot/board/smartpros/linux/patches/0011-thermal-step_wise-lets-a-trip-go-its-hysteresis-lower.patch
T=$(mktemp -d)
# Ends 1 unless it reached DONE=1, also where bash 3.2 ends 0 (tools/exit-trap-check.py)
on_exit() {
	exit_rc=$?
	rm -rf "$T"
	[ "$exit_rc" != 0 ] || [ "${DONE-}" = 1 ] || { echo "$0: stopped before its end" >&2; exit_rc=1; }
	exit "$exit_rc"
}
trap on_exit EXIT
hyst=$(sed -n 's/^#define FAN_TRIP(z, t).*hysteresis = <\([0-9]*\)>.*/\1/p' "$DTS")
trips=$(sed -n '/^#define FAN_TRIPS(z)/,/[^\\]$/p' "$DTS" | grep -o 'FAN_TRIP(z, [0-9]*)' | sed 's/.*, \([0-9]*\))/\1,/' | tr -d '\n')
[ -n "$hyst" ] && [ -n "$trips" ] || { echo "fan-steps-check: no fan trips in $DTS" >&2; exit 1; }
if [ -f "$PATCH" ]; then
	sed -n '/^+static bool step_wise_throttled(/,/^+}/s/^+//p' "$PATCH" > "$T/rule.h"
	# The rule is what sets each trip, with the tree's hysteresis and whether its cooling is on
	for l in 'tz->ops->get_trip_hyst(tz, trip, &hyst);' \
		'throttle = step_wise_throttled(tz->temperature, trip_temp, hyst,' \
		'old_target != THERMAL_NO_TARGET);'; do
		grep -qF "$l" "$PATCH" || { echo "  FAIL the patch no longer has: $l"; exit 1; }
	done
else
	# Linux 5.15's own
	echo 'static bool step_wise_throttled(int temp, int trip_temp, int hyst, bool on) { (void)hyst; (void)on; return temp >= trip_temp; }' > "$T/rule.h"
fi
cat > "$T/check.c" <<EOF
#include <stdbool.h>
#include <stdio.h>
#include "rule.h"
#define HYST $hyst
static const int trips[] = { $trips };
EOF
cat >> "$T/check.c" <<'EOF'
#define N ((int)(sizeof trips / sizeof trips[0]))
static int fails;
static void ok(bool good, const char *what, int c, int n)
{
	printf(good ? "  ok   " : "  FAIL ");
	printf(what, c, n);
	printf("\n");
	fails += !good;
}
int main(void)
{
	int i, s, t;

	ok(N == 10, "the tree has the fan's trips from %d C: %d of them", trips[0], N);
	for (i = 0; i < N; i++) {
		int mc = trips[i] * 1000, starts = 0, first = -1;
		unsigned rnd = 1;
		bool on = false;

		for (t = mc - 5000; t <= mc && first < 0; t += 100)
			if (step_wise_throttled(t, mc, HYST, false))
				first = t;
		for (s = 0; s < 3600; s++) {
			bool now;

			rnd = rnd * 1103515245u + 12345u;
			now = step_wise_throttled(mc - 1000 + (int)(rnd >> 16) % 21 * 100, mc, HYST, on);
			starts += now && !on;
			on = now;
		}
		ok(first == mc && starts == 1, "%d C: asked for from there, and in an hour a degree either way of it, %d time(s)", trips[i], starts);
	}
	for (t = trips[0] * 1000; step_wise_throttled(t, trips[0] * 1000, HYST, true) && t > 0; t -= 100)
		;
	ok(t >= 38000 && t < trips[0] * 1000, "the fan goes off at %d.%d C, over a handheld at rest (35 to 38 C)", t / 1000, t / 100 % 10);
	ok(step_wise_throttled(70000, 70000, 0, true) && !step_wise_throttled(69999, 70000, 0, true),
	   "a trip with no hysteresis (the CPU's at %d C) is as before%.0d", 70, 0);
	printf("fan-steps-check: %d failed\n", fails);
	return fails != 0;
}
EOF
${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -Wno-format-nonliteral -O1 -I"$T" -o "$T/check" "$T/check.c"
"$T/check"
DONE=1
