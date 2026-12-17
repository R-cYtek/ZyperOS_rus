/* SPDX-License-Identifier: GPL-3.0-only */
/* MENU > About > Report a Bug. See report_screen.h; the panel is
 * src/reportpanel.c's, the link src/reportlink.c's. */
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
#include "sys_menu.h"    /* sys_menu_bytes */
#include "ui.h"
#include "uisound.h"
#include "xfer_screen.h" /* the logs' pack */
#include "zyperdraw.h"   /* idle_due */
#ifdef ZYPEROS_DESK
#include "device/desk.h"
#endif

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* The address the screen shows under its line, to type where a code
 * cannot be read: the Board's, without its scheme */
#define REPORT_ADDR "zyperos.com/board"
/* What a logs ticket looks like in the link, for the tile's size (the
 * longest the link becomes, src/reportpanel.h) */
#define REPORT_TICKET_SHAPE "abcdefghjk"
/* The most the logs' curl may take: a pack of 10 MB, the Board's most, over
 * a slow network */
#define REPORT_SEND_S 120

/* ---- the facts ----------------------------------------------------------- */

typedef struct {
	char board[64];       /* zyperos.board= of the kernel's line, "" none */
	char restart[64];     /* the Last Restart code as About shows it, "" none */
	char ticket[16];      /* the Board's ticket for the logs sent, "" none */
	char link[320];
	char most[320];       /* the link with a ticket's room */
} report_facts_now;

static const char *board_base(void)
{
#ifdef ZYPEROS_DESK
	/* A host's desk build, pointed at a stand-in Board */
	const char *e = getenv("ZYPEROS_BOARD_URL");

	if (e && *e) return e;
#endif
	return ZYPEROS_BOARD_URL;
}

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

static void facts_link(report_facts_now *f)
{
	report_facts rf = { plat_profile()->id, ZYPEROS_VERSION, f->board[0] ? f->board : NULL,
	                    f->restart[0] ? f->restart : NULL, f->ticket[0] ? f->ticket : NULL };

	if (report_link(board_base(), &rf, f->link, sizeof f->link) < 0)
		snprintf(f->link, sizeof f->link, "%s", board_base());
	rf.ticket = REPORT_TICKET_SHAPE;
	if (report_link(board_base(), &rf, f->most, sizeof f->most) < 0)
		snprintf(f->most, sizeof f->most, "%s", f->link);
}

/* ---- the logs ------------------------------------------------------------
 *
 * The pack's thread and the screen share these, under the lock: the
 * thread's result, and whether the screen that started it has gone (it
 * then removes its own pack as it ends). One pack at a time: a screen
 * opened while one is still being made takes it over. */
static struct {
	pthread_mutex_t mu;
	bool on;          /* the thread runs */
	bool left;        /* its screen was left: the pack is nobody's */
	bool done, ok;    /* it ended, and how */
	char pack[96], reply[96];
} g_rw = { PTHREAD_MUTEX_INITIALIZER, false, false, false, false, "", "" };

typedef enum { RL_NONE, RL_PACKING, RL_SENDING, RL_SENT, RL_FAILED, RL_LIMIT } rl_stage;

static struct {
	rl_stage stage;
	bool     tried;       /* this visit has started its logs: once a visit */
	long     bytes;       /* the pack's size, once sent */
	report_facts_now f;
} g_rl;

static void *pack_run(void *arg)
{
	xfer_logs_kit *k = arg;
	bool ok = xfer_logs_build(k, g_rw.pack);

	xfer_logs_free(k);
	pthread_mutex_lock(&g_rw.mu);
	/* Its screen gone, or the pack not made: no file is left behind */
	if (g_rw.left || !ok) unlink(g_rw.pack);
	if (!g_rw.left) {
		g_rw.done = true;
		g_rw.ok = ok;
	}
	g_rw.left = false;
	g_rw.on = false;
	pthread_mutex_unlock(&g_rw.mu);
	return NULL;
}

/* The way out the logs may take: none, Wi-Fi (they go at once), or a
 * phone's USB tethering, its mobile data likely, on which nothing large
 * starts by itself (net_internet): they go there only on a yes */
typedef enum { RW_NONE, RW_FREE, RW_METERED } rl_way;

