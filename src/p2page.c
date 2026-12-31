/* SPDX-License-Identifier: GPL-3.0-only */
/* The Player 2 page's words and parts. See p2page.h. */
#include "p2page.h"

#include <stdio.h>
#include <string.h>

#include "keyhints.h"

const char *const P2_PICS[6] = { "", "off", "same", "phone", "cable", "usb" };

p2_choice p2_view_chosen(const p2_view *v)
{
	if (v->st == P2_WAITING || v->st == P2_CONNECTED) return P2_CHOICE_PHONE;
	return v->same ? P2_CHOICE_SAME : v->usb ? P2_CHOICE_USB : P2_CHOICE_OFF;
}

int p2_view_choices(const p2_view *v, p2_choice list[P2PANEL_CHOICES])
{
	int n = 0;

	list[n++] = P2_CHOICE_OFF;
	list[n++] = P2_CHOICE_SAME;
	if (v->usb_can) list[n++] = P2_CHOICE_USB;
	if (v->phone) list[n++] = P2_CHOICE_PHONE;
	return n;
}

int p2_view_index(const p2_view *v, p2_choice c)
{
	p2_choice list[P2PANEL_CHOICES];
	int i, n = p2_view_choices(v, list);

	for (i = 0; i < n; i++)
		if (list[i] == c) return i;
	return 0;
}

