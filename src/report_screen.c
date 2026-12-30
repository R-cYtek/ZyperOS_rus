/* SPDX-License-Identifier: GPL-3.0-only */
/* MENU > Help > Report a Bug, and Suggest an Idea. See report_screen.h;
 * the page is src/codepage.c's, the link src/reportlink.c's, the logs
 * src/reportsend.c's. */
#include "report_screen.h"

#include "aout_route.h"
#include "codepage.h"
#include "confirmq.h"
#include "keyhints.h"
#include "lastboot.h"
#include "levels.h"
#include "net.h"
#include "panel.h"
#include "platform.h"
#include "posename.h"
#include "reportcard.h"
#include "reportlink.h"
#include "reportsend.h"
#include "sys_menu.h"    /* sys_menu_bytes */
#include "ui.h"
#include "uisound.h"
#include "wifi.h"
#include "zyperdraw.h"   /* idle_due */
#ifdef ZYPEROS_DESK
#include "device/desk.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* The address the screen shows under its line, to type where a code
 * cannot be read: the Board's, without its scheme */
#define REPORT_ADDR "zyperos.com/board"

/* ---- the facts ----------------------------------------------------------- */

typedef struct {
	char board[64];       /* zyperos.board= of the kernel's line, "" none */
	char restart[64];     /* the Last Restart code as About shows it, "" none */
	char ticket[16];      /* the Board's ticket for the logs sent, "" none */
	char link[320];
} report_facts_now;

static void facts_read(report_facts_now *f)
{
	char line[1024] = "";
	FILE *c;

	memset(f, 0, sizeof *f);
	/* The kernel's line names the board on the R36S family's cards (its
	 * boot script, from what ZyperOS Installer wrote); plat_flag points a
	 * host's check at a stand-in */
	if ((c = fopen(plat_flag("/proc/cmdline"), "r"))) {
		if (!fgets(line, sizeof line, c)) line[0] = '\0';
		fclose(c);
	}
	report_board_from_cmdline(line, f->board, sizeof f->board);
	if (!lastboot_about(f->restart, sizeof f->restart)) f->restart[0] = '\0';
}

/* The screen's link: Report a Bug's, or with `idea` Suggest an Idea's (the
 * form on an idea, no restart code, no logs) */
static void facts_link(report_facts_now *f, bool idea)
{
	report_facts rf = { plat_profile()->id, ZYPEROS_VERSION, f->board[0] ? f->board : NULL,
	                    !idea && f->restart[0] ? f->restart : NULL, !idea && f->ticket[0] ? f->ticket : NULL,
	                    "r", idea ? "i" : NULL };

	if (report_link(report_board_base(), &rf, f->link, sizeof f->link) < 0)
		snprintf(f->link, sizeof f->link, "%s", report_board_base());
}

/* ---- the logs (src/reportsend.h) ----------------------------------------- */

/* Why the logs are on the card, for the status line's words */
enum { WHY_RADIOLESS, WHY_WIFI, WHY_PHONE };

static struct {
	bool     idea;        /* Suggest an Idea: the code alone, no logs */
	bool     tried;       /* this visit has started its logs: once a visit */
	int      why;         /* why they went on the card (WHY_*) */
	bool     saved_here;  /* this visit put them on the card */
	bool     page_sent;   /* File Transfer's page sent them, the card's copy gone */
	bool     link_up;     /* USB File Transfer has its way (xfer_link_up) */
	bool     wifi_off;    /* Wi-Fi was off when last looked at: Y turns it on, else opens its list */
	unsigned link_at;     /* when that was looked at */
	report_facts_now f;
} g_rl;

/* No way out: the same pack on the card, with the code's link
 * (src/reportsend.h) */
static void logs_save(int why)
{
	g_rl.why = why;
	g_rl.saved_here = true;
	fprintf(stderr, "report: no way out (%s), the logs go on the card\n",
	        why == WHY_PHONE ? "the phone's data declined" : why == WHY_WIFI ? "no Wi-Fi" : "no radio");
	reportsend_save(g_rl.f.link);
}

