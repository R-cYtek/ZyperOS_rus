/* SPDX-License-Identifier: GPL-3.0-only */
/* See sharepanel.h. */
#include "sharepanel.h"

#include <stdio.h>
#include <string.h>

#include "codepage.h"
#include "design.h"
#include "ds/gauge.h"      /* ds_ring_wait */
#include "ds/layout.h"
#include "ds/mark.h"
#include "ds/page.h"
#include "hotfit.h"
#include "hotpanel.h"        /* hotpanel_lines */
#include "i18n.h"
#include "keyrepeat.h"     /* repeat_paced: a held list's glide */
#include "linebreak.h"
#include "meshart.h"
#include "panel.h"
#include "platform.h"
#include "private.h"
#include "theme.h"
#include "ui.h"
#include "usbdrive_screen.h"   /* page_top */

/* The rows the page's words travel in, before its own: the line under the
 * title and the name in it; the note and its second line; the keys, packed */
enum { AT_SUB, AT_NOTE, AT_KEYS, AT_ROWS };

/* A place: its art in a column at the left, its name over its line */
#define ART_ROOM     (21 * DS_GRID)
#define PLACE_CELL   5
#define PLACE_LINES  3
/* A TV's page: the art's band, then the rows */
#define TV_CELL      6
#define BAND_ROOM    (24 * DS_GRID + DS_GRID / 2)
#define HAND_OFF     (18 * DS_GRID)      /* each middle from the canvas's */
#define TV_OFF       (21 * DS_GRID)
#define ROW_TALL     (8 * DS_GRID)
#define ROW_AIR      (3 * DS_GRID + DS_GRID / 2)
/* The line between the two: round dashes on their way to the TV */
#define LINK_FROM    (-9 * DS_GRID)
#define LINK_TO      (8 * DS_GRID + DS_GRID / 2)
#define LINK_THICK   6
#define LINK_DASH    12
#define LINK_PITCH   22
#define LINK_MS      1100
#define GONE_ALPHA   89                  /* 35% */

/* Where the focus and the list's window are, in rows, and their glide
 * (**quick**) from where they were */
static struct {
	bool ready;
	bool tv;
	int sel, top;
	float fill_from, top_from;
	unsigned t0, sel_at, every;
} g_at;
/* The cursor's held repeat, for the glide of the step it makes */
static unsigned g_every;

void sharepanel_fresh(void) { memset(&g_at, 0, sizeof g_at); }

static float glide(float from, float to, unsigned now)
{
	const unsigned t = repeat_paced(now - g_at.t0, g_at.every);

	return from + (to - from) * (t >= DS_MS_QUICK ? 1.0f : ds_out((float)t / DS_MS_QUICK));
}

/* The focus on `sel` of `n` rows and a window of `fit` that has it; where
 * both are now */
static void follow(bool tv, int n, int fit, int sel, unsigned now, float *fill, float *top)
{
	int to = g_at.ready && g_at.tv == tv ? g_at.top : 0;

	if (sel < to) to = sel;
	if (sel >= to + fit) to = sel - fit + 1;
	if (to > n - fit) to = n - fit;
	if (to < 0) to = 0;
	if (!g_at.ready || g_at.tv != tv) {
		sharepanel_fresh();
		g_at.ready = true;
		g_at.tv = tv;
		g_at.fill_from = (float)sel;
		g_at.top_from = (float)to;
		g_at.t0 = now - DS_MS_QUICK;
		g_at.sel_at = now;
	} else if (sel != g_at.sel || to != g_at.top) {
		g_at.fill_from = glide(g_at.fill_from, (float)g_at.sel, now);
		g_at.top_from = glide(g_at.top_from, (float)g_at.top, now);
		if (sel != g_at.sel) g_at.sel_at = now;
		g_at.t0 = now;
		g_at.every = g_every;
	}
	g_at.sel = sel;
	g_at.top = to;
	*fill = glide(g_at.fill_from, (float)sel, now);
	*top = glide(g_at.top_from, (float)to, now);
}