int p2_rows(const p2_view *v, menu_row *rows, p2_bufs *b, str_id cable_hint)
{
	const bool on = v->st == P2_WAITING || v->st == P2_CONNECTED;
	const bool net = v->link == P2_NETWORK, cable = v->link == P2_CABLE;
	const bool busy = v->starting || v->joining || v->closing;
	const p2_choice chosen = p2_view_chosen(v);
	p2_choice list[P2PANEL_CHOICES];
	const int nchoice = p2_view_choices(v, list);
	/* The one under the cursor, Off for one this page has not */
	const p2_choice cur = list[p2_view_index(v, (p2_choice)v->cur)];
	/* Under the phone: its own page while it is on, on its way, or after a
	 * failure; before it starts, what it is */
	const bool phone_page = cur == P2_CHOICE_PHONE && (on || busy || v->st == P2_FAILED);
	const bool code = phone_page && on && (v->link == P2_HOTSPOT || net) && !busy && v->qr && v->qr[0];
	const char *col_big = NULL;
	p2pic pic = P2PIC_NONE;
	bool pic_dim = false;
	const char *legend;
	key_hint h[3];
	int n = 0, k, nh = 0;

	b->col_small[0] = '\0';
	/* The line under the top. The stop's moment says so whatever is under
	 * the cursor (A on Off stops it too), the hotspot's that the Wi-Fi is
	 * coming back */
	if (v->closing && v->link == P2_HOTSPOT) snprintf(b->how, sizeof b->how, "%s", T(S_XFER_CLOSING_HOTSPOT));
	else if (v->closing) snprintf(b->how, sizeof b->how, "%s", T(S_PLAYER2_STOPPING));
	else if (cur == P2_CHOICE_OFF) snprintf(b->how, sizeof b->how, "%s", T(S_PLAYER2_OFF_HOW));
	else if (cur == P2_CHOICE_SAME) snprintf(b->how, sizeof b->how, "%s", T(S_PLAYER2_SAME_HOW));
	else if (cur == P2_CHOICE_USB) snprintf(b->how, sizeof b->how, "%s", T(S_PLAYER2_USB_HOW));
	else if (v->starting) snprintf(b->how, sizeof b->how, "%s", T(S_XFER_STARTING_HOTSPOT));
	else if (v->joining) snprintf(b->how, sizeof b->how, T(S_PLAYER2_JOINING), v->net ? v->net : "");
	else if (v->st == P2_FAILED) snprintf(b->how, sizeof b->how, "%s", T(S_PLAYER2_FAILED));
	else if (code) snprintf(b->how, sizeof b->how, "%s", T(S_PLAYER2_SCAN));
	/* The cable's current name, or its number while the name is unavailable. */
	else if (on && cable) snprintf(b->how, sizeof b->how, T(S_PLAYER2_CABLE), v->url);
	else snprintf(b->how, sizeof b->how, "%s", T(cable ? S_PLAYER2_CABLE_HOW : S_PLAYER2_PHONE_HOW));
	/* On the cable, the port's word about which cable, where it has one
	 * (usbport.h: a host by default, whose USB-C to USB-C cable makes the
	 * computer wait), as File Transfer's way in says it: after the address
	 * while it is on, under the sentence before */
	if (cur == P2_CHOICE_PHONE && on && cable && !v->closing && cable_hint) {
		size_t at = strlen(b->how);

		snprintf(b->how + at, sizeof b->how - at, " %s", T(cable_hint));
	}

	/* The body beside the picture, for a choice that is not the phone's own
	 * page *(the lab's words, 2026-12-10)* */
	if (cur == P2_CHOICE_OFF) {
		pic = P2PIC_OFF;
		/* With a pad plugged in, Off is the pad as player 1 too, beside
		 * the handheld's buttons, and the sentence says both */
		col_big = T(v->usb_can && v->usb_in ? S_PLAYER2_USB_P1 : S_PLAYER2_OFF_BODY);
		if (on) snprintf(b->col_small, sizeof b->col_small, "%s", T(S_PLAYER2_OFF_STOPS));
	} else if (cur == P2_CHOICE_SAME) {
		pic = P2PIC_SAME;
		col_big = T(S_PLAYER2_SAME_BODY);
		snprintf(b->col_small, sizeof b->col_small, "%s", T(on ? S_PLAYER2_SAME_TAKEN : S_PLAYER2_SAME_PASS));
	} else if (cur == P2_CHOICE_USB) {
		/* The handheld and the cord from its foot, player 2 at the cord's
		 * end. With nothing plugged in, dimmed, and what to plug in: before
		 * A, and after it for a pad that was pulled out, which is waited
		 * for (no line of its own under the sentence, so the sentence
		 * stays where it is in every state). While the phone has player 2, the pad is player 1's, as
		 * with Off. */
		pic = P2PIC_USB;
		pic_dim = !v->usb_in || on;
		col_big = T(!v->usb_in ? S_PLAYER2_USB_NONE : on ? S_PLAYER2_USB_P1 : S_PLAYER2_USB_BODY);
		/* The small line: what Off does with it, before A and after; for
		 * one that was pulled out, that the choice waits for it */
		if (on) snprintf(b->col_small, sizeof b->col_small, "%s", T(S_PLAYER2_SAME_TAKEN));
		else if (v->usb_in) snprintf(b->col_small, sizeof b->col_small, "%s", T(S_PLAYER2_USB_OFF));
		else if (v->usb) snprintf(b->col_small, sizeof b->col_small, "%s", T(S_PLAYER2_USB_BACK));
	} else if (!phone_page) {
		/* The phone before it starts: what it is, and what A does; with
		 * nothing to start it over (no adapter, no computer, no network)
		 * the picture dimmed and what to plug in */
		pic = cable ? P2PIC_CABLE : P2PIC_PHONE;
		if (v->link == P2_NO_LINK) {
			pic_dim = true;
			col_big = T(S_PLAYER2_NO_LINK);
		} else {
			col_big = cable ? T(S_PLAYER2_INTRO_CABLE) : net ? NULL : T(S_PLAYER2_INTRO_WIFI);
			if (net) {
				snprintf(b->intro, sizeof b->intro, T(S_PLAYER2_INTRO_NETWORK), v->net ? v->net : "");
				col_big = b->intro;
			}
			snprintf(b->col_small, sizeof b->col_small, "%s", T(cable ? S_PLAYER2_START_CABLE : S_PLAYER2_START_CODE));
			if (cable && cable_hint) {
				size_t at = strlen(b->col_small);

				snprintf(b->col_small + at, sizeof b->col_small - at, " %s", T(cable_hint));
			}
		}
	} else if (!code) {
		/* The phone's page with no code to show (its start, its stop, the
		 * cable, a failure): its picture keeps the code's place */
		pic = cable ? P2PIC_CABLE : P2PIC_PHONE;
	}

	/* On the network the code opens the page with the PIN in it, and beside
	 * it the network's name and the game's PIN where the hotspot's network
	 * and password are, the PIN named as the game's own so it never reads as
	 * the network's password (`live` says the value is the PIN, drawn at
	 * title size) */
	rows[n++] = (menu_row){ code ? v->qr : "", NULL, false };
	rows[n++] = (menu_row){ T(S_HOTPANEL_NETWORK), code ? (net ? v->net : v->ssid) : NULL, false };
	if (net) rows[n++] = (menu_row){ T(S_PLAYER2_PIN), code ? v->pin : NULL, true };
	else rows[n++] = (menu_row){ T(S_PANEL_PASSWORD), code ? v->pass : NULL, false };
	/* The address too: on the hotspot for a phone whose sign-in page does
	 * not open by itself once it joined, on the network for a computer or a
	 * phone that types it (the PIN then asked on the page); the page's own,
	 * which p2d lets in */
	b->addr[0] = '\0';
	if (code) snprintf(b->addr, sizeof b->addr, T(S_PLAYER2_OR_OPEN), v->url);
	if (code && v->local && *v->local)
		rows[n++] = (menu_row){ v->url, v->local, false };
	else rows[n++] = (menu_row){ b->addr, NULL, false };
	rows[n++] = (menu_row){ b->how, NULL, false };
	/* The choices: Off, Same Buttons, the USB pad where the handheld reads
	 * one, and the phone where it is offered,
	 * named Cable while the USB cable is the way: there the handheld is the
	 * USB device and cannot tell what host is on the other end (a computer,
	 * or a phone on a USB-C-to-A adapter), so the choice names the way, as
	 * Phone does. Neither of the two before it can be taken while the
	 * phone's Player 2 is on (the phone wins), nor the phone with nothing
	 * to start it over, nor the pad with none plugged in */
	for (k = 0; k < P2PANEL_CHOICES; k++) {
		const p2_choice c = k < nchoice ? list[k] : P2_CHOICE_OFF;
		const char *name = k >= nchoice ? ""
		                 : c == P2_CHOICE_OFF ? T(S_MENU_OFF_TITLE)
		                 : c == P2_CHOICE_SAME ? T(S_PLAYER2_SAME)
		                 : c == P2_CHOICE_USB ? T(S_PLAYER2_USB)
		                 : T(cable ? S_PLAYER2_CABLE_WORD : S_PLAYER2_PHONE);
		const bool dead = ((c == P2_CHOICE_SAME || c == P2_CHOICE_USB) && on) ||
		                  (c == P2_CHOICE_USB && !v->usb_in && !v->usb) ||
		                  (c == P2_CHOICE_PHONE && !on && v->link == P2_NO_LINK);

		rows[n++] = (menu_row){ name, k < nchoice && c == chosen ? MENU_TICK : NULL, !dead };
	}
	rows[n++] = (menu_row){ P2_PICS[pic], col_big, !pic_dim };
	rows[n++] = (menu_row){ b->col_small, NULL, false };
	/* A line for each player a friend can be, under the phone while it is
	 * on or on its way: player 2 on the NES, and on a system with more, 3
	 * and 4 the same way */
	for (k = 0; phone_page && v->st != P2_FAILED && k + 2 <= v->players && k < P2PANEL_STATUS; k++) {
		const char *st = v->starting || v->joining ? T(S_HOTPANEL_STARTING)
		               : !on ? T(S_MENU_OFF)
		               : v->guests & (1u << k) ? T(S_PLAYER2_CONNECTED) : T(S_PLAYER2_WAITING);

		snprintf(b->who[k], sizeof b->who[k], T(S_PLAYER2_PLAYER), k + 2);
		rows[n++] = (menu_row){ b->who[k], st, false };
	}
	/* A: under the phone while it is on, Stop ("stop", since "turn off" and
	 * "close" are one word in Chinese); on another choice that can be taken,
	 * Choose, or Start for the phone, which starts at once. Y the other
	 * Wi-Fi way under the phone, the same word both ways (the page says
	 * which one is on). B closes. */
	if (cur == P2_CHOICE_PHONE && on) h[nh++] = (key_hint){ "A", T(S_KEYHINT_STOP) };
	else if (cur != chosen && rows[P2R_CHOICE + p2_view_index(v, cur)].live)
		h[nh++] = (key_hint){ "A", T(cur == P2_CHOICE_PHONE ? S_KEYHINT_START : S_KEYHINT_CHOOSE) };
	if (cur == P2_CHOICE_PHONE && v->other != P2_NO_LINK)
		h[nh++] = (key_hint){ "Y", T(S_KEYHINT_SWITCH_WIFI) };
	h[nh++] = (key_hint){ "B", T(S_KEYHINT_CLOSE) };
	legend = keyhints_legend(h, nh);
	rows[n++] = MENU_NOTE(legend);
	return n;
}