/* Wi-Fi on and a network joined: the saved one where Wi-Fi is off and one is
 * saved (as Splore's question does), else MENU > Wi-Fi's list to pick one.
 * True online, and the logs started. */
static bool logs_wifi(app *a)
{
	wifi_join_any(a);
	if (!a->running) return false;
	g_rl.wifi_off = !wifi_to_be_on();
	if (reportsend_way() != RS_WAY_FREE) return false;
	fprintf(stderr, "report: online now, the logs go to the Board\n");
	g_rl.tried = true;
	reportsend_start(!g_rl.saved_here);
	return true;
}

/* Y's job now: none, Wi-Fi, or USB File Transfer, while the logs are on the
 * card (or could not go there) */
enum { RY_NONE, RY_WIFI, RY_USB };

/* A host shot's radio (report_shot): -1 the handheld's own */
static int g_radio_pose = -1;

static bool has_radio(void)
{
	return g_radio_pose >= 0 ? g_radio_pose : plat_has_wifi();
}

static int y_job(void)
{
	rs_stage st = reportsend_stage();

	if (g_rl.idea || g_rl.page_sent) return RY_NONE;
	if (st != RS_SAVED && !(st == RS_FAILED && reportsend_to_card())) return RY_NONE;
	if (has_radio()) return RY_WIFI;
	return g_rl.link_up ? RY_USB : RY_NONE;
}

/* A frame's look at the logs: started at once on Wi-Fi, then followed to
 * the Board's answer, whose ticket goes into the link */
static void logs_step(void)
{
	rs_stage was = reportsend_stage();

	if (g_rl.idea) return;
	if (!g_rl.tried && was == RS_NONE && reportsend_way() == RS_WAY_FREE) {
		g_rl.tried = true;
		reportsend_start(true);
	}
	if (reportsend_step() == RS_SENT && was != RS_SENT) {
		/* the link with its ticket, and the code drawn again from it */
		snprintf(g_rl.f.ticket, sizeof g_rl.f.ticket, "%s", reportsend_ticket());
		facts_link(&g_rl.f, false);
		uisound_play(DS_SOUND_REWARD);
		/* sent after all (Wi-Fi joined from here): the card's copy is
		 * this visit's, and not wanted now */
		if (g_rl.saved_here) {
			reportsend_card_remove();
			g_rl.saved_here = false;
		} else if (reportsend_has_saved()) {
			/* a visit's before, which went in these: File Transfer's
			 * page offers it no more */
			reportsend_card_aside();
		}
	}
	/* USB File Transfer's way, for Y, looked at twice a second while the
	 * logs are on the card of a handheld with no radio */
	if (!has_radio() && reportsend_stage() == RS_SAVED && plat_now_ms() - g_rl.link_at >= 500) {
		g_rl.link_at = plat_now_ms();
		g_rl.link_up = xfer_link_up();
	}
}

/* The same under what SELECT opens: the pack made meanwhile goes at once,
 * and its ticket is in the code when the player is back */
static void logs_under(app *a)
{
	(void)a;
	logs_step();
}

static void logs_end(void)
{
	reportsend_end();
	memset(&g_rl, 0, sizeof g_rl);
}

/* ---- the screen ---------------------------------------------------------- */

static const char *screen_legend(void)
{
	static char packed[320];
	key_hint h[3];
	int n = 0, y = y_job();

	/* Y while the logs are on the card, the page's second action: Wi-Fi to
	 * send them, or USB File Transfer, whose page sends them through a
	 * computer */
	if (y == RY_WIFI) h[n++] = (key_hint){ "Y", g_rl.wifi_off ? T(S_REPORT_WIFI_ON) : T(S_MENU_WIFI) };
	else if (y == RY_USB) h[n++] = (key_hint){ "Y", XFER_NAME_CABLE };
	/* X, the details of the report. Suggest an Idea sends nothing: B alone */
	if (!g_rl.idea) h[n++] = (key_hint){ "X", T(S_REPORT_WHAT) };
	h[n++] = (key_hint){ "B", T(S_REPORT_KEY_BACK) };
	keyhints_pack(h, n, packed, sizeof packed);
	return packed;
}

