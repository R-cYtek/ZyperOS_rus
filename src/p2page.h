/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_P2PAGE_H
#define ZYPEROS_P2PAGE_H

/* The Player 2 page's words and parts (DESIGN.md 11.43), from what Player 2
 * is doing: the choices at its top, the body of the one under the cursor, a
 * line per player and the key legend, as rows that src/player2_screen.c's
 * p2_panel hands to src/p2panel.c to draw, and that the panel's copy keeps.
 * No SDL and nothing of the device's: tools/p2page-check.c holds every state
 * of the page to its words. */
#include <stdbool.h>

#include "i18n.h"
#include "menu.h"
#include "p2.h"

#define P2PANEL_STATUS 3          /* players 2 to 4 */
#define P2PANEL_CHOICES 4         /* Off, Same Buttons, the USB pad, the phone */

/* The picture in the code's place */
typedef enum { P2PIC_NONE, P2PIC_OFF, P2PIC_SAME, P2PIC_PHONE, P2PIC_CABLE, P2PIC_USB } p2pic;
/* Each picture's name in the rows (P2R_PIC's label), by p2pic */
extern const char *const P2_PICS[6];

/* What the page shows, gathered: from src/p2.c and the hotspot, or made up
 * by a shot (--player2). `link` is the one it is on, or while off the one A
 * would start. */
typedef struct {
	p2_state    st;
	p2_link     link;
	bool        starting;   /* the hotspot coming up, or about to (A's wait) */
	bool        joining;    /* back from the hotspot, the Wi-Fi joining its network */
	bool        closing;    /* the stop's wait */
	unsigned    guests;
	int         players;
	const char *ssid, *pass, *qr, *url;
	/* The Wi-Fi network the handheld has joined (its name, "" for none),
	 * the game's PIN there, and the way Y takes (P2_NO_LINK: no Y) */
	const char *net, *pin;
	p2_link     other;
	/* The choices at the top: the phone among them where it is offered
	 * (plat_player2 and the game's core, p2_offered), Same Buttons on
	 * (`same`), and the one under the cursor (`cur`, a p2_choice) */
	bool        phone;
	bool        same;
	/* A pad on the handheld's USB port: the choice is there (`usb_can`: the
	 * handheld reads pads, plat_usb_pad), it is player 2 (`usb`), and one
	 * is plugged in now (`usb_in`) */
	bool        usb_can, usb, usb_in;
	int         cur;
	const char *local;     /* the ready name and the same path, over Wi-Fi */
} p2_view;

/* The choices the page has, in the order of its top, into `list`: Off, Same
 * Buttons, the USB pad where the handheld reads one, the phone where it is
 * offered. How many. */
int p2_view_choices(const p2_view *v, p2_choice list[P2PANEL_CHOICES]);
/* Where `c` is in that order, 0 (Off) for one the page has not */
int p2_view_index(const p2_view *v, p2_choice c);

/* Who plays player 2 as the view says it (p2_choice): a friend's phone while
 * its Player 2 is on, else Same Buttons or the USB pad when it is on, else
 * nobody */
p2_choice p2_view_chosen(const p2_view *v);

typedef struct {
	char how[192];
	char addr[96];
	char who[P2PANEL_STATUS][32];
	char col_small[192];
	char intro[192];
} p2_bufs;

/* The page's rows (p2_rows), in this order, which p2_panel reads back: the
 * code's text, the network and its password (or the game's PIN) with what
 * each is, the address, the line, the choices at the top (a name, ""
 * for none, in p2_view_choices' order; MENU_TICK as the value of the one in
 * force; live while it can be taken), the picture (its name, the column's sentence beside it; live
 * unless dimmed), the small line under the sentence, a line per player, and
 * the legend */
enum { P2R_QR, P2R_NET, P2R_PASS, P2R_ADDR, P2R_HOW, P2R_CHOICE, P2R_PIC = P2R_CHOICE + P2PANEL_CHOICES,
       P2R_SMALL, P2R_WHO };
#define P2_ROWS (P2R_WHO + P2PANEL_STATUS + 1)

/* The rows for view `v` into `rows` (P2_ROWS of them at most), their words
 * in `b`; `cable_hint` is the handheld's port's word about which cable
 * (src/usbport.h's, 0 for none). How many. */
int p2_rows(const p2_view *v, menu_row *rows, p2_bufs *b, str_id cable_hint);

#endif
