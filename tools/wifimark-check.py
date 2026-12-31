#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The top bar's Wi-Fi mark while the handheld has a hotspot of its own. The
supplicant is off then, so a look at it alone says that Wi-Fi is off, and the
mark went away for as long as the hotspot ran. The launcher's own lines
(src/main.c, status_gather's first part) with the real count of the hotspot's
users (src/hotspotuse.c), on a fake radio."""
import os
import shlex
import subprocess
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[1]
main = (root / 'src/main.c').read_text()
at = main.index('static void status_gather(')
end = '\tm->wifi = wifi;\n'
gather = main[at:main.index(end, at) + len(end)] + '\t(void)pct; (void)chg;\n}\n'

test = r"""
#include <stdio.h>
#include <string.h>
#include "hotspotuse.h"
#include "status.h"
#include "wifi.h"

static struct { bool set; status_marks m; } shot_st;
static bool radio = true;
static wifi_state supplicant = WIFI_CONNECTED;
static hotspot_state ap;
static int fails;

static bool plat_has_wifi(void) { return radio; }
static wifi_state menu_wifi(char *ssid, int cap) { (void)ssid; (void)cap; return supplicant; }
static int status_signal(void) { return 2; }
#ifndef STATUS_WIFI_HOTSPOT
#define STATUS_WIFI_HOTSPOT (-2)
#endif
hotspot_state hotspot_now(void) { return ap; }
hotspot_state hotspot_poll(void) { return ap; }
void hotspot_dns(bool own) { (void)own; }
bool hotspot_start_dns(bool own) { (void)own; ap = HOTSPOT_STARTING; supplicant = WIFI_OFF; return true; }
void hotspot_stop(void) { ap = HOTSPOT_OFF; }

""" + gather + r"""
static void is(const char *what, bool moving, int want)
{
	status_marks m;

	status_gather(&m, moving);
	if (m.wifi == want) return;
	fprintf(stderr, "check-status: %s: the Wi-Fi mark is %d, not %d\n", what, m.wifi, want);
	fails++;
}

int main(void)
{
	static const hotspot_user users[] = { HOT_FILES, HOT_PLAYER, HOT_WATCH };
	static const char *const names[] = { "File Transfer", "Player 2", "Share Screen" };
	char what[96];

	for (int i = 0; i < 3; i++) {
		supplicant = WIFI_CONNECTED;
		is("joined, before the hotspot", false, 2);
		if (!hotspot_acquire(users[i])) return 2;
		snprintf(what, sizeof what, "%s's hotspot starts", names[i]);
		is(what, false, STATUS_WIFI_NONE);
		ap = HOTSPOT_UP;
		snprintf(what, sizeof what, "%s's hotspot is up", names[i]);
		is(what, false, STATUS_WIFI_HOTSPOT);
		is(what, true, STATUS_WIFI_HOTSPOT);
		radio = false;
		is("the adapter is out", false, STATUS_WIFI_NONE);
		radio = true;
		hotspot_release(users[i]);
		is("the hotspot ended, Wi-Fi not back yet", false, STATUS_WIFI_NONE);
		supplicant = WIFI_CONNECTING;
		is("Wi-Fi joins again", false, STATUS_WIFI_IDLE);
		supplicant = WIFI_CONNECTED;
		is("Wi-Fi is back", false, 2);
	}
	ap = HOTSPOT_UP;
	is("a named network without browser owners", false, STATUS_WIFI_HOTSPOT);
	ap = HOTSPOT_OFF;
	is("the named network ended during motion", true, 2);
	supplicant = WIFI_OFF;
	is("Wi-Fi is off", false, STATUS_WIFI_NONE);
	if (!fails) puts("check-status: the Wi-Fi mark stays while a hotspot runs, and is Wi-Fi's own again after it");
	return fails ? 1 : 0;
}
"""

with tempfile.TemporaryDirectory(prefix='zy-wifimark-') as tmp:
    src, out = Path(tmp) / 'wifimark.c', Path(tmp) / 'wifimark'
    src.write_text(test)
    subprocess.run([*shlex.split(os.environ.get('CC', 'cc')), '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-D_GNU_SOURCE',
                    f'-I{root / "src"}', '-o', str(out), str(src), str(root / 'src/hotspotuse.c')], check=True)
    raise SystemExit(subprocess.run([str(out)]).returncode)