/* A line of words from x with its capitals' middle at `cy`, whole where it
 * fits `room`; else sliding, `phase` ms after it came, or for a row out of
 * focus (`still`) shortened, as every list's names are */
static void words(SDL_Renderer *r, TTF_Font *f, const char *s, int x, int y, int room, bool still, unsigned phase, SDL_Color c)
{
	char fit[LB_LINE];

	if (!s || !*s) return;
	if (ui_text_width(f, s) <= room) {
		ui_text(r, f, s, x, y, -1, c);
	} else if (still) {
		ui_fit_text(f, s, fit, sizeof fit, room);
		ui_text(r, f, fit, x, y, -1, c);
	} else {
		ui_text_marquee(r, f, s, x, y, room, phase, c);
	}
}

static int meta_width(void *ctx, const char *s)
{
	(void)ctx;
	return ui_text_width(ui_font(UI_F_META), s);
}

/* The line under the title with the TV's name in it (hotfit_named), made once
 * and kept while it is the same: a name that is shortened is measured many
 * times */
static const char *sub_said(const char *sub, const char *name, int room)
{
	static char of_sub[LB_LINE], of_name[LB_LINE], out[LB_LINE];
	static int of_room = -1;

	if (!name) return sub;
	if (room != of_room || strcmp(of_sub, sub) || strcmp(of_name, name)) {
		of_room = room;
		snprintf(of_sub, sizeof of_sub, "%s", sub);
		snprintf(of_name, sizeof of_name, "%s", name);
		hotfit_named(out, sizeof out, sub, name, room, HOT_LINES, meta_width, NULL);
	}
	return out;
}

/* The title and the line under it, where ds_page_head's DS_HEAD_SUB has them.
 * That line is whole and still, on a second one under it where it needs it,
 * which ends over a TV's art; only a TV's name in it is shortened. */
static void head_draw(SDL_Renderer *r, const ds_page_frame *f, const char *heading, const char *sub, const char *name,
                      unsigned look, unsigned now)
{
	TTF_Font *ft = ui_font(UI_F_TITLE);
	const bool wait = (look & SHAREPANEL_TV) && (look & SHAREPANEL_WAIT);
	int x = f->head_x;

	words(r, ft, heading, x, ui_cap_y(ft, DS_PAGE_TITLE_Y), f->x1 - x, false, now, UI_TEXT);
	if (wait) {
		ds_ring_wait(r, (float)x + DS_RING_WAIT_D / 2.0f, DS_PAGE_SUB_Y, now);
		x += DS_RING_WAIT_D + DS_HINT_GAP;
	}
	if (!sub) return;
	/* the first line's capitals have their middle at DS_PAGE_SUB_Y, as ui_line_y has them two fifths down */
	hotpanel_lines(r, x, DS_PAGE_SUB_Y - ui_font_line(UI_F_META) * 2 / 5, f->x1 - x, HOT_LINES, sub_said(sub, name, f->x1 - x),
	               look & SHAREPANEL_WARN ? ui_col(theme()->warning, 255) : UI_TEXT_SOFT);
}

/* ---- the list of places --------------------------------------------------- */

static void place_draw(SDL_Renderer *r, const SDL_Rect *q, const menu_row *row, bool phone, bool on, unsigned phase)
{
	TTF_Font *fn = ui_font(UI_F_MENU), *fl = ui_font(UI_F_META);
	const int ln = ui_font_line(UI_F_MENU), ll = ui_font_line(UI_F_META);
	const int x = q->x + ART_ROOM, room = q->w - ART_ROOM - DS_SECTION, y = q->y + (q->h - ln - ll) / 2;
	const SDL_Color ink = ui_col(theme()->on_accent, 255);

	meshart_draw(r, phone ? MA_PHONE : MA_TV, &(SDL_Rect){ q->x, q->y, ART_ROOM, q->h }, PLACE_CELL, 255);
	words(r, fn, row->label, x, ui_line_y(UI_F_MENU, y), room, !on, phase, on ? ink : UI_TEXT);
	words(r, fl, row->value, x, ui_line_y(UI_F_META, y + ln), room, !on, phase, on ? ink : UI_TEXT_SOFT);
}

