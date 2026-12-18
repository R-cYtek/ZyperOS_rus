/* SPDX-License-Identifier: GPL-3.0-only */
/* MENU > About > Report a Bug, and Suggest an Idea. See report_screen.h;
 * the panel is src/reportpanel.c's, the link src/reportlink.c's, the logs
 * src/reportsend.c's. */
#include "report_screen.h"

#include "aout_route.h"
#include "config.h"      /* CFG_NO_COLOR */
#include "confirmq.h"
#include "hotpanel.h"
#include "keyhints.h"
#include "lastboot.h"
#include "levels.h"
#include "net.h"
#include "panel.h"
#include "platform.h"
#include "reportlink.h"
#include "reportpanel.h"
#include "reportsend.h"
#include "sys_menu.h"    /* sys_menu_bytes */
#include "ui.h"
#include "uisound.h"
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
/* What a logs ticket looks like in the link, for the tile's size (the
 * longest the link becomes, src/reportpanel.h) */
#define REPORT_TICKET_SHAPE "abcdefghjk"

/* ---- the facts ----------------------------------------------------------- */

typedef struct {
	char board[64];       /* zyperos.board= of the kernel's line, "" none */
	char restart[64];     /* the Last Restart code as About shows it, "" none */
	char ticket[16];      /* the Board's ticket for the logs sent, "" none */
	char link[320];
	char most[320];       /* the link with a ticket's room */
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
	if (!idea) rf.ticket = REPORT_TICKET_SHAPE;
	if (report_link(report_board_base(), &rf, f->most, sizeof f->most) < 0)
		snprintf(f->most, sizeof f->most, "%s", f->link);
}

/* ---- the logs (src/reportsend.h) ----------------------------------------- */

static struct {
	bool     idea;        /* Suggest an Idea: the code alone, no logs */
	bool     tried;       /* this visit has started its logs: once a visit */
	report_facts_now f;
} g_rl;

/* A frame's look at the logs: started at once on Wi-Fi, then followed to
 * the Board's answer, whose ticket goes into the link */
static void logs_step(void)
{
	rs_stage was = reportsend_stage();

	if (g_rl.idea) return;
	if (!g_rl.tried && was == RS_NONE && reportsend_way() == RS_WAY_FREE) {
		g_rl.tried = true;
		reportsend_start();
	}
	if (reportsend_step() == RS_SENT && was != RS_SENT) {
		/* the link with its ticket, and the code drawn again from it */
		snprintf(g_rl.f.ticket, sizeof g_rl.f.ticket, "%s", reportsend_ticket());
		facts_link(&g_rl.f, false);
		uisound_play(DS_SOUND_REWARD);
	}
}

static void logs_end(void)
{
	reportsend_end();
	memset(&g_rl, 0, sizeof g_rl);
}

/* ---- the screen ---------------------------------------------------------- */

/* RR_LOGS's label, the status line's kind: "" none, "sending", "sent",
 * "failed", "limit" */
enum { RR_QR, RR_WORDS, RR_ADDR, RR_LOGS, RR_LEGEND, RR_ROWS };

static const char *screen_legend(void)
{
	static char packed[256];
	key_hint h[2] = { { "Y", T(S_REPORT_WHAT) }, { "B", T(S_REPORT_KEY_BACK) } };

	/* Suggest an Idea sends nothing: B alone */
	if (g_rl.idea) keyhints_pack(h + 1, 1, packed, sizeof packed);
	else keyhints_pack(h, 2, packed, sizeof packed);
	return packed;
}

/* The panel's rows: the code's text and the longest it becomes, the name
 * and its line, the address and the status line (live: sent), the legend */
static int report_rows(menu_row *rows)
{
	const char *status = NULL, *kind = "";

	switch (g_rl.idea ? RS_NONE : reportsend_stage()) {
	case RS_PACKING: case RS_SENDING: status = T(S_REPORT_SENDING); kind = "sending"; break;
	case RS_SENT:    status = T(S_REPORT_SENT); kind = "sent"; break;
	case RS_FAILED:  status = T(S_REPORT_NOT_SENT); kind = "failed"; break;
	case RS_LIMIT:   status = T(S_REPORT_LIMIT); kind = "limit"; break;
	case RS_NONE:    break;
	}
	rows[RR_QR] = (menu_row){ g_rl.f.link, g_rl.f.most, false };
	rows[RR_WORDS] = g_rl.idea ? (menu_row){ T(S_REPORT_IDEA_ROW), T(S_REPORT_IDEA_SCAN), false }
	                           : (menu_row){ T(S_REPORT_ROW), T(S_REPORT_SCAN), false };
	rows[RR_ADDR] = (menu_row){ REPORT_ADDR, status, !g_rl.idea && reportsend_stage() == RS_SENT };
	rows[RR_LOGS] = (menu_row){ kind, NULL, false };
	rows[RR_LEGEND] = MENU_NOTE(screen_legend());
	return RR_ROWS;
}