/* The page (src/codepage.h): under the title how the logs go, and beside the
 * code what to do and the Board's address for a computer. The code is
 * anybody's until the logs' ticket is in it. */
static codepage report_page(void)
{
	static char computer[96];
	codepage p = { .title = T(g_rl.idea ? S_REPORT_IDEA_ROW : S_REPORT_ROW), .sub = "", .legend = screen_legend(),
	               .qr = g_rl.f.link, .open = !g_rl.f.ticket[0] };

	switch (g_rl.idea ? RS_NONE : reportsend_stage()) {
	case RS_PACKING:
	case RS_SENDING:
		p.sub = T(reportsend_stage() == RS_PACKING && reportsend_to_card() ? S_REPORT_SAVING : S_REPORT_SENDING);
		p.state = CODEPAGE_WAITS;
		break;
	case RS_SENT:
		p.sub = T(S_REPORT_SENT);
		p.state = CODEPAGE_HERE;
		break;
	case RS_FAILED:
		p.sub = T(reportsend_to_card() ? S_REPORT_NOT_SAVED : S_REPORT_NOT_SENT);
		p.state = CODEPAGE_WARN;
		break;
	case RS_LIMIT:
		p.sub = T(S_REPORT_LIMIT);
		p.state = CODEPAGE_WARN;
		break;
	case RS_SAVED:
		/* File Transfer's page sent them while it was open from here */
		p.sub = T(g_rl.page_sent ? S_REPORT_SENT : g_rl.why == WHY_RADIOLESS ? S_REPORT_SAVED : S_REPORT_SAVED_NO_WIFI);
		p.state = CODEPAGE_HERE;
		break;
	case RS_NONE:
		break;
	}
	snprintf(computer, sizeof computer, T(S_MESH_COMPUTER_LINK), "");
	p.part[p.n++] = (codepage_part){ CODEPAGE_WORDS, NULL, T(g_rl.idea ? S_REPORT_IDEA_SCAN : S_REPORT_SCAN), NULL };
	p.part[p.n++] = (codepage_part){ CODEPAGE_ADDRESS, computer, REPORT_ADDR, NULL };
	return p;
}

static void report_show(app *a)
{
	const codepage p = report_page();

	codepage_show(a, &p);
}

/* ---- What It Sends ------------------------------------------------------- */

#define SENDS_ROWS 8

static int sends_rows(menu_row *rows, char *board, size_t bn, char *size, size_t sn)
{
	int n = 0;

	rows[n++] = (menu_row){ T(S_REPORT_HANDHELD), plat_profile()->name, false };
	/* The board, where the kernel's line names one (the R36S family) */
	if (g_rl.f.board[0]) {
		if (!strncmp(g_rl.f.board, "panel:", 6))
			snprintf(board, bn, T(S_REPORT_PANEL_VALUE), g_rl.f.board + 6);
		else if (!strncmp(g_rl.f.board, "clone:", 6))
			snprintf(board, bn, "%s", g_rl.f.board + 6);
		else
			snprintf(board, bn, "%s", g_rl.f.board);
		rows[n++] = (menu_row){ T(S_REPORT_BOARD), board, false };
	}
	rows[n++] = (menu_row){ T(S_ABOUT_VERSION), ZYPEROS_VERSION, false };
	if (g_rl.f.restart[0]) rows[n++] = (menu_row){ T(S_LASTBOOT_ROW), g_rl.f.restart, false };
	if (reportsend_stage() == RS_SENT) {
		sys_menu_bytes((unsigned long long)reportsend_bytes(), size, sn);
		rows[n++] = (menu_row){ T(S_REPORT_LOGS), size, false };
	} else if (reportsend_stage() == RS_SAVED && !g_rl.page_sent) {
		/* on the card (the screen's line says so): the folder, to find
		 * them there. A row, as the panel holds five rows and no more
		 * on the R36S family's cards with a Last Restart code; and the
		 * folder alone, as with the file's name it is wider than the
		 * panel */
		rows[n++] = (menu_row){ T(S_REPORT_LOGS), REPORT_CARD_DIR, false };
	}
	return n;
}