static void places_draw(SDL_Renderer *r, const ds_page_frame *f, const menu_row *rows, int n, int sel, const menu_row *note,
                        unsigned look, unsigned now)
{
	const ds_theme *th = theme();
	const int tall = ui_font_line(UI_F_MENU) + ui_font_line(UI_F_META) + 2 * DS_GRID, pitch = tall + DS_LIST_ROW_GAP;
	const int x = DS_MARGIN, w = ZYPEROS_SCREEN_W - 2 * DS_MARGIN;
	int fit = (f->body.h + DS_LIST_ROW_GAP) / pitch, i;
	float fill, top;
	SDL_Rect q = { x, 0, w, tall };

	if (fit < 1) fit = 1;
	follow(false, n, fit, sel, now, &fill, &top);
	if (n > fit) {
		const SDL_Rect clip = { x, f->body_y, w, fit * pitch - DS_LIST_ROW_GAP };

		SDL_RenderSetClipRect(r, &clip);
	}
	for (i = 0; i < n; i++) {
		q.y = f->body_y + (int)(((float)i - top) * (float)pitch + 0.5f);
		ui_round_rect(r, &q, DS_RADIUS_CARD, ui_col(th->raised, 255));
	}
	q.y = f->body_y + (int)((fill - top) * (float)pitch + 0.5f);
	ui_round_rect(r, &q, DS_RADIUS_CARD, ui_col(th->accent, 255));
	for (i = 0; i < n; i++) {
		/* A row the window has none of is not drawn: its words slide for nobody */
		if ((float)i <= top - 1.0f || (float)i >= top + (float)fit) continue;
		q.y = f->body_y + (int)(((float)i - top) * (float)pitch + 0.5f);
		place_draw(r, &q, &rows[i], i == 0, i == sel, now - g_at.sel_at);
	}
	if (n > fit) {
		SDL_RenderSetClipRect(r, NULL);
		if (g_at.top > 0)
			ds_more(r, (float)x + (float)w / 2.0f, (float)(f->body_y - DS_RELATED - DS_MORE_H), true, UI_TEXT_DIM);
		if (g_at.top + fit < n)
			ds_more(r, (float)x + (float)w / 2.0f, (float)(f->body_y + fit * pitch - DS_LIST_ROW_GAP + DS_RELATED), false, UI_TEXT_DIM);
	}
	/* Under the list: the search that goes on, or what it did not find */
	if (note->label && n < fit) {
		TTF_Font *fs = ui_font(UI_F_META);
		const int ls = ui_font_line(UI_F_META), x0 = x + DS_RELATED, room = w - 2 * DS_RELATED;
		int y = f->body_y + n * pitch + DS_SECTION, tx = x0, k, nl;
		char lines[PLACE_LINES][LB_LINE];

		if (look & SHAREPANEL_WAIT) {
			ds_ring_wait(r, (float)x0 + DS_RING_WAIT_D / 2.0f, (float)y + (float)ls / 2.0f, now);
			tx += DS_RING_WAIT_D + DS_HINT_GAP;
		}
		words(r, fs, note->label, tx, ui_cap_y(fs, y + ls / 2), room - (tx - x0), false, now, UI_TEXT_DIM);
		if (note->value) {
			nl = ui_fill_lines(fs, note->value, room, PLACE_LINES, lines);
			for (k = 0; k < nl; k++) ui_text(r, fs, lines[k], x0, ui_cap_y(fs, y + (k + 1) * ls + ls / 2), -1, UI_TEXT_SOFT);
			if (nl > 1) ui_fit_drawn(note->value);
		}
	}
}

/* ---- a TV's page ------------------------------------------------------------ */

static void link_draw(SDL_Renderer *r, int mid, int cy, bool live, unsigned now)
{
	const SDL_Color c = ui_col(live ? theme()->accent_ink : theme()->track, 255);
	const int lo = mid + LINK_FROM - LINK_THICK / 2, hi = mid + LINK_TO + LINK_THICK / 2;
	const int go = live ? (int)(now % LINK_MS * LINK_PITCH / LINK_MS) : 0;
	int x;

	for (x = lo + go - LINK_PITCH; x < hi; x += LINK_PITCH) {
		const int from = x < lo ? lo : x, to = x + LINK_DASH > hi ? hi : x + LINK_DASH;
		const SDL_Rect q = { from, cy - LINK_THICK / 2, to - from, LINK_THICK };

		if (q.w >= LINK_THICK) ui_round_rect(r, &q, LINK_THICK / 2, c);
	}
}