static rl_way logs_way(void)
{
	bool metered = false;

#ifdef ZYPEROS_DESK
	/* A host's desk build has no network of its own: a stand-in Board is
	 * its way out, through a stand-in phone with $ZYPEROS_DESK_METERED */
	if (getenv("ZYPEROS_BOARD_URL") && *getenv("ZYPEROS_BOARD_URL"))
		return getenv("ZYPEROS_DESK_METERED") ? RW_METERED : RW_FREE;
#endif
	if (!net_internet(&metered)) return RW_NONE;
	return metered ? RW_METERED : RW_FREE;
}

static void logs_start(void)
{
	xfer_logs_kit *k;
	pthread_attr_t at;
	pthread_t t;
	bool started;

	g_rl.tried = true;
	pthread_mutex_lock(&g_rw.mu);
	if (g_rw.on) {
		/* The last visit's pack, still being made: ours now */
		g_rw.left = false;
		pthread_mutex_unlock(&g_rw.mu);
		g_rl.stage = RL_PACKING;
		return;
	}
	pthread_mutex_unlock(&g_rw.mu);
	/* What goes in, from the launcher's state, here on its thread */
	if (!(k = xfer_logs_gather())) {
		g_rl.stage = RL_FAILED;
		return;
	}
	snprintf(g_rw.pack, sizeof g_rw.pack, "/tmp/zyperos-report-%ld.tar.gz", (long)getpid());
	snprintf(g_rw.reply, sizeof g_rw.reply, "/tmp/zyperos-report-%ld.ticket", (long)getpid());
	g_rw.done = g_rw.ok = g_rw.left = false;
	g_rw.on = true;
	pthread_attr_init(&at);
	pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
	started = pthread_create(&t, &at, pack_run, k) == 0;
	pthread_attr_destroy(&at);
	if (!started) {
		g_rw.on = false;
		xfer_logs_free(k);
		g_rl.stage = RL_FAILED;
		return;
	}
	fprintf(stderr, "report: packing the logs for the Board\n");
	g_rl.stage = RL_PACKING;
}

/* A frame's look at the logs: the pack made, the send started, the
 * Board's answer read. Never waits. */
static void logs_step(void)
{
	net_slot was;

	if (!g_rl.tried && g_rl.stage == RL_NONE && logs_way() == RW_FREE) logs_start();
	if (g_rl.stage == RL_PACKING) {
		bool done, ok;
		char url[400];
		struct stat st;

		pthread_mutex_lock(&g_rw.mu);
		done = g_rw.done;
		ok = g_rw.ok;
		if (done) g_rw.done = false;
		pthread_mutex_unlock(&g_rw.mu);
		if (!done) return;
		g_rl.bytes = ok && stat(g_rw.pack, &st) == 0 ? (long)st.st_size : 0;
		snprintf(url, sizeof url, "%s/tickets", board_base());
		was = net_slot_use(NET_SLOT_REPORT);
		ok = ok && net_post_file_async(url, g_rw.pack, "Content-Type: application/gzip", g_rw.reply,
		                               REPORT_SEND_S);
		net_slot_use(was);
		if (!ok) {
			unlink(g_rw.pack);
			fprintf(stderr, "report: the logs could not be sent\n");
			g_rl.stage = RL_FAILED;
			return;
		}
		g_rl.stage = RL_SENDING;
		return;
	}
	if (g_rl.stage == RL_SENDING) {
		int r, http, ms;
		char body[64] = "";
		FILE *f;

		was = net_slot_use(NET_SLOT_REPORT);
		r = net_async_poll();
		http = net_async_http();
		ms = net_async_ms();
		net_slot_use(was);
		if (r == 0) return;
		unlink(g_rw.pack);
		if (r == 1 && http == 201 && (f = fopen(g_rw.reply, "r"))) {
			size_t n = fread(body, 1, sizeof body - 1, f);

			body[n] = '\0';
			fclose(f);
		}
		unlink(g_rw.reply);
		if (http == 201 && report_ticket(body, g_rl.f.ticket, sizeof g_rl.f.ticket)) {
			/* the link with its ticket, and the code drawn again from it */
			facts_link(&g_rl.f);
			fprintf(stderr, "report: the Board has the logs (%ld KB, %d ms)\n", g_rl.bytes / 1000, ms);
			uisound_play(DS_SOUND_REWARD);
			g_rl.stage = RL_SENT;
		} else {
			fprintf(stderr, "report: the logs were not taken (HTTP %d, %d ms)\n", http, ms);
			/* 429: this network sent the Board too many in the last hour */
			g_rl.stage = http == 429 ? RL_LIMIT : RL_FAILED;
		}
	}
}

