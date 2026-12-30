/* SPDX-License-Identifier: GPL-3.0-only */
/* MENU > Help > Test This Build. See testbuild_screen.h; the page is
 * src/codepage.c's, the link src/reportlink.c's, the logs
 * src/reportsend.c's: Report a Bug's own. */
#include "testbuild_screen.h"

#include "aout_route.h"
#include "codepage.h"
#include "confirmq.h"
#include "db.h"
#include "keyhints.h"
#include "levels.h"
#include "panel.h"
#include "platform.h"
#include "posename.h"
#include "reportlink.h"
#include "reportsend.h"
#include "shots.h"
#include "ui.h"
#include "uisound.h"
#include "xfer_screen.h" /* g_logs_app: about.txt's shelves */
#include "zyperdraw.h"   /* idle_due */
#ifdef ZYPEROS_DESK
#include "device/desk.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The handheld's keys: the version its first start asked about, and the
 * version at its Last Step with the logs' ticket after a space (none
 * without logs) */
#define TB_ASKED_KEY "testbuild.asked"
#define TB_LAST_KEY  "testbuild.last"
/* A shot's send, part way */
#define TB_SHOT_PERCENT 42

/* The version: ZYPEROS_VERSION, or a host's desk build's
 * $ZYPEROS_DESK_VERSION, to try a test build's screens on a build that is
 * not one */
static const char *tb_version(void)
{
#ifdef ZYPEROS_DESK
	const char *e = getenv("ZYPEROS_DESK_VERSION");

	if (e && *e) return e;
#endif
	return ZYPEROS_VERSION;
}

bool testbuild_on(void)
{
	char name[48];

#ifdef ZYPEROS_DESK
	/* A host's build is one only where it is asked to be: a check walks the
	 * same shelf and the same menu whatever version the tree has */
	const char *e = getenv("ZYPEROS_DESK_VERSION");

	if (!e || !*e) return false;
#endif
	return report_test_build(tb_version(), name, sizeof name);
}

const char *testbuild_name(void)
{
	static char name[48];

	report_test_build(tb_version(), name, sizeof name);
	return name;
}

/* ---- where the tester is ------------------------------------------------- */

typedef enum { TB_START, TB_LAST } tb_step;

static struct {
	tb_step  step;
	char     ticket[16];  /* the logs' at the Last Step, "" none */
	rs_stage err;         /* the last send's refusal, said on step 3 until A */
	bool     sending;     /* I'm Done's send under way */
	char     board[64];   /* zyperos.board= of the kernel's line, "" none */
	char     link[320];
	char     status[96];
} g_tb;

static void tb_load(void)
{
	char v[96] = "", *sp;

	g_tb.step = TB_START;
	g_tb.ticket[0] = '\0';
	if (!db_get_str(db_dev(), TB_LAST_KEY, v, sizeof v, "")) return;
	if ((sp = strchr(v, ' '))) *sp++ = '\0';
	if (strcmp(v, tb_version())) return;
	g_tb.step = TB_LAST;
	snprintf(g_tb.ticket, sizeof g_tb.ticket, "%s", sp ? sp : "");
}

/* The Last Step, kept for this version */
static void tb_last(const char *ticket)
{
	char v[96];

	g_tb.step = TB_LAST;
	snprintf(g_tb.ticket, sizeof g_tb.ticket, "%s", ticket ? ticket : "");
	snprintf(v, sizeof v, "%s%s%s", tb_version(), g_tb.ticket[0] ? " " : "", g_tb.ticket);
	db_set_str(db_dev(), TB_LAST_KEY, v);
	fprintf(stderr, "testbuild: the last step, %s\n", g_tb.ticket[0] ? "with the logs" : "without logs");
}

static void tb_board(void)
{
	char line[1024] = "";
	FILE *c;

	/* The kernel's line names the board on the R36S family's cards, as
	 * Report a Bug reads it */
	if ((c = fopen(plat_flag("/proc/cmdline"), "r"))) {
		if (!fgets(line, sizeof line, c)) line[0] = '\0';
		fclose(c);
	}
	report_board_from_cmdline(line, g_tb.board, sizeof g_tb.board);
}

/* The code's link: the Board's tests of this version, with the logs'
 * ticket at the Last Step */
static void tb_link(void)
{
	report_facts rf = { plat_profile()->id, tb_version(), g_tb.board[0] ? g_tb.board : NULL, NULL,
	                    g_tb.ticket[0] ? g_tb.ticket : NULL, "t", NULL };

	if (report_link(report_board_base(), &rf, g_tb.link, sizeof g_tb.link) < 0)
		snprintf(g_tb.link, sizeof g_tb.link, "%s", report_board_base());
}

