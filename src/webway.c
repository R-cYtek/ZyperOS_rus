/* SPDX-License-Identifier: GPL-3.0-only */
/* A browser's way to a page of the handheld's. See webway.h. */
#include "webway.h"

#include <stdio.h>
#include <string.h>

#include "captive.h"
#include "db.h"
#include "mdns.h"
#include "sshlink.h"
#include "usblink.h"

bool webway_open(webway *w, hotspot_user user, webway_kind kind)
{
	*w = (webway){ .user = user, .kind = kind, .hs = HOTSPOT_OFF };
	if (kind == WEBWAY_CABLE) w->first = usblink_for_transfer();
	if (kind != WEBWAY_HOTSPOT) return true;
	if (!hotspot_acquire(user)) {
		w->kind = WEBWAY_WIFI;          /* nothing held, nothing to let go */
		return false;
	}
	w->hs = HOTSPOT_STARTING;
	return true;
}

void webway_poll(webway *w)
{
	if (!webway_hot(w)) return;
	w->hs = hotspot_poll();
	if (w->hs == HOTSPOT_FAILED) w->failed = true;
	/* Up: zyperos.local there too, for a phone that asks by mDNS rather
	 * than the hotspot's DNS (which answers every name with itself), once
	 * its address is on wlan0 */
	if (w->hs == HOTSPOT_UP && !w->came_up) {
		w->came_up = true;
		if (w->user == HOT_FILES) mdns_start("wlan0", hotspot_addr(), true);
	}
}

void webway_close(webway *w)
{
	if (webway_hot(w)) hotspot_release(w->user);
	if (w->kind == WEBWAY_CABLE) usblink_after_transfer(db_dev());
	*w = (webway){ .user = w->user, .kind = WEBWAY_WIFI, .hs = HOTSPOT_OFF };
}

int webway_phones(const webway *w)
{
	const int n = webway_hot(w) ? hotspot_phones() : 0;

	return n > 0 ? n : 0;
}

void webway_hot_typed(char *out, size_t n, int port)
{
	captive_typed(out, n, hotspot_addr(), port);
}

bool webway_net_addr(char *out, size_t n)
{
	char ip[48];

	if (!n) return false;
	out[0] = '\0';
	if (!sshlink_if_addr("wlan0", ip, sizeof ip) || !ip[0] || !strcmp(ip, "0.0.0.0") || !strcmp(ip, hotspot_addr())) return false;
	snprintf(out, n, "%s", ip);
	return true;
}