/* Leaving: the curl killed and its files gone; a pack still being made is
 * removed by its thread as it ends */
static void logs_end(void)
{
	if (g_rl.stage == RL_SENDING) {
		net_slot was = net_slot_use(NET_SLOT_REPORT);

		net_async_abort();
		net_slot_use(was);
		unlink(g_rw.reply);
		unlink(g_rw.pack);
	} else if (g_rl.stage == RL_PACKING) {
		pthread_mutex_lock(&g_rw.mu);
		if (g_rw.on) {
			g_rw.left = true;           /* it removes its pack as it ends */
		} else if (g_rw.done) {
			g_rw.done = false;          /* made, not yet sent: ours to remove */
			unlink(g_rw.pack);
		}
		pthread_mutex_unlock(&g_rw.mu);
	}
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

	keyhints_pack(h, 2, packed, sizeof packed);
	return packed;
}

/* The panel's rows: the code's text and the longest it becomes, the name
 * and its line, the address and the status line (live: sent), the legend */
static int report_rows(menu_row *rows)
{
	const char *status = NULL, *kind = "";

	switch (g_rl.stage) {
	case RL_PACKING: case RL_SENDING: status = T(S_REPORT_SENDING); kind = "sending"; break;
	case RL_SENT:    status = T(S_REPORT_SENT); kind = "sent"; break;
	case RL_FAILED:  status = T(S_REPORT_NOT_SENT); kind = "failed"; break;
	case RL_LIMIT:   status = T(S_REPORT_LIMIT); kind = "limit"; break;
	case RL_NONE:    break;
	}
	rows[RR_QR] = (menu_row){ g_rl.f.link, g_rl.f.most, false };
	rows[RR_WORDS] = (menu_row){ T(S_REPORT_ROW), T(S_REPORT_SCAN), false };
	rows[RR_ADDR] = (menu_row){ REPORT_ADDR, status, g_rl.stage == RL_SENT };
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

	panel_show(a, PANEL_REPORT, T(S_REPORT_ROW), rows, n, -1, 0, MENU_ZYPEROS, NULL, false, 0, NULL);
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
	if (g_rl.stage == RL_SENT) {
		sys_menu_bytes((unsigned long long)g_rl.bytes, size, sn);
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

void report_screen(app *a)
{
	bool done = false, drawn = false;
	int lv = panel_open();
	float k;

	memset(&g_rl, 0, sizeof g_rl);
	facts_read(&g_rl.f);
	facts_link(&g_rl.f);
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
		if (!done && a->in.pressed[IN_Y]) {
			uisound_play(DS_SOUND_ACCEPT);
			if (sends_screen(a)) return;
			if (!a->running) break;
			continue;
		}
		levels_keys(&a->in, BOOST_HIDE);
		/* Online through a phone: its data only on a yes, asked once a
		 * visit, the code's panel at rest under it first */
		if (!g_rl.tried && g_rl.stage == RL_NONE && drawn && logs_way() == RW_METERED) {
			char text[512];

			g_rl.tried = true;
			cq_text(CQ_REPORT_METERED, text, sizeof text);
			if (confirm_ask(a, CQ_REPORT_METERED, text)) {
				fprintf(stderr, "report: the logs go over the phone's data, as asked\n");
				logs_start();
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
			desk_note_focus(T(S_REPORT_ROW), 0, rows[RR_ADDR].value ? rows[RR_ADDR].value : "");
		}
#endif
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	logs_end();
	panel_close(a, lv, false);
}

bool report_shot(app *a, const char *state)
{
	memset(&g_rl, 0, sizeof g_rl);
	facts_read(&g_rl.f);
	g_rl.tried = true;
	if (!strcmp(state, "off")) g_rl.stage = RL_NONE;
	else if (!strcmp(state, "sending")) g_rl.stage = RL_SENDING;
	else if (!strcmp(state, "failed")) g_rl.stage = RL_FAILED;
	else if (!strcmp(state, "limit")) g_rl.stage = RL_LIMIT;
	else if (!strcmp(state, "sent") || !strcmp(state, "what")) {
		g_rl.stage = RL_SENT;
		g_rl.bytes = 1840000;
		snprintf(g_rl.f.ticket, sizeof g_rl.f.ticket, "k7q2m9xa2b");
	} else {
		return false;
	}
	facts_link(&g_rl.f);
	if (!strcmp(state, "what")) sends_draw(a);
	else report_show(a);
	return true;
}
