/* SPDX-License-Identifier: GPL-3.0-only */
/* The Player 2 page in every state (src/p2page.h, DESIGN.md 11.43): its
 * choices at the top (the one in force ticked, those that cannot be taken
 * not live, Cable while the USB cable is the way, two with no phone), the body of the
 * choice under the cursor (its line, its picture, its sentence and the
 * small one, the code's entries with the Game PIN on a network), a line per
 * player only under the phone while it is on, and the legend (A Choose,
 * Start or Stop, Y Switch Wi-Fi both ways, B Close); and in every language,
 * one name for it: never the old Multiplayer. No SDL: p2_rows' words only. */
#include <stdio.h>
#include <string.h>

#include "../src/i18n.h"
#include "../src/keyhints.h"
#include "../src/menu.h"
#include "../src/p2page.h"

static int fails;
#define CHECK(c, what) do { if (!(c)) { printf("  FAIL %s\n", what); fails++; } \
                            else printf("  ok   %s\n", what); } while (0)

static menu_row rows[P2_ROWS];
static p2_bufs bufs;
static int n;

/* A view as Player 2 has it on an NES game on a handheld with the phone:
 * off, the handheld's own Wi-Fi the way A would start, nothing joined */
static p2_view view(void)
{
	p2_view v;

	memset(&v, 0, sizeof v);
	v.st = P2_OFF;
	v.link = P2_HOTSPOT;
	v.other = P2_NO_LINK;
	v.players = 2;
	v.ssid = "ZyperOS-7A2B";
	v.pass = "q7mx-3kpa";
	v.qr = "WIFI:T:WPA;S:ZyperOS-7A2B;P:q7mx-3kpa;;";
	v.url = "10.42.1.1/play";
	v.phone = true;
	return v;
}

static void network(p2_view *v)
{
	v->link = P2_NETWORK;
	v->other = P2_HOTSPOT;
	v->net = "MyHome";
	v->pin = "4071";
	v->url = "192.168.1.73/play";
	v->qr = "http://192.168.1.73/play/#4071";
}

static p2_view built;

static void build(const p2_view *v)
{
	built = *v;
	n = p2_rows(v, rows, &bufs, 0);
}

static const char *lab(int i) { return rows[i].label ? rows[i].label : ""; }
static const char *val(int i) { return rows[i].value && !MENU_IS_MARK(rows[i].value) ? rows[i].value : ""; }

/* The legend of these hints, as keyhints_legend writes it */
static bool legend_is(const key_hint *h, int nh)
{
	char want[256];

	snprintf(want, sizeof want, "%s", keyhints_legend(h, nh));
	return !strcmp(lab(n - 1), want);
}

static bool choices_are(const char *a, const char *b, const char *c)
{
	return !strcmp(lab(P2R_CHOICE), a) && !strcmp(lab(P2R_CHOICE + 1), b) &&
	       !strcmp(lab(P2R_CHOICE + 2), c);
}

/* The choice with the tick (a p2_choice), -1 for none, 9 for two */
static int ticked(void)
{
	p2_choice list[P2PANEL_CHOICES];
	int k, at = -1;

	p2_view_choices(&built, list);
	for (k = 0; k < P2PANEL_CHOICES; k++)
		if (rows[P2R_CHOICE + k].value == MENU_TICK) at = at < 0 ? (int)list[k] : 9;
	return at;
}

/* The row of choice `c` at the page's top */
static const menu_row *choice(p2_choice c) { return &rows[P2R_CHOICE + p2_view_index(&built, c)]; }

static int whos(void) { return n - 1 - P2R_WHO; }

