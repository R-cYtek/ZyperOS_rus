/* SPDX-License-Identifier: GPL-3.0-only */
/* The real hotspot users, and a browser's way over them (src/webway.c), on a
 * fake radio. No socket or device. */
#include <stdio.h>
#include <string.h>
#include "../src/captive.h"
#include "../src/db.h"
#include "../src/mdns.h"
#include "../src/usblink.h"
#include "../src/webway.h"

static hotspot_state state;
static int starts, stops, changes, fails, names, phones, cables, plugs;
static bool dns, refuse;
static const char *net = "";

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL at %d: %s\n", __LINE__, #x); fails++; } } while (0)

hotspot_state hotspot_poll(void) { return state; }
bool hotspot_start_dns(bool own)
{
	starts++;
	if (refuse) return false;
	state = HOTSPOT_STARTING;
	dns = own;
	return true;
}
void hotspot_dns(bool own) { changes++; dns = own; }
void hotspot_stop(void) { stops++; state = HOTSPOT_OFF; }
const char *hotspot_addr(void) { return CAPTIVE_ADDR; }
int hotspot_phones(void) { return phones; }
/* The cable's link, counted as src/usblink.c counts its users */
db *db_dev(void) { return NULL; }
bool usblink_for_transfer(void) { plugs++; return !cables++; }
void usblink_after_transfer(db *dev) { (void)dev; CHECK(cables > 0); cables--; }
bool sshlink_if_addr(const char *ifname, char *addr, size_t n) { (void)ifname; snprintf(addr, n, "%s", net); return *net != '\0'; }
bool mdns_start(const char *ifname, const char *addr, bool probe)
{
	CHECK(!strcmp(ifname, "wlan0") && !strcmp(addr, CAPTIVE_ADDR) && probe && state == HOTSPOT_UP);
	names++;
	return true;
}

/* File Transfer's way on the hotspot, from the press to its end */
static void ways(void)
{
	webway w, other;
	char at[32];

	starts = stops = 0;
	state = HOTSPOT_OFF;
	CHECK(webway_open(&w, HOT_FILES, WEBWAY_HOTSPOT) && webway_starting(&w) && starts == 1 && dns);
	phones = -1;                    /* hostapd has not said */
	webway_poll(&w);
	CHECK(webway_starting(&w) && !names && !w.came_up && !webway_phones(&w));
	state = HOTSPOT_UP;
	webway_poll(&w);
	webway_poll(&w);
	phones = 2;
	CHECK(names == 1 && w.came_up && !webway_starting(&w) && webway_phones(&w) == 2);
	/* Share Screen beside it, and its end, leave the network up; its name
	 * is its door's to start, which knows that File Transfer has it */
	CHECK(webway_open(&other, HOT_WATCH, WEBWAY_HOTSPOT) && starts == 1);
	webway_poll(&other);
	CHECK(other.came_up && names == 1);
	webway_close(&other);
	CHECK(!stops && !webway_hot(&other) && !webway_phones(&other));
	webway_hot_typed(at, sizeof at, 80);
	CHECK(!strcmp(at, CAPTIVE_ADDR));
	/* It goes: a stop, as it had come up; and the end is told once */
	state = HOTSPOT_FAILED;
	webway_poll(&w);
	CHECK(w.failed && w.came_up);
	webway_close(&w);
	webway_close(&w);
	CHECK(stops == 1 && !hotspot_in_use());
	/* One that never came up, and a radio that is not to be had */
	CHECK(webway_open(&w, HOT_FILES, WEBWAY_HOTSPOT));
	state = HOTSPOT_FAILED;
	webway_poll(&w);
	CHECK(w.failed && !w.came_up);
	webway_close(&w);
	refuse = true;
	CHECK(!webway_open(&w, HOT_FILES, WEBWAY_HOTSPOT) && !webway_hot(&w) && !hotspot_in_use());
	refuse = false;
	/* Every other way touches no radio */
	starts = stops = names = 0;
	for (webway_kind k = WEBWAY_WIFI; k <= WEBWAY_PHONE; k++) {
		if (k == WEBWAY_HOTSPOT) continue;
		CHECK(webway_open(&w, HOT_FILES, k) && w.kind == k);
		CHECK(cables == (k == WEBWAY_CABLE) && w.first == (k == WEBWAY_CABLE));
		webway_poll(&w);
		webway_close(&w);
		webway_close(&w);
		CHECK(!cables);
	}
	CHECK(!starts && !stops && !names && plugs == 1);
	/* The cable shared: only who comes first may make its link fresh, and
	 * the link stays until the last has gone */
	CHECK(webway_open(&other, HOT_WATCH, WEBWAY_CABLE) && other.first);
	CHECK(webway_open(&w, HOT_FILES, WEBWAY_CABLE) && !w.first && cables == 2);
	webway_close(&other);
	CHECK(cables == 1);
	webway_close(&w);
	CHECK(!cables && !starts && !stops);
	/* The cable alone leaves port 80 to who else needs it there */
	w.kind = WEBWAY_CABLE;
	CHECK(!webway_door(&w));
	w.kind = WEBWAY_HOTSPOT;
	CHECK(webway_door(&w));
	w.kind = WEBWAY_WIFI;
	CHECK(webway_door(&w));
	/* The address on the player's own network: none, not there yet, the
	 * hotspot's, and one */
	CHECK(!webway_net_addr(at, sizeof at) && !at[0]);
	net = "0.0.0.0";
	CHECK(!webway_net_addr(at, sizeof at));
	net = CAPTIVE_ADDR;
	CHECK(!webway_net_addr(at, sizeof at) && !at[0]);
	net = "192.168.1.45";
	CHECK(webway_net_addr(at, sizeof at) && !strcmp(at, net));
}