/* ---- the logs ------------------------------------------------------------ */

/* A frame's look at I'm Done's send: the Last Step with the ticket once the
 * Board has the logs; step 3 again, saying why, where it did not */
static void tb_step_logs(app *a)
{
	rs_stage st;

	(void)a;
	if (!g_tb.sending) return;
	st = reportsend_step();
	if (st == RS_SENT) {
		tb_last(reportsend_ticket());
		tb_link();
		g_tb.sending = false;
		uisound_play(DS_SOUND_REWARD);
	} else if (st == RS_FAILED || st == RS_LIMIT) {
		g_tb.err = st;
		g_tb.sending = false;
	}
}

static void tb_send(void)
{
	g_tb.err = RS_NONE;
	g_tb.sending = true;
	reportsend_start(false);
	if (reportsend_stage() == RS_FAILED) {
		g_tb.err = RS_FAILED;
		g_tb.sending = false;
	}
}

/* A: Done Testing, asked; the logs go on a yes (over a phone's data only on
 * a second, Report a Bug's), or with no internet the Last Step without them */
static void tb_done(app *a)
{
	rs_way way = reportsend_way();
	char text[512];

	reportsend_end();
	g_tb.err = RS_NONE;
	if (way == RS_WAY_NONE) {
		cq_text(CQ_TEST_DONE_OFF, text, sizeof text);
		if (confirm_ask(a, CQ_TEST_DONE_OFF, text)) {
			tb_last(NULL);
			tb_link();
		}
		return;
	}
	cq_text(CQ_TEST_DONE, text, sizeof text);
	if (!confirm_ask(a, CQ_TEST_DONE, text) || !a->running) return;
	if (way == RS_WAY_METERED) {
		cq_text(CQ_REPORT_METERED, text, sizeof text);
		if (!confirm_ask(a, CQ_REPORT_METERED, text)) {
			fprintf(stderr, "testbuild: the logs stay, not over the phone's data\n");
			if (a->running) {
				tb_last(NULL);
				tb_link();
			}
			return;
		}
		fprintf(stderr, "testbuild: the logs go over the phone's data, as asked\n");
	}
	tb_send();
}

/* ---- the screen ---------------------------------------------------------- */

static const char *tb_legend(void)
{
	static char packed[256];
	key_hint h[2] = { { "A", T(S_REPORT_TEST_KEY_DONE) }, { "B", T(S_REPORT_KEY_BACK) } };

	/* A while there is a step 3 to press; B alone at the Last Step and
	 * while the logs go */
	if (g_tb.step == TB_START && !g_tb.sending) keyhints_pack(h, 2, packed, sizeof packed);
	else keyhints_pack(h + 1, 1, packed, sizeof packed);
	return packed;
}

/* The page (src/codepage.h): under the title how the logs go, or with nothing
 * to say of them the build, and beside the code the three steps. The code is
 * anybody's until the logs' ticket is in it. */
static codepage tb_page(void)
{
	/* The Last Step from I'm Done's yes, the logs still going under it (the
	 * code faded until it has their ticket, a bar at its foot); after a send
	 * the Board did not take, step 3 lit again, with why */
	const bool last = g_tb.step == TB_LAST || g_tb.sending, again = !last && g_tb.err != RS_NONE;
	codepage p = { .title = T(last ? S_REPORT_TEST_LAST : S_REPORT_TEST_ROW), .sub = tb_version(), .legend = tb_legend(),
	               .qr = g_tb.link, .open = !g_tb.ticket[0], .step_now = last || again ? 3 : 1 };

	if (g_tb.sending) {
		p.dim = true;
		p.percent = reportsend_percent();
		snprintf(g_tb.status, sizeof g_tb.status, T(S_REPORT_TEST_SENDING), p.percent);
		p.sub = g_tb.status;
		p.state = CODEPAGE_WAITS;
	} else if (last && g_tb.ticket[0]) {
		p.sub = T(S_REPORT_SENT);
		p.state = CODEPAGE_HERE;
	} else if (again && (g_tb.err == RS_LIMIT || g_tb.err == RS_FAILED)) {
		p.sub = T(g_tb.err == RS_LIMIT ? S_REPORT_LIMIT : S_REPORT_NOT_SENT);
		p.state = CODEPAGE_WARN;
	}
	p.part[p.n++] = (codepage_part){ CODEPAGE_STEP, NULL, T(S_REPORT_TEST_SCAN), NULL };
	p.part[p.n++] = (codepage_part){ CODEPAGE_STEP, NULL, T(S_REPORT_TEST_TEST), NULL };
	p.part[p.n++] = (codepage_part){ CODEPAGE_STEP, NULL, T(last ? S_REPORT_TEST_AGAIN : S_REPORT_TEST_BACK),
	                                 T(last ? S_REPORT_TEST_BACK : S_REPORT_TEST_AGAIN) };
	return p;
}

