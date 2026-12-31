/* SPDX-License-Identifier: GPL-3.0-only */
/* The pads and keyboards plugged into the handheld, for a game
 * (diatom_port_usb): found, read and let go of by ZyperOS's own reader, the
 * one its screens use (src/device/outread.c), so a pad has the same buttons
 * over a game as on the shelf. Here its left stick stays a stick: whether it
 * is the d-pad too is the host's (RUN lstick=dpad), as the handheld's own is.
 *
 * Included whole, as the reader is, by no other file of Diatom's; the
 * handhelds' ports (port/pixel2.mk, port/brick.mk) link it and call the
 * three below beside their own keys. */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "padmap.h"
#include "usbpad.h"
#include "../../src/device/evcode_linux.h"
#include "../../src/outpad.c"
#include "../../src/stickpad.c"
#include "../../src/device/outread.c"

static diatom_usb g_usb;
static uint32_t   g_level_held, g_level_pressed;
static bool       g_usb_menu;       /* MENU held on the handheld, and what is MENU too */
static uint32_t   g_usb_menu_also;
static uint64_t   g_usb_menu_up;    /* when it came up on one of these in the last poll */

/* A button's edge. MENU, the d-pad and the rest are the host's; the level
 * keys are volume and brightness, as the handheld's own */
static void usb_say(void *ctx, in_button b, bool down)
{
	const int btn = padmap_btn(b);
	const uint32_t bright = b == IN_VOLUP ? DIATOM_LEVEL_KEY_BRIGHTNESS_UP
	                      : b == IN_VOLDN ? DIATOM_LEVEL_KEY_BRIGHTNESS_DOWN : 0;
	uint32_t level = padmap_level(b);

	(void)ctx;
	if (btn >= 0) {
		if (down) {
			g_usb.held    |= DIATOM_BIT(btn);
			g_usb.pressed |= DIATOM_BIT(btn);
		} else {
			g_usb.held &= ~DIATOM_BIT(btn);
			if (!g_usb_menu_up && !padq_wall && (DIATOM_BIT(btn) & (DIATOM_BIT(DIATOM_BTN_MENU) | g_usb_menu_also)))
				g_usb_menu_up = outdev_at;
		}
	}
	if (down) {
		/* MENU+VOL, whichever of them is whose; what the key was as it
		 * went down it is until it is let go */
		if (bright && (g_usb_menu || (g_usb.held & (DIATOM_BIT(DIATOM_BTN_MENU) | g_usb_menu_also)))) level = bright;
		g_level_held    |= level;
		g_level_pressed |= level;
	} else {
		g_level_held &= ~(level | bright);
	}
}

void usbpad_poll(bool menu, uint32_t also)
{
	g_usb_menu = menu;
	g_usb_menu_also = also;
	if (!outdev_started) {
		outdev.sticks = true;
		outdev_start();
	}
	outdev_plugs();
	g_usb.pressed = 0;
	g_usb_menu_up = 0;
	outdev_read(usb_say, NULL);
	outpad_sticks(&outdev, g_usb.axes);
}

void usbpad_reset(void)
{
	if (!outdev_started) return;
	outdev_flush();
	memset(&g_usb, 0, sizeof g_usb);
	g_level_held = g_level_pressed = 0;
}

uint32_t usbpad_held(void) { return g_usb.held; }
uint64_t usbpad_menu_up(void) { return g_usb_menu_up; }

_Static_assert(USBPAD_FDS >= OUTDEV_FDS, "usbpad.h's room for the reader's files");
int usbpad_fds(struct pollfd *p) { return outdev_started ? (int)outdev_fds(p) : 0; }

uint32_t usbpad_level_keys(void)
{
	const uint32_t out = g_level_held | g_level_pressed;

	g_level_pressed = 0;
	return out;
}

bool diatom_port_usb(diatom_usb *u)
{
	*u = g_usb;
	return outdev_there(OUTPAD_PAD) || outdev_there(OUTPAD_KEYS);
}
