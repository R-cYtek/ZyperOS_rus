/* SPDX-License-Identifier: GPL-3.0-only */
/* USB charges only until somebody says otherwise (2026-11-05).
 *
 * plastron's S40usbgadget makes the USB network gadget at boot but binds it
 * only in Developer Mode, so a computer sees no device and the handheld just
 * charges. When a computer is plugged in (the PHY tells its data port from a
 * wall charger: plat_usb_peer), it goes on charging, nothing opens, and a
 * toast says once per plug that the computer is there (DESIGN.md 11.18). What
 * else the cable can do is chosen in the USB Cable tile's list
 * (src/usbcable_screen.c): Web Portal (binds the link and opens USB File
 * Transfer), Flash Drive, or, on a development image, Developer (SSH) (binds
 * the link until the cable comes out). Unplugging ends any choice.
 *
 * Developer Mode keeps the link bound whenever the cable is in, so SSH is
 * always reachable at the cable's address (src/cableid.h). On a development
 * image nothing is said; on a release image the toast says it at each plug,
 * with SSH's address, and the link and SSH stay (Charge Only keeps them). It
 * is on by default in a development image (one that starts dropbear at boot:
 * /etc/init.d/S50dropbear) and does not exist in a release image. It is kept
 * in the device database and mirrored to a file on the card, .userdata/<device>/developer ("1" or "0"), which a development
 * image's S40usbgadget reads at boot, before the launcher can, so the link
 * comes up without it. A release image binds nothing at boot, never reads
 * the file, and never writes it or the setting: the card can go back into a
 * development image, which must start from its own default.
 *
 * Nothing here is drawn: the launcher's loops ask usblink_charge and say it
 * themselves (src/usbdrive_screen.h, usb_computer_say). A device whose link
 * is not the launcher's (plat_usb_peer says UNKNOWN) is never told of and
 * keeps its own. */
#ifndef USBLINK_H
#define USBLINK_H

/* Developer Mode's link at a new plug, and USB File Transfer's at a computer
 * that comes after its open (usblink_transfer_watch): looked at this long
 * after, and made fresh only if the computer has not configured it by then
 * (usblink.c) */
#define USBLINK_SETTLE_MS 3000u

#include <stdbool.h>

#include "db.h"

/* A development image: one that starts dropbear at boot. */
bool usblink_dev_image(void);

/* Developer Mode, as set, or the image's default. On a release image it is
 * false until usblink_release_dev says otherwise. */
bool usblink_developer(db *dev);

/* Developer Mode on a release image (src/devmode.h): the launcher tells this
 * whether it is on (as it starts, and when the player turns it on or off).
 * While on, usblink_developer is true there too: the link stays bound while
 * a computer is on the cable, as on a development image, so SSH (which the launcher starts then) is there for as long as the
 * cable is, and a launcher that restarts finds the link still up. Nothing is
 * written to the card, and a development image ignores this. */
void usblink_release_dev(bool on);

/* Set it: the database, the card's file for S40usbgadget, and the link now. */
void usblink_set_developer(db *dev, const char *userdata, bool on);

/* The card's file made to agree with the database, once as the launcher
 * starts: a database copied from another card, or a file deleted by hand. */
void usblink_sync(db *dev, const char *userdata);

/* One pass of a loop of the launcher's own: binds or lets go as Developer Mode
 * and the cable say, ends a plug that went, and gives a computer Charge Only
 * (usblink_hold). Where usbrole says which host configured the gadget
 * (usbpower.h, fed=), once a computer has, and never for another ZyperOS
 * handheld that feeds this one. Cheap: the port is read five times a second
 * at most.
 * The link is let go once a computer has shown itself, and true exactly once per
 * plug, for the word that it is there. Never earlier: usbrole binds the gadget as the
 * power comes in (usbpower.h, fed=) and the far end is told by the
 * configuration it sets, so a link let go before that would leave a plug that
 * nobody can name, and another ZyperOS handheld that feeds this one would
 * draw a computer's current from it. A plug that stays half open (a computer
 * asleep, which never configures the gadget) keeps its link until it does or
 * the cable comes out, and says nothing meanwhile. */
bool usblink_charge(db *dev, unsigned now_ms);

/* The start's first look, from Developer Mode's SSH tick, for a start with no
 * shelf yet: one straight back into a game runs the shelf's loop only once
 * that game ends. A port that is a host by default is kept for SSH over USB
 * after usblink_release_dev has asked for the link, which it could not take
 * then, so only a look binds it; and with no link the gadget controller never
 * says a computer is there, and SSH waits for one. The word on a computer
 * stays the shelf's. Nothing once anything has looked. */
void usblink_first_look(db *dev, unsigned now_ms);

/* The link for this plug, from the cable's list: on until the cable
 * comes out (Developer (SSH)), or off (Charge Only). File Transfer's comes
 * and goes with its screen (usblink_for_transfer, usblink_after_transfer). */
void usblink_hold(bool on);
/* Whether Developer (SSH) was the answer for this plug */
bool usblink_dev_answer(void);

/* This plug was answered before the launcher started (USB Drive's: the
 * card came back with the cable still in): not told of again */
void usblink_skip_ask(void);

/* After USB File Transfer closes: off again unless Developer Mode or a
 * Developer (SSH) answer keeps it. On a port that is a host by default
 * (usbport.h), held for the screen: the link off first, then the hold let
 * go, whatever Developer Mode says (its link lives only while File Transfer
 * holds the port). The screen's watch (usblink_transfer_watch) ends here. */
void usblink_after_transfer(db *dev);

/* Before USB File Transfer opens from MENU: the link on for this plug. On a
 * port that is a host by default, held first, the link asked for once the
 * role reads "device" (usbport_hold). Share Screen and Player 2 can be on
 * this same link. Each open owes one close. Only the first opener gets true
 * and may refresh the link; the last close alone can give it up. */
bool usblink_for_transfer(void);

/* One look of USB File Transfer's watch on the cable, from its loop while it
 * is open over the cable (five looks a second at most; it ends with
 * usblink_after_transfer). A computer that comes onto the cable after the
 * open, or whose session comes back after the port was a host, has its link
 * looked at USBLINK_SETTLE_MS later, as Developer Mode's is at a plug: left
 * alone if the computer took it, made fresh if not, once per plug and never
 * a loop (usblink.c). While it is on, Developer Mode's plug check leaves the
 * plug to it. */
void usblink_transfer_watch(unsigned now_ms);

/* Once, as the launcher starts: on a port that is a host by default, what a
 * launcher before this one left (a crash) dropped, its hold and its link, so
 * the port is a host again (usbport_reset). With `keep` (SSH over USB on,
 * src/devmode.h) the port is kept for a computer instead: the hold
 * launch.sh's id still has taken over as it is, link and all, or made now
 * (usbport_keep). Nothing on another port. */
void usblink_port_start(bool keep);

#endif
