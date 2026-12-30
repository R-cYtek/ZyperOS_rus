/* SPDX-License-Identifier: GPL-3.0-only */
/* See usblink.h. */
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "usblink.h"
#include "usbport.h"
#include "usbpeer.h"

/* What makes a development image (plastron's release build takes it out);
 * tools/usblink-check.c points it at a file of its own */
#ifndef DEV_SCRIPT
#define DEV_SCRIPT "/etc/init.d/S50dropbear"
#endif
#define KEY        "developer"     /* the device database: -1 image's default, 0, 1 */

static int      g_peer = -2;       /* what the port had at the last look */
static bool     g_said;           /* this plug's computer was told of, or needs no word */
static bool     g_want;            /* the last look: a computer on the cable, not told of yet */
static bool     g_held;            /* the link is on for this plug */
static unsigned g_users;           /* open cable services, sharing one port hold */
static bool     g_dev_answer;      /* ... because of Developer (SSH) */
static bool     g_fed_said;        /* this plug's wait for its configuration said in the log */
static unsigned g_at;
/* A computer's new plug, Developer Mode's or File Transfer's: when it came,
 * and whether its link is still to be looked at (USBLINK_SETTLE_MS) */
static unsigned g_plug_at;
static bool     g_plug_check;
/* File Transfer's watch on the cable (usblink_transfer_watch): on from its
 * first look to usblink_after_transfer; its last look (1 a computer's
 * session, 0 none, -2 none yet) and when; and a fresh link of its own the
 * computer has not taken yet */
static bool     g_xw_on;
static int      g_xw_peer = -2;
static unsigned g_xw_at;
static bool     g_xw_spent;
/* The setting as the database has it (-1 its default, 0, 1), or -2 before it
 * is read: look asks five times a second, and only
 * usblink_set_developer writes it */
static int      g_dev_value = -2;
/* Developer Mode on a release image (devmode.h), which the launcher says is
 * on: the link is kept like a development image's, with no word of a computer */
static bool     g_release_dev;

bool usblink_dev_image(void)
{
	return access(DEV_SCRIPT, F_OK) == 0;
}

bool usblink_developer(db *dev)
{
	int v;

	if (!usblink_dev_image()) return g_release_dev;
	if (g_dev_value == -2) g_dev_value = dev ? db_get_int(dev, KEY, -1) : -1;
	v = g_dev_value;
	return v < 0 ? true : v != 0;
}

static void write_flag(const char *userdata, bool on)
{
	char path[600], tmp[620];
	int fd;

	if (!userdata || !userdata[0]) return;
	snprintf(path, sizeof path, "%s/developer", userdata);
	snprintf(tmp, sizeof tmp, "%s.new", path);
	if ((fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644)) < 0) return;
	if (write(fd, on ? "1\n" : "0\n", 2) != 2) { close(fd); unlink(tmp); return; }
	fsync(fd);
	close(fd);
	if (rename(tmp, path) != 0) unlink(tmp);
}

void usblink_sync(db *dev, const char *userdata)
{
	/* A release image's S40usbgadget never binds at boot and never reads the
	 * file, which a development image may have left on the card: left alone */
	if (usblink_dev_image()) write_flag(userdata, usblink_developer(dev));
	/* and the link's owner told, where the board has one: a launcher before
	 * this one may have left it another word */
	plat_usb_developer(usblink_developer(dev));
}

/* No link to bind or let go: its owner is another (USB_PEER_UNKNOWN), or the
 * port rests as a host (usbport.h) */
static bool link_not_ours(void)
{
	return usbport_rests() || plat_usb_peer() == USB_PEER_UNKNOWN;
}

void usblink_set_developer(db *dev, const char *userdata, bool on)
{
	/* A release image has no Developer Mode, and writes no answer for one:
	 * the database is on the card, and a development image reading it later
	 * must start from its own default, on, or the sessions lose the device */
	if (!usblink_dev_image()) return;
	if (dev) db_set_int(dev, KEY, on ? 1 : 0);
	g_dev_value = on ? 1 : 0;
	write_flag(userdata, on);
	plat_usb_developer(on);
	if (link_not_ours()) return;
	if (on) {
		plat_usb_link(1);
		g_said = true;                   /* nothing left to say of this plug */
		g_want = false;
	} else if (!g_held && !g_users) {
		plat_usb_link(0);
	}
	fprintf(stderr, "usb: Developer Mode %s\n", on ? "on" : "off");
}