static void english(void)
{
	const key_hint close_only[] = { { "B", "Close" } };
	const key_hint choose[] = { { "A", "Choose" }, { "B", "Close" } };
	const key_hint start[] = { { "A", "Start" }, { "B", "Close" } };
	const key_hint start_y[] = { { "A", "Start" }, { "Y", "Switch Wi-Fi" }, { "B", "Close" } };
	const key_hint stop[] = { { "A", "Stop" }, { "B", "Close" } };
	const key_hint stop_y[] = { { "A", "Stop" }, { "Y", "Switch Wi-Fi" }, { "B", "Close" } };
	p2_view v;

	i18n_set(LANG_EN);
	printf("the choices at the top, and Off:\n");
	v = view();
	v.cur = P2_CHOICE_OFF;
	build(&v);
	CHECK(choices_are("Off", "Same Buttons", "Phone"), "Off, Same Buttons and Phone at the top");
	CHECK(ticked() == P2_CHOICE_OFF, "Off ticked, the one in force");
	CHECK(rows[P2R_CHOICE].live && rows[P2R_CHOICE + 1].live && rows[P2R_CHOICE + 2].live,
	      "all three can be taken");
	CHECK(!strcmp(lab(P2R_HOW), "Nobody plays player 2."), "Off's line: Nobody plays player 2.");
	CHECK(!strcmp(lab(P2R_PIC), "off") && !strcmp(val(P2R_PIC), "Only your buttons play, as player 1."),
	      "its picture, and its sentence");
	CHECK(!lab(P2R_QR)[0] && whos() == 0, "no code and no line for a player");
	CHECK(legend_is(close_only, 1), "the one in force: B Close alone");

	printf("Same Buttons:\n");
	v.cur = P2_CHOICE_SAME;
	build(&v);
	CHECK(!strcmp(lab(P2R_HOW), "One handheld, two players, in turns.") &&
	      !strcmp(lab(P2R_PIC), "same") &&
	      !strcmp(val(P2R_PIC), "Your buttons play player 1 and player 2 together.") &&
	      !strcmp(lab(P2R_SMALL), "Pass the handheld at each turn; nothing to press."),
	      "its line, picture, sentence and small line");
	CHECK(legend_is(choose, 2), "A Choose, B Close");
	v.same = true;
	build(&v);
	CHECK(ticked() == P2_CHOICE_SAME && legend_is(close_only, 1), "once on: ticked, B Close alone");
	v.cur = P2_CHOICE_OFF;
	build(&v);
	CHECK(ticked() == P2_CHOICE_SAME && legend_is(choose, 2), "Off under the cursor: A Choose");

	printf("the phone before A:\n");
	v = view();
	v.cur = P2_CHOICE_PHONE;
	build(&v);
	CHECK(!strcmp(lab(P2R_HOW), "A friend plays player 2 on a phone.") && !strcmp(lab(P2R_PIC), "phone") &&
	      rows[P2R_PIC].live &&
	      !strcmp(val(P2R_PIC), "A friend plays on their phone, on a Wi-Fi network just for this game.") &&
	      !strcmp(lab(P2R_SMALL), "A starts it; the code shows here."),
	      "its line, the phone's picture, the handheld's own Wi-Fi, and what A does");
	CHECK(legend_is(start, 2) && whos() == 0, "A Start, B Close, and no line for a player (no Player 2 · Off)");
	network(&v);
	build(&v);
	CHECK(!strcmp(val(P2R_PIC), "A friend on MyHome plays on their phone or computer."),
	      "on a network: a friend on MyHome");
	CHECK(legend_is(start_y, 3), "A Start, Y Switch Wi-Fi, B Close");

	printf("the phone on, on its own Wi-Fi and on a network:\n");
	v = view();
	v.st = P2_WAITING;
	v.cur = P2_CHOICE_PHONE;
	build(&v);
	CHECK(ticked() == P2_CHOICE_PHONE && !choice(P2_CHOICE_SAME)->live,
	      "Phone ticked, Same Buttons cannot be taken (the phone wins)");
	CHECK(!strcmp(lab(P2R_QR), v.qr) && !strcmp(lab(P2R_NET), "Network") && !strcmp(val(P2R_NET), "ZyperOS-7A2B") &&
	      !strcmp(lab(P2R_PASS), "Password") && !strcmp(val(P2R_PASS), "q7mx-3kpa") && !rows[P2R_PASS].live,
	      "its own Wi-Fi: the code, Network and Password");
	CHECK(!strcmp(lab(P2R_HOW), "Scan with your phone's camera; the game opens.") &&
	      !strcmp(lab(P2R_ADDR), "Or open 10.42.1.1/play"), "the line, and the address");
	CHECK(whos() == 1 && !strcmp(lab(P2R_WHO), "Player 2") && !strcmp(val(P2R_WHO), "Waiting"),
	      "a line for player 2: Waiting");
	CHECK(legend_is(stop, 2), "A Stop, B Close");
	v.other = P2_NETWORK;
	v.net = "MyHome";
	build(&v);
	CHECK(legend_is(stop_y, 3), "back to the network: Y Switch Wi-Fi, the same word both ways");
	network(&v);
	build(&v);
	CHECK(!strcmp(val(P2R_NET), "MyHome") && !strcmp(lab(P2R_PASS), "Game PIN") &&
	      !strcmp(val(P2R_PASS), "4071") && rows[P2R_PASS].live,
	      "on a network: the network's name and the Game PIN, at title size (never Password's place "
	      "read as the network's)");
	CHECK(legend_is(stop_y, 3), "to its own Wi-Fi: Y Switch Wi-Fi");
	v.url = "192.168.1.73/play/";
	v.local = "zyperos-2.local/play/";
	build(&v);
	CHECK(!strcmp(lab(P2R_ADDR), v.url) && !strcmp(val(P2R_ADDR), v.local),
	      "joined network gives the numeric address first and the active name second");
	CHECK(!strcmp(lab(P2R_QR), v.qr) && !strchr(lab(P2R_ADDR), '#') && !strchr(val(P2R_ADDR), '#'),
	      "the QR keeps the PIN and the two addresses omit it");
	v.local = NULL;
	build(&v);
	CHECK(!val(P2R_ADDR)[0] && strstr(lab(P2R_ADDR), v.url), "the number survives losing the name");
	v.guests = 1;
	v.st = P2_CONNECTED;
	build(&v);
	CHECK(!strcmp(val(P2R_WHO), "Connected"), "a friend in: Connected");

	printf("Off and Same Buttons while the phone is on:\n");
	v.cur = P2_CHOICE_OFF;
	build(&v);
	CHECK(!strcmp(lab(P2R_SMALL), "Choosing it stops your friend's Player 2.") && legend_is(choose, 2) &&
	      whos() == 0, "Off: choosing it stops the friend's, A Choose");
	v.cur = P2_CHOICE_SAME;
	build(&v);
	CHECK(!strcmp(lab(P2R_SMALL), "Your friend has player 2 now: choose Off first.") &&
	      legend_is(close_only, 1), "Same Buttons: choose Off first, and no A");

	printf("the cable:\n");
	v = view();
	v.link = P2_CABLE;
	v.url = "zyperos.local/play";
	v.cur = P2_CHOICE_PHONE;
	build(&v);
	CHECK(choices_are("Off", "Same Buttons", "Cable"),
	      "the third choice is Cable: the way, as the handheld cannot tell a computer from a phone on it");
	CHECK(!strcmp(lab(P2R_HOW), "A friend plays player 2 over the USB cable.") && !strcmp(lab(P2R_PIC), "cable") &&
	      !strcmp(val(P2R_PIC), "A friend plays on the computer, over the USB cable.") &&
	      !strcmp(lab(P2R_SMALL), "A starts it; the address shows here.") && legend_is(start, 2),
	      "before A: the cable's picture, the computer's browser, what A does, A Start");
	v.st = P2_WAITING;
	build(&v);
	CHECK(ticked() == P2_CHOICE_PHONE && !strcmp(lab(P2R_HOW), "Open zyperos.local/play on the computer.") &&
	      !strcmp(lab(P2R_PIC), "cable") && whos() == 1 && legend_is(stop, 2),
	      "on: the address to open, the cable's picture in the code's place, Waiting, A Stop");

	v.url = "10.55.0.2/play";
	build(&v);
	CHECK(!strcmp(lab(P2R_HOW), "Open 10.55.0.2/play on the computer.") && !*lab(P2R_QR), "USB number with no name or Wi-Fi QR");
	v.url = "zyperos-2.local/play";
	build(&v);
	CHECK(strstr(lab(P2R_HOW), v.url) && !*lab(P2R_QR), "USB uses a renamed responder");

	printf("a Pixel 2 with nothing to start it over:\n");
	v = view();
	v.link = P2_NO_LINK;
	v.cur = P2_CHOICE_PHONE;
	build(&v);
	CHECK(!rows[P2R_CHOICE + 2].live && rows[P2R_CHOICE].live && rows[P2R_CHOICE + 1].live,
	      "Phone cannot be taken; Off and Same Buttons can");
	CHECK(!strcmp(lab(P2R_PIC), "phone") && !rows[P2R_PIC].live &&
	      !strcmp(val(P2R_PIC), "Plug in a Wi-Fi adapter or a computer."),
	      "its picture dimmed, and what to plug in");
	CHECK(legend_is(close_only, 1), "no A: B Close alone");

	printf("its moments:\n");
	v = view();
	network(&v);
	v.st = P2_WAITING;
	v.closing = true;
	v.cur = P2_CHOICE_OFF;
	build(&v);
	CHECK(!strcmp(lab(P2R_HOW), "Stopping Player 2..."), "Off taken: the stop's line, whatever the cursor is on");
	v = view();
	v.st = P2_FAILED;
	v.cur = P2_CHOICE_PHONE;
	build(&v);
	CHECK(ticked() == P2_CHOICE_OFF && !strcmp(lab(P2R_HOW), "Player 2 had a problem and stopped.") &&
	      whos() == 0 && legend_is(start, 2), "after a failure: Off in force, the problem said, A Start");
	v = view();
	v.st = P2_WAITING;
	v.starting = true;
	v.cur = P2_CHOICE_PHONE;
	build(&v);
	CHECK(!strcmp(lab(P2R_HOW), "Starting the hotspot...") && !lab(P2R_QR)[0] &&
	      !strcmp(lab(P2R_PIC), "phone") && !strcmp(val(P2R_WHO), "Starting"),
	      "the hotspot's start: its line, the phone's picture in the code's place, Starting");

	printf("a game with no phone (the handheld or the core has none):\n");
	v = view();
	v.phone = false;
	v.cur = P2_CHOICE_SAME;
	build(&v);
	CHECK(choices_are("Off", "Same Buttons", ""), "Off and Same Buttons alone");
	v.cur = P2_CHOICE_PHONE;
	build(&v);
	CHECK(!strcmp(lab(P2R_HOW), "Nobody plays player 2."), "a cursor past them is on Off");
	v.cur = P2_CHOICE_USB;
	build(&v);
	CHECK(!strcmp(lab(P2R_HOW), "Nobody plays player 2."), "and so is one on the USB pad, where the handheld reads none");
}

