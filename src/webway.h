/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_WEBWAY_H
#define ZYPEROS_WEBWAY_H

#include <stdbool.h>
#include <stddef.h>

#include "hotspotuse.h"

/* How a browser reaches a page of the handheld's, for every screen that has
 * one (File Transfer, Share Screen, Player 2): the way itself held and let
 * go, the network's state, the address as it is typed, and the handheld's
 * name on it. The page's own server, port and rules stay the screen's. */
typedef enum {
	WEBWAY_WIFI,        /* the network the player is on */
	WEBWAY_HOTSPOT,     /* the handheld's own (hotspot.h) */
	WEBWAY_CABLE,       /* a computer's cable */
	WEBWAY_PHONE        /* a phone's USB tethering */
} webway_kind;

typedef struct {
	hotspot_user  user;
	webway_kind   kind;
	hotspot_state hs;       /* the hotspot's, at the last look */
	bool          came_up;  /* it came up: a failure after is its stop, not its start */
	bool          failed;
	bool          first;    /* the cable's: nobody had its link before, so it may be made fresh */
} webway;

/* The hotspot begun, or shared with who has it (hotspotuse.h), and never
 * waited on; the cable's link asked for, or shared too (usblink.h: each open
 * owes one close); every other way is there already. False when the hotspot
 * cannot be. */
bool webway_open(webway *w, hotspot_user user, webway_kind kind);
/* Each pass of the screen's loop: the hotspot a step on, its questions
 * answered, and for File Transfer zyperos.local on it as soon as it is up (a
 * share's name is its door's, sharefront.h, which knows who else has it, and
 * Player 2's address is a path that is not typed there). */
void webway_poll(webway *w);
/* The end, the page's server gone already: the hotspot or the cable's link let
 * go, for whoever else has it to keep. A second call does nothing. */
void webway_close(webway *w);

static inline bool webway_hot(const webway *w) { return w->kind == WEBWAY_HOTSPOT; }
/* The hotspot is on its way */
static inline bool webway_starting(const webway *w) { return webway_hot(w) && w->hs == HOTSPOT_STARTING; }
/* Port 80 leads to the page that is on a port of its own (sharefront.h):
 * over the cable the address is typed with its number, and port 80 and the
 * name stay free there for File Transfer, Player 2 and SSH. */
static inline bool webway_door(const webway *w) { return w->kind != WEBWAY_CABLE; }
/* The phones on the hotspot, 0 off it or before hostapd has said */
int webway_phones(const webway *w);
/* The hotspot's address as it is typed for a page on `port` */
void webway_hot_typed(char *out, size_t n, int port);
/* The address on the network the player joined; false with none, and while
 * wlan0 has the hotspot's */
bool webway_net_addr(char *out, size_t n);

#endif