void usblink_release_dev(bool on)
{
	if (usblink_dev_image() || g_release_dev == on) return;
	g_release_dev = on;
	plat_usb_developer(on);
	if (link_not_ours()) return;
	if (on) {
		plat_usb_link(1);
		g_said = true;                   /* nothing left to say of this plug */
		g_want = false;
	} else if (!g_held && !g_users && !g_xw_on) { /* an open cable service still needs it */
		plat_usb_link(0);
	}
}

void usblink_skip_ask(void)
{
	g_said = true;
	g_want = false;
	g_peer = USB_PEER_COMPUTER;
	usbport_tell();
}

/* Whether a data port's plug may be told of yet. To the PHY, another
 * ZyperOS handheld's port is a computer's (SDP), so where usbrole says
 * (usbpower.h, fed=) the word waits until the host on the cable has
 * configured the gadget: a computer takes the first configuration, and
 * this plug is told of; a ZyperOS handheld that feeds this one has its
 * kernel set "Fed by a handheld" at once, and the plug has no
 * word, as no computer is there (the Link Cable). Where usbrole does
 * not say (no usbrole, a board without the gadget, an older usbrole), told
 * of at once. A host that never configures the gadget (a computer asleep) has
 * its word when it does; MENU > USB File Transfer is there meanwhile. */
static bool fed_lets_say(void)
{
	usb_power p;

	/* A host's gadget is configured by nobody (usbport_rests) */
	if (usbport_rests()) return true;
	if (!plat_usb_power(&p) || !p.known || p.fed == USBPOWER_FED_UNTOLD) return true;
	if (p.fed == USBPOWER_FED_COMPUTER) return true;
	if (p.fed == USBPOWER_FED_HANDHELD) {
		g_said = true;
		fprintf(stderr, "usb: fed by another ZyperOS handheld (its configuration for that): "
		        "no computer, nothing said\n");
		return false;
	}
	if (!g_fed_said) {
		g_fed_said = true;
		fprintf(stderr, "usb: told of once the host configures the link (fed=%s)\n",
		        p.fed == USBPOWER_FED_WAIT ? "wait" : "no");
	}
	return false;
}

/* A computer came onto the cable: its link is looked at USBLINK_SETTLE_MS
 * from now (settle_follow) */
static void settle_begin(unsigned now_ms)
{
	g_plug_at = now_ms;
	g_plug_check = true;
	fprintf(stderr, "usb: a computer is on the cable: its link looked at in %u s\n",
	        USBLINK_SETTLE_MS / 1000);
}

/* The plug's link once it is due: left alone if the computer took it, made
 * fresh if not; nothing once `computer` (still on the cable) is false. True
 * when it was made fresh. */
static bool settle_follow(bool computer, unsigned now_ms)
{
	if (!computer) {
		g_plug_check = false;
		return false;
	}
	if (!g_plug_check || now_ms - g_plug_at < USBLINK_SETTLE_MS) return false;
	g_plug_check = false;
	if (plat_usb_configured() == 1) {
		fprintf(stderr, "usb: the computer took the link: left as it is\n");
		return false;
	}
	plat_usb_link(2);
	fprintf(stderr, "usb: the computer did not take the link in %u s: a fresh link\n",
	        USBLINK_SETTLE_MS / 1000);
	return true;
}

/* One look at the cable (five a second at most; between, the last look
 * stands): binds or lets go as Developer Mode says, ends a plug that went,
 * and says whether a computer waits to be told of; `take` takes the word */
