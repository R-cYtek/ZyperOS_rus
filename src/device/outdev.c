/* SPDX-License-Identifier: GPL-3.0-only */
/* The pads and keyboards plugged into the handheld, read beside its own keys
 * on ZyperOS's screens: included by the platform files whose port may be a
 * USB host (pixel2.c, brick.c on the handheld), as usbhost.c is. The devices
 * are src/device/outread.c's; this hands their buttons to the launcher. */
#include "outread.c"
#include "usbport.h"

/* MENU let go ends the poll here too: what came after it is for the screen it
 * opens (plat_input_open) */
static void outdev_say(void *ctx, in_button b, bool down)
{
	in_state *st = ctx;

	plat_in_out(st, b, down);
	outdev_full = st->pressed[IN_MENU];
}

static void outdev_poll(in_state *st)
{
	outdev_plugs();
	outdev_full = st->pressed[IN_MENU];
	outdev_read(outdev_say, st);
}

/* A keyboard's text for the on-screen keyboard: platform.h */
void plat_text(bool on) { outpad_text(&outdev, on); }
int plat_text_take(char *out, int cap) { return outpad_text_take(&outdev, out, cap); }

/* -1 on a handheld whose port takes none (its profile's usb_port): the Smart
 * Pro's and the Smart Pro S's, which are a computer's alone and share these
 * files. Asked over a game too, whose pads Diatom reads on files of its own: the
 * plugs are looked at here, as nothing polls these then */
int plat_usb_pad(void)
{
	if (!plat_usb_port()->pads) return -1;
	outdev_plugs();
	return outdev_there(OUTPAD_PAD) || outdev_there(OUTPAD_KEYS);
}