static void tb_show(app *a)
{
	const codepage p = tb_page();

	codepage_show(a, &p);
}

static void tb_leave(void)
{
	if (g_tb.sending) reportsend_end();
	g_tb.sending = false;
	g_tb.err = RS_NONE;
}

void testbuild_screen(app *a)
{
	bool done = false;
	int lv = panel_open();
	float k;

	memset(&g_tb, 0, sizeof g_tb);
	tb_load();
	tb_board();
	tb_link();
	/* about.txt's shelves and Auto Off, as Download logs writes them */
	g_logs_app = a;
	while (!done && !want_quit && a->running) {
		plat_input_poll(&a->in);
		mp4_poll();
		aout_apply(false);
		if (a->in.quit_requested) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) {
			tb_leave();
			power_off(a);
			return;
		}
		if (menu_leaving(a)) done = true;
		page_select(a, &(select_page){ .step = tb_step_logs });
		if (!done && a->in.pressed[IN_ACCEPT]) {
			if (g_tb.step == TB_START && !g_tb.sending) {
				uisound_play(DS_SOUND_ACCEPT);
				tb_done(a);
				if (!a->running) break;
				continue;
			}
			uisound_play(DS_SOUND_DENY);
		}
		levels_keys(&a->in, BOOST_HIDE);
		tb_step_logs(a);

		if (!panel_frame(a, lv, &k)) continue;
		tick_tint(a);
		tick_theme(a);
		draw_shelf(a);
		ui_scrim_k(a->r, 0, k);
		tb_show(a);
#ifdef ZYPEROS_DESK
		/* tools/desk's `state`: the screen's name, and the status line as
		 * its focus ("" with none) */
		{
			const codepage pg = tb_page();

			desk_note_focus(pg.title, 0, pg.sub == tb_version() ? "" : pg.sub);
		}
#endif
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	tb_leave();
	panel_close(a, lv, false);
}

/* ---- the first start ----------------------------------------------------- */

bool testbuild_offer_due(void)
{
	char v[96] = "";

	if (!testbuild_on()) return false;
	/* A check's headless run never has it (a desk build trying a test
	 * build's screens with $ZYPEROS_DESK_VERSION does) */
	if (getenv("ZYPEROS_HEADLESS")) {
#ifdef ZYPEROS_DESK
		if (!getenv("ZYPEROS_DESK_VERSION"))
#endif
			return false;
	}
	db_get_str(db_dev(), TB_ASKED_KEY, v, sizeof v, "");
	return strcmp(v, tb_version()) != 0;
}

void testbuild_offer(app *a)
{
	char text[512];
	int r;

	cq_text(CQ_TEST_START, text, sizeof text, tb_version());
	r = confirm_ask_ex(a, CQ_TEST_START, text, NULL, NULL, NULL);
	if (!a->running || r == CQ_NONE) return;
	db_set_str(db_dev(), TB_ASKED_KEY, tb_version());
	fprintf(stderr, "testbuild: %s asked at its first start: %s\n", tb_version(),
	        r == CQ_RIGHT ? "Start Testing" : "Later");
	if (r == CQ_RIGHT) testbuild_screen(a);
}

bool testbuild_shot(app *a, const char *state)
{
	memset(&g_tb, 0, sizeof g_tb);
	tb_board();
	if (!strcmp(state, "start")) {
	} else if (!strcmp(state, "sending")) {
		g_tb.sending = true;
		reportsend_pose(RS_SENDING, 0, NULL, TB_SHOT_PERCENT + (int)shot_still_step);
	} else if (!strcmp(state, "failed")) {
		g_tb.err = RS_FAILED;
	} else if (!strcmp(state, "limit")) {
		g_tb.err = RS_LIMIT;
	} else if (!strcmp(state, "last")) {
		g_tb.step = TB_LAST;
		snprintf(g_tb.ticket, sizeof g_tb.ticket, "%s", pose_ticket("k7q2m9xa2b"));
	} else if (!strcmp(state, "last-off")) {
		g_tb.step = TB_LAST;
	} else {
		return false;
	}
	tb_link();
	tb_show(a);
	return true;
}