static void sends_draw(app *a)
{
	menu_row rows[SENDS_ROWS];
	char board[80], size[32];
	int n = sends_rows(rows, board, sizeof board, size, sizeof size);

	menu_draw_caption(a, T(S_REPORT_WHAT), rows, n, -1, 0, MENU_ZYPEROS, NULL, false, 0, NULL);
}

/* X: its own panel, read-only as About's pages are, with no legend (they
 * have none) so its five rows fit; B or X goes back. The logs go on meanwhile.
 * True when the handheld powered off from it. */
static bool sends_screen(app *a)
{
	bool done = false;
	int lv = panel_open();
	float k;

	while (!done && !want_quit && a->running) {
		plat_input_poll(&a->in);
		mp4_poll();
		aout_apply(false);
		if (a->in.quit_requested) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) {
			logs_end();
			power_off(a);
			return true;
		}
		if (menu_leaving(a)) done = true;
		if (a->in.pressed[IN_X]) {
			uisound_play(DS_SOUND_BACK);
			done = true;
		}
		page_select(a, &(select_page){ .step = logs_under });
		levels_keys(&a->in, BOOST_HIDE);
		logs_step();

		if (!panel_frame(a, lv, &k)) continue;
		tick_tint(a);
		tick_theme(a);
		draw_shelf(a);
		ui_scrim_k(a->r, 0, k);
		sends_draw(a);
#ifdef ZYPEROS_DESK
		desk_note_focus(T(S_REPORT_WHAT), 0, "");
#endif
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	panel_close(a, lv, false);
	return false;
}

/* Report a Bug, or with `idea` Suggest an Idea */
static void code_screen(app *a, bool idea)
{
	bool done = false, drawn = false;
	int lv = panel_open();
	float k;

	memset(&g_rl, 0, sizeof g_rl);
	g_rl.idea = idea;
	facts_read(&g_rl.f);
	facts_link(&g_rl.f, idea);
	/* about.txt's shelves and Auto Off, as Download logs writes them */
	g_logs_app = a;
	while (!done && !want_quit && a->running) {
		plat_input_poll(&a->in);
		mp4_poll();
		aout_apply(false);
		if (a->in.quit_requested) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) {
			logs_end();
			power_off(a);
			return;
		}
		if (menu_leaving(a)) done = true;
		page_select(a, &(select_page){ .step = logs_under });
		if (!done && !idea && a->in.pressed[IN_X]) {
			uisound_play(DS_SOUND_ACCEPT);
			if (sends_screen(a)) return;
			if (!a->running) break;
			continue;
		}
		if (!done && a->in.pressed[IN_Y] && y_job() != RY_NONE) {
			uisound_play(DS_SOUND_ACCEPT);
			if (y_job() == RY_WIFI) {
				logs_wifi(a);
			} else {
				/* its page sends them through the computer, and removes
				 * the card's copy once the Board has them */
				xfer_screen(a);
				if (reportsend_stage() == RS_SAVED && !reportsend_card_info(NULL, 0, NULL, NULL)) {
					fprintf(stderr, "report: File Transfer's page sent the logs\n");
					g_rl.page_sent = true;
					g_rl.saved_here = false;
					uisound_play(DS_SOUND_REWARD);
				}
			}
			if (!a->running) break;
			continue;
		}
		levels_keys(&a->in, BOOST_HIDE);
		/* No Wi-Fi joined (Wi-Fi sends them at once, logs_step): the
		 * code's panel at rest under it first, then once a visit online
		 * through a phone its data only on a yes; Wi-Fi off on a
		 * handheld that has it, a question to turn it on; and where the
		 * logs cannot go, on the card */
		if (!idea && !g_rl.tried && reportsend_stage() == RS_NONE && drawn && reportsend_way() != RS_WAY_FREE) {
			rs_way way = reportsend_way();
			char text[512];

			g_rl.tried = true;
			g_rl.wifi_off = has_radio() && !wifi_to_be_on();
			if (way == RS_WAY_METERED) {
				cq_text(CQ_REPORT_METERED, text, sizeof text);
				if (confirm_ask(a, CQ_REPORT_METERED, text)) {
					fprintf(stderr, "report: the logs go over the phone's data, as asked\n");
					reportsend_start(true);
				} else if (a->running) {
					fprintf(stderr, "report: not over the phone's data\n");
					logs_save(WHY_PHONE);
				}
			} else if (g_rl.wifi_off) {
				cq_text(CQ_REPORT_WIFI, text, sizeof text);
				if (!confirm_ask(a, CQ_REPORT_WIFI, text) || !logs_wifi(a)) {
					if (a->running) logs_save(WHY_WIFI);
				}
			} else {
				logs_save(has_radio() ? WHY_WIFI : WHY_RADIOLESS);
			}
			if (!a->running) break;
			continue;
		}
		logs_step();

		if (!panel_frame(a, lv, &k)) continue;
		tick_tint(a);
		tick_theme(a);
		draw_shelf(a);
		ui_scrim_k(a->r, 0, k);
		report_show(a);
		drawn = true;
#ifdef ZYPEROS_DESK
		/* tools/desk's `state`: the screen's name, and the logs' line as
		 * its focus ("" with none) */
		{
			const codepage pg = report_page();

			desk_note_focus(pg.title, 0, pg.sub);
		}
#endif
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	logs_end();
	panel_close(a, lv, false);
}