/* The controller on the handheld's USB port, the fourth choice where the
 * handheld reads one */
static void usb_pad(void)
{
	const key_hint close_only[] = { { "B", "Close" } };
	const key_hint choose[] = { { "A", "Choose" }, { "B", "Close" } };
	p2_view v;

	i18n_set(LANG_EN);
	printf("the USB controller:\n");
	v = view();
	v.usb_can = true;
	v.cur = P2_CHOICE_USB;
	build(&v);
	CHECK(!strcmp(lab(P2R_CHOICE), "Off") && !strcmp(lab(P2R_CHOICE + 1), "Same Buttons") &&
	      !strcmp(lab(P2R_CHOICE + 2), "Controller") && !strcmp(lab(P2R_CHOICE + 3), "Phone"),
	      "four choices: Off, Same Buttons, Controller, Phone");
	CHECK(!choice(P2_CHOICE_USB)->live && !rows[P2R_PIC].live && !strcmp(lab(P2R_PIC), "usb") &&
	      !strcmp(val(P2R_PIC), "Plug in a USB controller.") && !lab(P2R_SMALL)[0] && legend_is(close_only, 1),
	      "none plugged in: it cannot be taken, its picture dimmed, what to plug in, B Close alone");
	CHECK(!strcmp(lab(P2R_HOW), "A friend plays player 2 on a USB controller."),
	      "its line says what it is, and that it is USB");
	v.usb_in = true;
	build(&v);
	CHECK(choice(P2_CHOICE_USB)->live && rows[P2R_PIC].live && ticked() == P2_CHOICE_OFF &&
	      !strcmp(val(P2R_PIC), "The controller plays player 2, your buttons player 1.") &&
	      !strcmp(lab(P2R_SMALL), "Off: both play player 1.") && legend_is(choose, 2) && whos() == 0,
	      "one plugged in: who plays what, what Off does, A Choose");
	v.usb = true;
	build(&v);
	CHECK(ticked() == P2_CHOICE_USB && legend_is(close_only, 1) && whos() == 0 && rows[P2R_PIC].live &&
	      !strcmp(val(P2R_PIC), "The controller plays player 2, your buttons player 1.") &&
	      !strcmp(lab(P2R_SMALL), "Off: both play player 1."),
	      "once on: ticked, the same sentences in the same place, B Close alone");
	v.usb_in = false;
	build(&v);
	CHECK(ticked() == P2_CHOICE_USB && choice(P2_CHOICE_USB)->live && !rows[P2R_PIC].live && whos() == 0 &&
	      !strcmp(val(P2R_PIC), "Plug in a USB controller.") &&
	      !strcmp(lab(P2R_SMALL), "It is player 2 again once plugged in."),
	      "pulled out: still the choice, what to plug in, and that it waits");

	printf("the USB controller and the others:\n");
	v.usb_in = true;
	v.cur = P2_CHOICE_OFF;
	build(&v);
	CHECK(legend_is(choose, 2) && !strcmp(val(P2R_PIC), "Your buttons and the controller play player 1."),
	      "Off under the cursor: A Choose, and what the controller does then");
	v.usb = false;
	build(&v);
	CHECK(ticked() == P2_CHOICE_OFF && !strcmp(val(P2R_PIC), "Your buttons and the controller play player 1.") &&
	      !lab(P2R_SMALL)[0], "Off in force with one in: both play player 1");
	v.usb_in = false;
	build(&v);
	CHECK(!strcmp(val(P2R_PIC), "Only your buttons play, as player 1."), "and with none in, Off's own sentence");
	/* A friend's phone on: the phone wins, as over Same Buttons */
	v.st = P2_CONNECTED;
	v.guests = 1;
	v.usb_in = true;
	v.cur = P2_CHOICE_USB;
	build(&v);
	CHECK(ticked() == P2_CHOICE_PHONE && !choice(P2_CHOICE_USB)->live && !choice(P2_CHOICE_SAME)->live &&
	      !rows[P2R_PIC].live && !strcmp(val(P2R_PIC), "Your buttons and the controller play player 1.") &&
	      !strcmp(lab(P2R_SMALL), "Your friend has player 2 now: choose Off first.") &&
	      legend_is(close_only, 1) && whos() == 0,
	      "the phone on: the controller cannot be taken, it is player 1's, choose Off first, no A");
	v.cur = P2_CHOICE_PHONE;
	build(&v);
	CHECK(!strcmp(lab(P2R_HOW), "Scan with your phone's camera; the game opens.") && whos() == 1,
	      "the phone's own page is as it was, the fourth choice");
	/* No phone here, a controller read: three choices, the controller last */
	v = view();
	v.phone = false;
	v.usb_can = v.usb_in = true;
	v.cur = P2_CHOICE_USB;
	build(&v);
	CHECK(choices_are("Off", "Same Buttons", "Controller") && !lab(P2R_CHOICE + 3)[0] && legend_is(choose, 2),
	      "a handheld with no phone: Off, Same Buttons, Controller");
	CHECK(p2_view_index(&v, P2_CHOICE_USB) == 2 && p2_view_index(&v, P2_CHOICE_PHONE) == 0,
	      "the cursor's place follows the choices the page has");
}