static bool look(db *dev, unsigned now_ms, bool take)
{
	usb_peer peer;

	/* Five looks a second: a quick replug is a new plug, and two small
	 * reads cost nothing beside a frame */
	if (g_peer == -2 || now_ms - g_at >= 200u) {
		g_at = now_ms;
		peer = plat_usb_peer();
		/* A port that rests as a host has no link to keep for Developer
		 * Mode; a computer on it is told of below and left alone */
		if (peer == USB_PEER_UNKNOWN || (usbport_rests() && usblink_developer(dev))) {
			g_want = false;
			return false;
		}
		if (usblink_developer(dev)) {
			/* A computer plugged in again gets a fresh link if it needs
			 * one. Kept bound across the unplug, the controller could come
			 * back from it - through the port's host role, which usbrole
			 * gives it while the plug settles - not offering itself, and
			 * the computer saw nothing until another replug (Pixel 2,
			 * 2026-11-05). So a link the computer has not configured
			 * USBLINK_SETTLE_MS after the plug is made fresh; one it took
			 * is left alone, as a rebind at every plug made the computer
			 * meet the handheld three times over and held the screen
			 * (2026-11-24). Where the controller cannot tell (the Brick),
			 * the fresh link comes at once, as before. While USB File
			 * Transfer is open on the cable, the plug is its watch's
			 * (usblink_transfer_watch), so no plug gets two. */
			if (peer == USB_PEER_COMPUTER && g_peer != USB_PEER_COMPUTER && g_peer != -2 &&
			    !g_xw_on) {
				if (plat_usb_configured() < 0) {
					plat_usb_link(2);
					fprintf(stderr, "usb: a computer is on the cable: a fresh link\n");
				} else {
					if (!plat_usb_link(-1)) plat_usb_link(1);
					settle_begin(now_ms);
				}
			} else if (g_peer == -2 || !plat_usb_link(-1)) {
				/* The first look asks for the link even when it finds it
				 * on: a launcher that ended between its bind and usb0's
				 * address leaves it on with neither the address nor
				 * udhcpd, and nothing gave them to it until a power-off
				 * (an R36S, 2026-12-25). Asked for and found on, only what
				 * is missing comes up (plat_usb_link). */
				plat_usb_link(1);
			}
			if (!g_xw_on) settle_follow(peer == USB_PEER_COMPUTER, now_ms);
			/* A development image says nothing: its link is the
			 * developer's. Developer Mode on a release image says it
			 * at each plug of a computer as it is said with it off,
			 * its link and SSH kept (usblink_hold). A computer already on the cable as the
			 * launcher starts (a restart, a deploy over SSH) is no plug:
			 * not told of. */
			if (usblink_dev_image() || peer != USB_PEER_COMPUTER || g_peer == -2 || g_xw_on) {
				if (peer != USB_PEER_COMPUTER) g_fed_said = false;
				g_said = peer == USB_PEER_COMPUTER;
				g_peer = peer;
				g_want = false;
				return false;
			}
			if (g_peer != USB_PEER_COMPUTER) {
				g_said = false;
				fprintf(stderr, "usb: a computer is on the cable (Developer Mode: its link and SSH kept)\n");
			}
			g_peer = peer;
			g_want = !g_said && fed_lets_say();
			goto said;
		}
		if (peer != USB_PEER_COMPUTER) {
			/* Out, or only a charger: whatever this plug had ends */
			if (g_held || plat_usb_link(-1)) plat_usb_link(0);
			if (g_peer == USB_PEER_COMPUTER) fprintf(stderr, "usb: the computer went away\n");
			g_held = g_dev_answer = g_said = g_fed_said = false;
			g_peer = peer;
			g_want = false;
			return false;
		}
		if (g_peer != USB_PEER_COMPUTER) {
			fprintf(stderr, "usb: a computer is on the cable\n");
			/* The one a launcher before this told of (a port, Flash
			 * Drive), or no plug at all */
			if (usbport_rests() && usbport_told()) g_said = true;
		}
		g_peer = peer;
		g_want = !g_said && fed_lets_say();
	}
said:
	if (!g_want) return false;
	if (take) {
		g_said = true;
		g_want = false;
		usbport_tell();
	}
	return true;
}

bool usblink_charge(db *dev, unsigned now_ms)
{
	/* File Transfer over the cable, its page up or behind the shelf: the
	 * link is its own, and no plug that comes meanwhile may let it go. Its
	 * watch follows the cable (usblink_transfer_watch). Developer Mode's
	 * look knows of it, and says nothing either */
	if ((g_users || g_xw_on) && !usblink_developer(dev)) return false;
	if (!look(dev, now_ms, true)) return false;
	usblink_hold(false);
	return true;
}

void usblink_first_look(db *dev, unsigned now_ms)
{
	if (g_peer == -2) look(dev, now_ms, false);
}

void usblink_hold(bool on)
{
	g_said = true;
	g_want = false;
	g_held = on;
	g_dev_answer = on;
	/* Charge Only with Developer Mode on a release image: its link (and the
	 * SSH on it) stays */
	if (!on && (g_users || (g_release_dev && !usblink_dev_image()))) return;
	/* A port that rests as a host has none to bind or let go */
	if (usbport_rests()) return;
	plat_usb_link(on ? 1 : 0);
}

bool usblink_dev_answer(void)
{
	return g_dev_answer;
}

bool usblink_for_transfer(void)
{
	if (g_users++) return false;
	g_said = true;
	g_want = false;
	usbport_tell();
	/* A port that is a host by default held for the computer first: usbrole
	 * makes it a device, its 5 V off first, and the link is asked for once
	 * the role says so (usbport.h); nothing on any other port */
	usbport_hold(true);
	if (plat_usb_peer() != USB_PEER_UNKNOWN) plat_usb_link(1);
	return true;
}