int main(void)
{
	/* A private Link Cable or Share Games network must never become a
	 * browser network. A failed start leaves no ownership behind. */
	state = HOTSPOT_UP;
	CHECK(!hotspot_acquire(HOT_WATCH) && !starts && !stops);
	state = HOTSPOT_OFF;
	refuse = true;
	CHECK(!hotspot_acquire(HOT_WATCH) && !hotspot_in_use());
	refuse = false;
	starts = 0;
	CHECK(hotspot_acquire(HOT_WATCH) && starts == 1 && dns);
	CHECK(hotspot_acquire(HOT_FILES) && starts == 1 && dns);
	state = HOTSPOT_UP;
	hotspot_release(HOT_FILES);
	CHECK(hotspot_in_use() && !stops && dns);
	CHECK(hotspot_acquire(HOT_PLAYER) && !dns && starts == 1);
	CHECK(!hotspot_acquire(HOT_FILES));  /* both need port 80 */
	hotspot_release(HOT_FILES);
	CHECK(!stops && !dns);
	hotspot_release(HOT_PLAYER);
	CHECK(hotspot_in_use() && !stops && dns && changes == 2);
	hotspot_release(HOT_WATCH);
	CHECK(stops == 1 && !hotspot_in_use());
	/* Reverse order, and a failed radio while two users remain. */
	CHECK(hotspot_acquire(HOT_PLAYER) && !dns);
	state = HOTSPOT_UP;
	CHECK(hotspot_acquire(HOT_WATCH) && !dns);
	hotspot_release(HOT_WATCH);
	CHECK(!dns && stops == 1 && hotspot_in_use());
	hotspot_release(HOT_PLAYER);
	CHECK(stops == 2);
	CHECK(hotspot_acquire(HOT_FILES) && hotspot_acquire(HOT_WATCH));
	state = HOTSPOT_FAILED;
	CHECK(!hotspot_acquire(HOT_PLAYER));
	hotspot_release(HOT_WATCH);
	CHECK(stops == 2);
	hotspot_release(HOT_FILES);
	CHECK(stops == 3 && !hotspot_in_use());
	CHECK(hotspot_acquire(HOT_WATCH));
	hotspot_release(HOT_WATCH); /* cancel during setup */
	CHECK(stops == 4 && !hotspot_in_use());
	ways();
	if (fails) return 1;
	puts("sharehot-check: ok");
	return 0;
}