void report_screen(app *a)
{
	code_screen(a, false);
}

void idea_screen(app *a)
{
	code_screen(a, true);
}

bool report_shot(app *a, const char *state)
{
	memset(&g_rl, 0, sizeof g_rl);
	facts_read(&g_rl.f);
	g_rl.tried = true;
	g_rl.idea = !strcmp(state, "idea");
	if (!strcmp(state, "off") || g_rl.idea) reportsend_pose(RS_NONE, 0, NULL, 0);
	else if (!strcmp(state, "sending")) reportsend_pose(RS_SENDING, 0, NULL, 0);
	else if (!strcmp(state, "failed")) reportsend_pose(RS_FAILED, 0, NULL, 0);
	else if (!strcmp(state, "limit")) reportsend_pose(RS_LIMIT, 0, NULL, 0);
	else if (!strcmp(state, "sent") || !strcmp(state, "what")) {
		reportsend_pose(RS_SENT, 1840000, pose_ticket("k7q2m9xa2b"), 0);
		snprintf(g_rl.f.ticket, sizeof g_rl.f.ticket, "%s", pose_ticket("k7q2m9xa2b"));
	} else if (!strcmp(state, "saving")) {
		reportsend_pose(RS_PACKING, 0, NULL, 0);
		reportsend_pose_card();
	} else if (!strcmp(state, "saved") || !strcmp(state, "what-card")) {
		/* no radio: on the card, Y for USB File Transfer's page */
		reportsend_pose(RS_SAVED, 1840000, NULL, 0);
		reportsend_pose_card();
		g_rl.why = WHY_RADIOLESS;
		g_radio_pose = 0;
		g_rl.link_up = true;
	} else if (!strcmp(state, "saved-wifi")) {
		/* Wi-Fi off, Not Now: on the card, Y to turn Wi-Fi on */
		reportsend_pose(RS_SAVED, 1840000, NULL, 0);
		reportsend_pose_card();
		g_rl.why = WHY_WIFI;
		g_rl.wifi_off = true;
		g_radio_pose = 1;
	} else if (!strcmp(state, "not-saved")) {
		reportsend_pose(RS_FAILED, 0, NULL, 0);
		reportsend_pose_card();
		g_rl.why = WHY_RADIOLESS;
		g_radio_pose = 0;
	} else {
		return false;
	}
	facts_link(&g_rl.f, g_rl.idea);
	if (!strcmp(state, "what") || !strcmp(state, "what-card")) sends_draw(a);
	else report_show(a);
	return true;
}