static void tv_draw(SDL_Renderer *r, const ds_page_frame *f, const menu_row *rows, int n, int sel, const char *note,
                    unsigned look, unsigned now)
{
	const ds_theme *th = theme();
	TTF_Font *fs = ui_font(UI_F_META);
	const int mid = ZYPEROS_SCREEN_W / 2, cy = f->body_y + BAND_ROOM / 2, y0 = f->body_y + BAND_ROOM, pitch = ROW_TALL + DS_RELATED;
	SDL_Rect q = { DS_MARGIN, y0, ZYPEROS_SCREEN_W - 2 * DS_MARGIN, ROW_TALL };
	int i;

	link_draw(r, mid, cy, (look & SHAREPANEL_LIVE) != 0, now);
	meshart_draw(r, MA_HANDHELD, &(SDL_Rect){ mid - HAND_OFF, cy - DS_GRID, 0, 0 }, TV_CELL, 255);
	meshart_draw(r, look & SHAREPANEL_CODE ? MA_PHONE : MA_TV, &(SDL_Rect){ mid + TV_OFF, cy, 0, 0 }, TV_CELL,
	             look & SHAREPANEL_GONE ? GONE_ALPHA : 255);
	if (note) {
		char lines[PLACE_LINES][LB_LINE];
		const int ls = ui_font_line(UI_F_META), nl = ui_balance_lines(fs, note, f->x1 - f->x0, PLACE_LINES, lines);

		for (i = 0; i < nl; i++) ui_text(r, fs, lines[i], mid, ui_line_y(UI_F_META, y0 + DS_SECTION + i * ls), 0, UI_TEXT_SOFT);
		if (nl > 1) ui_fit_drawn(note);
	}
	if (n > 0) {
		float fill, top;

		follow(true, n, n, sel, now, &fill, &top);
		q.y = y0 + (int)(fill * (float)pitch + 0.5f);
		ui_round_rect(r, &q, DS_RADIUS_ROW, ui_col(th->accent, 255));
	}
	for (i = 0; i < n; i++) {
		const bool on = i == sel;
		const SDL_Color ink = ui_col(th->on_accent, 255);
		const int mark = y0 + i * pitch + ROW_TALL / 2, x1 = q.x + q.w - ROW_AIR;
		int room = q.w - 2 * ROW_AIR;

		if (rows[i].value) {
			ui_text(r, fs, rows[i].value, x1, ui_cap_y(fs, mark), 1, on ? ink : UI_TEXT_DIM);
			room -= ui_text_width(fs, rows[i].value) + DS_SECTION;
		}
		words(r, fs, rows[i].label, q.x + ROW_AIR, ui_cap_y(fs, mark), room, !on, now - g_at.sel_at, on ? ink : UI_TEXT);
	}
}

/* ---- the code ------------------------------------------------------------------ */

/* The page with a code to scan (src/codepage.h): the address, the PIN's cells
 * or the words that say there is none, and what to do. Before the code is
 * there they stand empty, and nothing moves when it comes. */