/* One name in every language: no row of any state says the old
 * Multiplayer (play.name's words before 1.1.2) */
static void one_name(void)
{
	static const char *const old[] = { "Multiplayer", "多人游戏", "Multijugador", "Multijogador",
	                                   "Multijoueur", "Mehrspieler", "マルチプレイ", "Multigiocatore",
	                                   "multiplayer", NULL };
	int l, kind, i, k, said = 0;

	printf("one name, Player 2, in every language:\n");
	for (l = 0; l < LANG_COUNT; l++) {
		i18n_set((lang)l);
		for (kind = 0; kind < 12; kind++) {
			p2_view v = view();

			v.cur = kind % 3;
			if (kind >= 3) v.st = P2_WAITING;
			if (kind >= 6) network(&v);
			if (kind >= 9) { v.link = P2_CABLE; v.url = "zyperos.local/play"; }
			build(&v);
			for (i = 0; i < n; i++)
				for (k = 0; old[k]; k++)
					if (strstr(lab(i), old[k]) || strstr(val(i), old[k])) said++;
			if (strcmp(lab(P2R_CHOICE + 1), T(S_PLAYER2_SAME))) said++;
		}
	}
	i18n_set(LANG_EN);
	CHECK(said == 0, "no state says Multiplayer, and Same Buttons is its own word, in all eight");
	/* ...and the friend's page (res/web/i18n, tools/i18n.py's): its name,
	 * the host's stop and the PIN's lock */
	said = 0;
	for (l = 0; l < LANG_COUNT; l++) {
		char path[64], text[65536];
		size_t got = 0;
		FILE *f;

		snprintf(path, sizeof path, "res/web/i18n/%s.js", lang_code((lang)l));
		f = fopen(path, "r");
		if (!f) { said++; continue; }
		got = fread(text, 1, sizeof text - 1, f);
		fclose(f);
		text[got] = '\0';
		for (k = 0; old[k]; k++)
			if (strstr(text, old[k])) said++;
	}
	CHECK(said == 0, "the friend's page says Player 2 too, in all eight");
}

int main(void)
{
	english();
	usb_pad();
	one_name();
	if (fails) {
		printf("p2page: %d failed\n", fails);
		return 1;
	}
	printf("ok: the Player 2 page says each state as it should\n");
	return 0;
}