/* The open's own fresh link (plat_cable_reconnect) is for the cable as the
 * screen found it. A computer that comes after it, its port a moment ago a
 * host, can find a controller that no longer offers itself: on my Pixel 2 a
 * Mac's port first took the sink side, so usbrole made the port a host 1 s
 * after the open, the open's fresh link went in that moment (the
 * controller's soft reset timed out), and when the Mac came back as a
 * computer the link stayed "computer 1 configured 0" until File Transfer
 * was closed and opened again. Developer Mode's plug check (look) has the
 * answer for that, but nothing runs it while the screen is open, so the
 * screen's loop runs the same check here: the link looked at
 * USBLINK_SETTLE_MS after the computer came, left alone if it took it,
 * made fresh once if not.
 *
 * Once per plug, never a loop. The port a host ends a computer's session,
 * whatever the PHY still says, so a session that comes back after it is a
 * new plug. A fresh link of the watch's own that the computer does not
 * take is the last until the computer takes one: on a port whose computer
 * is read from the controller's own state (the R36S's, udcpeer.h) the
 * fresh link itself makes the computer go and come back, and without that
 * a computer that never configures the link would get one every few
 * seconds. Where the controller cannot tell (the Brick, the Smart Pro) the
 * computer is one that already reset the bus (their probe), so the
 * controller offers itself: nothing to do. A link let go (the cable out on
 * the shelf's look) is not brought back here. */
void usblink_transfer_watch(unsigned now_ms)
{
	usb_power p;
	bool computer;

	if (!g_xw_on) {
		g_xw_on = true;
		g_xw_peer = -2;
		g_xw_spent = false;
		g_plug_check = false;            /* a plug before the open is the open's */
	}
	if (g_xw_peer != -2 && now_ms - g_xw_at < 200u) return;
	g_xw_at = now_ms;
	computer = plat_usb_peer() == USB_PEER_COMPUTER;
	if (plat_usb_power(&p) && p.known && p.host) computer = false;
	if (computer && g_xw_peer == 0) {
		if (plat_usb_configured() < 0)
			fprintf(stderr, "usb: a computer is on the cable: the controller cannot tell, "
			        "its link left as it is\n");
		else if (!plat_usb_link(-1))
			fprintf(stderr, "usb: a computer is on the cable: its link is off, left so\n");
		else if (g_xw_spent)
			fprintf(stderr, "usb: a computer is on the cable again: its fresh link not taken yet, "
			        "left as it is\n");
		else
			settle_begin(now_ms);
	}
	if (g_xw_spent && plat_usb_configured() == 1) g_xw_spent = false;
	if (settle_follow(computer, now_ms)) g_xw_spent = true;
	g_xw_peer = computer;
}

void usblink_after_transfer(db *dev)
{
	if (!g_users || --g_users) return;
	/* The watch ends with the screen, and its plug's look with it */
	if (g_xw_on) {
		g_xw_on = false;
		g_plug_check = false;
	}
	/* Held: the link off first, then the hold let go. usbrole makes the
	 * port a host again, its 5 V on, once the gadget controller says no
	 * computer's session is left, which the link off ends ("not attached"):
	 * so never while the computer still has the gadget (usbport.h).
	 * Developer Mode's link goes with the screen here. */
	if (usbport_held() && !usbport_kept()) {
		/* The computer it had stays on the cable, and is no new plug
		 * once usbrole reads it off the port at rest */
		if (plat_usb_peer() == USB_PEER_COMPUTER) {
			g_peer = USB_PEER_COMPUTER;
			g_said = true;
		}
		plat_usb_link(0);
		g_held = g_dev_answer = false;
		usbport_hold(false);
		return;
	}
	/* Kept for SSH over USB (usbport_keep): the screen's hold goes, the
	 * port stays the computer's, and Developer Mode's link with it */
	if (usbport_kept()) usbport_hold(false);
	if (link_not_ours()) return;
	if (usblink_developer(dev) || g_dev_answer) return;
	g_held = false;
	plat_usb_link(0);
}

void usblink_port_start(bool keep)
{
	if (!plat_usb_port()->host_default) return;
	/* SSH over USB on: the port launch.sh's id still holds (a restart) is
	 * this launcher's, its link too; or kept now (a power-on) */
	if (keep && usbport_keep_found()) return;
	usbport_reset();
	if (keep) {
		usbport_keep(true);
		return;
	}
	/* a link left bound (a crash; a development image's S40usbgadget binds
	 * it at boot) is let go, so a computer's session from before ends and
	 * usbrole makes the port a host again */
	if (plat_usb_link(-1)) {
		plat_usb_link(0);
		fprintf(stderr, "usb: the port's link from before let go: a host again\n");
	}
}