static void code_draw(app *a, const char *title, const menu_row *top, const menu_row *rows, int n, unsigned look, unsigned now)
{
	codepage p = { .title = title, .sub = top[AT_SUB].label, .state = look & SHAREPANEL_HERE ? CODEPAGE_HERE : CODEPAGE_WAITS,
	               .qr = n > 0 ? rows[0].label : "", .open = true, .legend = top[AT_KEYS].label };

	/* The code, the address and the PIN, before the code is there too: who
	 * watches has them, a recording must not. Who sits before a TV did not
	 * come in by the code. Asked here, as the page is drawn from what it was
	 * while it closes */
	if (look & SHAREPANEL_HIDE) private_mark();
	private_mark_live();
	if (n > 0) p.part[p.n++] = (codepage_part){ CODEPAGE_ADDRESS, T(S_SCREENSHARE_ADDRESS), rows[0].value, NULL };
	if (n > 1 && rows[1].value) p.part[p.n++] = (codepage_part){ CODEPAGE_CELLS, rows[1].label, rows[1].value, NULL };
	else if (n > 1) p.part[p.n++] = (codepage_part){ CODEPAGE_WORDS, NULL, rows[1].label, NULL };
	if (top[AT_NOTE].label) p.part[p.n++] = (codepage_part){ CODEPAGE_WORDS, NULL, top[AT_NOTE].label, NULL };
	if (n > 0) p.part[0].more = top[AT_NOTE].value;
	codepage_draw(a, &p, now);
}

/* ---- the panel ---------------------------------------------------------------- */

void screenshare_panel(app *a, const char *heading, const menu_row *rows, int n, int sel, unsigned look, mm_pose pose)
{
	const SDL_Rect screen = { 0, 0, ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H };
	bool posed = pose.scale != 1.0f || pose.alpha != 1.0f;
	const unsigned now = anim_now();
	ds_page_frame f;
	key_hint keys[KEYHINTS_MAX];
	const char *k[KEYHINTS_MAX], *w[KEYHINTS_MAX];
	char buf[256];
	int nk, i;

	if (n < AT_ROWS) return;
	if (posed) posed = panel_pass_begin(a);
	if ((look & (SHAREPANEL_CODE | SHAREPANEL_GONE)) == SHAREPANEL_CODE) {
		code_draw(a, heading, rows, rows + AT_ROWS, n - AT_ROWS, look, now);
		if (posed) panel_pass_end(a, &screen, pose);
		return;
	}
	/* Zyper is glad, but not of a TV that does not answer */
	if (look & SHAREPANEL_CODE) {
		/* where the code was: Zyper and the title stay as they are */
		f = codepage_page(a, heading, rows[AT_SUB].label, look & SHAREPANEL_WARN ? CODEPAGE_WARN : CODEPAGE_STILL, now);
	} else {
		f = page_top(a, look & SHAREPANEL_GONE ? 0.0f : 1.0f);
		head_draw(a->r, &f, heading, rows[AT_SUB].label, rows[AT_SUB].value, look, now);
	}
	if (look & (SHAREPANEL_TV | SHAREPANEL_CODE))
		tv_draw(a->r, &f, rows + AT_ROWS, n - AT_ROWS, sel, rows[AT_NOTE].label, look, now);
	else
		places_draw(a->r, &f, rows + AT_ROWS, n - AT_ROWS, sel, &rows[AT_NOTE], look, now);
	nk = keyhints_unpack(rows[AT_KEYS].label ? rows[AT_KEYS].label : "", buf, sizeof buf, keys, KEYHINTS_MAX);
	for (i = 0; i < nk; i++) {
		k[i] = keys[i].key;
		w[i] = keys[i].label;
	}
	ds_page_foot(a->r, &f, k, w, nk, DS_PAGE_FOOT_GAP, DS_PAGE_FOOT_GAP_TIGHT);
	if (posed) panel_pass_end(a, &screen, pose);
}

void sharepanel_show(app *a, const sharepanel *p)
{
	menu_row rows[AT_ROWS + SHAREPANEL_ROWS];
	const int n = p->n > SHAREPANEL_ROWS ? SHAREPANEL_ROWS : p->n;
	int i;

	rows[AT_SUB] = (menu_row){ p->sub, p->name, false };
	rows[AT_NOTE] = (menu_row){ p->note, p->more, false };
	rows[AT_KEYS] = (menu_row){ keyhints_legend(p->keys, p->nkeys), NULL, false };
	for (i = 0; i < n; i++) rows[AT_ROWS + i] = p->rows[i];
	g_every = p->every;
	panel_show(a, PANEL_SHARE, T(S_SCREENSHARE_ROW), rows, AT_ROWS + n, p->sel, 0, p->look, NULL, false, 0, NULL);
}
