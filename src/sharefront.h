/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SHAREFRONT_H
#define ZYPEROS_SHAREFRONT_H

/* Share Screen's address as a person types it: a name, and no port number.
 *
 * zystream keeps a port of its own (screenshare.h, SCREENSHARE_PORTS), as port
 * 80 is File Transfer's and Player 2's page's too, and p2d takes no other. A
 * share on 80 would stand in their way, and one that gave 80 up would lose who
 * watches. So port 80 is only a front door here: the launcher listens on it
 * while a share runs and nobody else needs it, and answers whatever is asked
 * with where the page is, "http://192.168.1.45:81/". Whoever watches is on
 * zystream's own port, and stays there when the door shuts, when the name goes
 * and when the launcher leaves for a port.
 *
 * On the handheld's own hotspot the door is also a phone's sign-in sheet:
 * every name leads to the handheld there, so what a phone asks to see whether
 * the network has internet comes to port 80, and any answer but the one it
 * wants opens the sheet, on the page. The answer names no key: the page asks
 * for the PIN there as anywhere. It does say the handheld's name, while that
 * answers: the page's note in the sheet (res/web/captive.js) then has the
 * address to type that the handheld's screen has, not the number the sheet is at.
 *
 * The name is src/mdns.h's, of which there is one for the launcher. File
 * Transfer, Developer Mode's SSH and Player 2 start and stop it for themselves.
 * While one of them has it, it is left as it is, on the link it is on; else the
 * share starts it on Wi-Fi, and stops only what it started.
 *
 * tools/sharefront-check.c holds it on the loopback. */
#include <stdbool.h>

typedef struct {
	const char *addr;       /* the share's address on Wi-Fi or the hotspot; NULL with no share, or over the cable */
	int         port;       /* zystream's */
	bool        name_held;  /* somebody else keeps the name */
	bool        name_off;   /* no name on this network (src/link.h, src/share_screen.h) */
	bool        door_held;  /* somebody else has port 80, or is about to */
	bool        sheet;      /* the handheld's own hotspot: the page may open in a phone's sign-in sheet */
} sharefront_facts;

/* At every pass, with a share or without: the name and the door follow the
 * facts, and who came to the door is answered. Bounded, never waits. */
void sharefront_look(const sharefront_facts *f, unsigned now_ms);

/* Port 80 free at once: said just before somebody else takes it. The next look
 * opens the door again if it may. */
void sharefront_let_go(void);

/* Both let go of at once, as the share ends in a way out of the launcher; a
 * name that somebody else has too stays theirs */
void sharefront_end(void);

/* "zyperos.local" where the name answers at the share's address, else NULL;
 * and whether the door is open */
const char *sharefront_name(void);
bool sharefront_open(void);

#endif