void report_panel(app *a, const menu_row *rows, int n, mm_pose pose)
{
	bool posed = pose.scale != 1.0f || pose.alpha != 1.0f, lifted = false;
	reportpanel p;
	SDL_Rect q;

	if (n < RR_ROWS) return;
	memset(&p, 0, sizeof p);
	p.qr = rows[RR_QR].label;
	p.qr_most = rows[RR_QR].value;
	p.title = rows[RR_WORDS].label;
	p.line = rows[RR_WORDS].value;
	p.addr = rows[RR_ADDR].label;
	p.status = rows[RR_ADDR].value;
	p.logs = !p.status ? REPORT_LOGS_NONE
	       : !strcmp(rows[RR_LOGS].label ? rows[RR_LOGS].label : "", "sent") ? REPORT_LOGS_SENT
	       : !strcmp(rows[RR_LOGS].label ? rows[RR_LOGS].label : "", "limit") ? REPORT_LOGS_LIMIT
	       : !strcmp(rows[RR_LOGS].label ? rows[RR_LOGS].label : "", "failed") ? REPORT_LOGS_FAILED
	       : REPORT_LOGS_SENDING;
	p.legend = rows[RR_LEGEND].label;
	q = reportpanel_rect(&p);
	if (posed) {
		SDL_FRect f = panel_scaled(&q, pose.scale);
		SDL_Rect fq = { (int)(f.x + 0.5f), (int)(f.y + 0.5f), (int)(f.w + 0.5f), (int)(f.h + 0.5f) };

		ui_lift_k(a->r, &fq, CFG_NO_COLOR, UI_LIFT_PANEL, pose.alpha);
		lifted = true;
		posed = panel_pass_begin(a);
	}
	reportpanel_draw(a->r, &p, !lifted);
	if (posed) panel_pass_end(a, &q, pose);
}

static void report_show(app *a)
{
	menu_row rows[RR_ROWS];
	int n = report_rows(rows);

	panel_show(a, PANEL_REPORT, g_rl.idea ? T(S_REPORT_IDEA_ROW) : T(S_REPORT_ROW), rows, n, -1, 0, MENU_ZYPEROS, NULL,
	           false, 0, NULL);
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

/* Y: its own panel, read-only as About's pages are, with no legend (they
 * have none) so its five rows fit; B or Y goes back. The logs go on meanwhile.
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
		if (a->in.pressed[IN_Y]) {
			uisound_play(DS_SOUND_BACK);
			done = true;
		}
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
		if (a->in.pressed[IN_SELECT]) mp4_open(a, NULL, NULL);
		if (!done && !idea && a->in.pressed[IN_Y]) {
			uisound_play(DS_SOUND_ACCEPT);
			if (sends_screen(a)) return;
			if (!a->running) break;
			continue;
		}
		levels_keys(&a->in, BOOST_HIDE);
		/* Online through a phone: its data only on a yes, asked once a
		 * visit, the code's panel at rest under it first */
		if (!idea && !g_rl.tried && reportsend_stage() == RS_NONE && drawn && reportsend_way() == RS_WAY_METERED) {
			char text[512];

			g_rl.tried = true;
			cq_text(CQ_REPORT_METERED, text, sizeof text);
			if (confirm_ask(a, CQ_REPORT_METERED, text)) {
				fprintf(stderr, "report: the logs go over the phone's data, as asked\n");
				reportsend_start();
			} else {
				fprintf(stderr, "report: the logs stay, not over the phone's data\n");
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
			menu_row rows[RR_ROWS];

			report_rows(rows);
			desk_note_focus(idea ? T(S_REPORT_IDEA_ROW) : T(S_REPORT_ROW), 0, rows[RR_ADDR].value ? rows[RR_ADDR].value : "");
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
		reportsend_pose(RS_SENT, 1840000, "k7q2m9xa2b", 0);
		snprintf(g_rl.f.ticket, sizeof g_rl.f.ticket, "k7q2m9xa2b");
	} else {
		return false;
	}
	facts_link(&g_rl.f, g_rl.idea);
	if (!strcmp(state, "what")) sends_draw(a);
	else report_show(a);
	return true;
}
