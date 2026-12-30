/* SPDX-License-Identifier: GPL-3.0-only */
/* See codepage.h. */
#include "codepage.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "design.h"
#include "ds/layout.h"
#include "ds/focus.h"      /* ds_round_ring */
#include "ds/mark.h"
#include "ds/panel.h"      /* ds_panel_legend */
#include "hotpanel.h"      /* the code's tile */
#include "linebreak.h"
#include "look.h"
#include "panel.h"
#include "platform.h"
#include "private.h"
#include "theme.h"
#include "ui.h"
#include "usbdrive_screen.h"   /* draw_background */
#include "zyperdraw.h"

#define DOT (3 * DS_GRID / 2)

/* What the page waits for: three dots going round (src/linkpanel.c's), or
 * one, still, for somebody who is there; from x, their middle at cy, none
 * past x1 */
static void dots_draw(SDL_Renderer *r, int x, int cy, int x1, codepage_state st, unsigned now)
{
	static const float A[3] = { 1.0f, 0.6f, 0.3f };
	const int n = st == CODEPAGE_WAITS ? 3 : st == CODEPAGE_HERE ? 1 : 0;
	int i;

	for (i = 0; i < n && x + DOT <= x1; i++, x += DOT + DS_GRID)
		ui_round_rect(r, &(SDL_Rect){ x, cy - DOT / 2, DOT, DOT }, DOT / 2,
		              ui_col(theme()->accent_ink, n == 1 ? 255 : (Uint8)(255.0f * A[(i - (int)(now / 300 % 3) + 3) % 3])));
}

/* ---- the page ------------------------------------------------------------- */

static TTF_Font *words_font(hotfit_size size)
{
	TTF_Font *f = size == HOT_SUPPORT ? ui_face_at(DS_TYPE_SUPPORT, false) : NULL;

	return f ? f : ui_font(size == HOT_MENU ? UI_F_MENU : UI_F_META);
}

static int address_width(void *ctx, bool small, const char *s)
{
	(void)ctx;
	return ui_text_tabular_width(ui_font(small ? UI_F_META : UI_F_MENU), s);
}

static int words_width(void *ctx, hotfit_size size, const char *s)
{
	(void)ctx;
	return ui_text_width(words_font(size), s);
}

/* A try: a size that is too large for the words is not what is drawn. What
 * is drawn cut is said by codepage_column */
static int words_lines(void *ctx, hotfit_size size, const char *text, int room, int cap, char lines[][LB_LINE])
{
	int n;

	(void)ctx;
	ui_fit_away(true);
	n = ui_balance_lines(words_font(size), text, room, cap, lines);
	ui_fit_away(false);
	return n;
}

/* An address, whole and still: on one line where the room lets it, else
 * broken after the host, and smaller only then (hotfit.h) */
static void address_draw(SDL_Renderer *r, int x, int y, const hotfit *f)
{
	const ui_font_role role = f->small ? UI_F_META : UI_F_MENU;

	for (int i = 0; i < f->lines; i++)
		ui_text_tabular(r, ui_font(role), f->line[i], x, ui_line_y(role, y + i * (f->small ? DS_LINE_META : DS_LINE_MENU)), -1, UI_TEXT);
}

/* A PIN's four cells, side by side across `room`: **raised** in an **edge**
 * frame, a digit each in **title**, as the browser's four boxes take it */
static void cells_draw(SDL_Renderer *r, int x, int y, int room, int h, const char *pin)
{
	const ds_theme *t = theme();
	TTF_Font *f = ui_font(UI_F_TITLE);
	const int n = *pin ? (int)strlen(pin) : 4, w = (room - (n - 1) * HOT_CELL_GAP) / n;

	for (int i = 0; i < n; i++, x += w + HOT_CELL_GAP) {
		SDL_Rect k = { x, y, w, h };
		char d[2] = { *pin ? pin[i] : '\0', '\0' };

		ui_round_rect(r, &k, DS_RADIUS_KEY, ui_col(t->edge, 255));
		ui_round_rect(r, &(SDL_Rect){ k.x + DS_FRAME, k.y + DS_FRAME, k.w - DS_FRAME * 2, k.h - DS_FRAME * 2 },
		              DS_RADIUS_KEY - DS_FRAME, ui_col(t->raised, 255));
		if (d[0]) ui_text(r, f, d, k.x + k.w / 2, ui_cap_y(f, k.y + k.h / 2), 0, UI_TEXT);
	}
}

/* A value where it fits, sliding where it is wider (a network's name of 32
 * letters); an address never comes here */
static void value_draw(SDL_Renderer *r, TTF_Font *f, const char *s, int x, int y, int room, int align, unsigned now, SDL_Color c)
{
	if (ui_text_tabular_width(f, s) <= room) ui_text_tabular(r, f, s, align > 0 ? x + room : x, y, align, c);
	else ui_text_marquee(r, f, s, x, y, room, now, c);
}

/* A step's number on its disc, `lh` the line of words it is level with. With
 * one of them to do now that one's disc is **accent**, and the others an
 * **edge** ring, a tick in it once done; else each is **raised**. The ink of
 * the words beside it. */
static SDL_Color step_draw(SDL_Renderer *r, int x, int y, int lh, int step, int now_at)
{
	TTF_Font *f = ui_face_at(DS_TYPE_SUPPORT, true);
	const bool now = step == now_at, done = step < now_at;
	const SDL_Color c = !now_at || done ? UI_TEXT_SOFT : now ? UI_TEXT : UI_TEXT_DIM;
	const SDL_Rect disc = { x, y + (lh - HOT_DISC) / 2, HOT_DISC, HOT_DISC };
	const SDL_Rect hole = { disc.x + DS_FRAME, disc.y + DS_FRAME, HOT_DISC - 2 * DS_FRAME, HOT_DISC - 2 * DS_FRAME };
	char no[8];

	if (now_at && !now) ds_round_ring(r, disc, hole, HOT_DISC / 2, HOT_DISC / 2 - DS_FRAME, ui_col(theme()->edge, 255));
	else ui_round_rect(r, &disc, HOT_DISC / 2, ui_col(now_at ? theme()->accent : theme()->raised, 255));
	if (done) {
		ui_glyph_draw(r, UI_GLYPH_CHECK, x + HOT_DISC / 2, y + lh / 2, DS_LINE_CHROME, c);
	} else if (f) {
		snprintf(no, sizeof no, "%d", step);
		ui_text(r, f, no, x + HOT_DISC / 2, ui_cap_y(f, y + lh / 2), 0,
		        now ? ui_col(theme()->on_accent, 255) : now_at ? c : UI_TEXT);
	}
	return c;
}

static const hotfit_face FACE = { address_width, words_width, words_lines, NULL };

/* ---- the column, kept ----
 *
 * Its words are tried in up to three sizes and broken into lines in each,
 * which measures hundreds of texts (ui.c keeps breaks of three lines at the
 * most), and nothing of that changes from one frame to the next. So a column
 * is laid out once and kept until its parts, its room or the faces are others
 * (ui_text_memo_age: the language's too): what moves on a page, the dots, the
 * percent, a step ticked, is none of these. Four are kept, for About's two
 * pages as one turns to the other, in the room each was tried in. The main
 * thread's alone, as every page is. */
#define KEPT 4
static struct {
	unsigned long long of;
	unsigned used;
	hotfit_column c;
} kept[KEPT];

static unsigned long long hash_more(unsigned long long h, const void *p, size_t n)
{
	for (const unsigned char *b = p; n--; b++) h = (h ^ *b) * 1099511628211ull;
	return h;
}

static unsigned long long hash_text(unsigned long long h, const char *s)
{
	/* none and "" are two, and a text ends where the next begins */
	return s ? hash_more(h, s, strlen(s) + 1) : hash_more(h, "\1", 1);
}

static const hotfit_column *column_kept(const codepage *p, int room, int tall)
{
	static unsigned clock;
	const int at[] = { p->n, room, tall, (int)ui_text_memo_age() };
	unsigned long long of = hash_more(14695981039346656037ull, at, sizeof at);
	int i, k = 0;

	for (i = 0; i < p->n; i++) {
		const codepage_part *q = &p->part[i];
		const int kind = (int)q->kind;

		of = hash_text(hash_text(hash_text(hash_more(of, &kind, sizeof kind), q->name), q->value), q->more);
	}
	for (i = 0; i < KEPT; i++) {
		if (kept[i].used && kept[i].of == of) {
			kept[i].used = ++clock;
			return &kept[i].c;
		}
		if (kept[i].used < kept[k].used) k = i;
	}
	hotfit_column_of(p->part, p->n, room, tall, &FACE, &kept[k].c);
	kept[k].of = of;
	kept[k].used = ++clock;
	return &kept[k].c;
}

void codepage_close_up(codepage *p, int room, int tall)
{
	hotfit_close_up(p->part, p->n, column_kept(p, room, tall));
}

void codepage_column_of(const codepage *p, int room, int tall, hotfit_column *c)
{
	*c = *column_kept(p, room, tall);
}

/* The parts, beside the tile */
void codepage_column(SDL_Renderer *r, const codepage *p, int x, int top, int room, int tall, unsigned now)
{
	const hotfit_column *c = column_kept(p, room, tall);
	TTF_Font *fm = ui_font(UI_F_META), *fv = ui_font(UI_F_MENU), *fw = words_font(c->size);
	int i, k, step = 0, lh, y;

	lh = hotfit_line(c->size);
	for (i = 0; i < c->n; i++) {
		const codepage_part *q = &p->part[i];
		const hotfit_part *f = &c->part[i];
		SDL_Color ink = i + 1 == p->warn ? ui_col(theme()->warning, 255) : UI_TEXT_SOFT;

		y = top + f->y;
		switch (q->kind) {
		case CODEPAGE_NAME:
		case CODEPAGE_ADDRESS:
		case CODEPAGE_CELLS:
			ui_text(r, fm, q->name, x, ui_line_y(UI_F_META, y), -1, UI_TEXT_DIM);
			if (q->kind == CODEPAGE_NAME) value_draw(r, fv, q->value, x, ui_line_y(UI_F_MENU, y + DS_LINE_META), room, -1, now, UI_TEXT);
			else if (q->kind == CODEPAGE_ADDRESS) address_draw(r, x, y + DS_LINE_META, &f->at);
			else cells_draw(r, x, y + DS_LINE_META + HOT_CELL_TOP, room, c->cell, q->value);
			break;
		case CODEPAGE_STEP:
			ink = step_draw(r, x, y, lh, ++step, p->step_now);
			break;
		case CODEPAGE_ROW:
			k = ui_text(r, fw, q->name, x, ui_cap_y(fw, y + lh / 2), -1, UI_TEXT_SOFT) + HOT_ROW_GAP;
			value_draw(r, fw, q->value, x + k, ui_cap_y(fw, y + lh / 2), room - k, 1, now, UI_TEXT_DIM);
			break;
		case CODEPAGE_WORDS:
		case CODEPAGE_LINK:
			break;
		}
		if (q->kind == CODEPAGE_ADDRESS) y += f->h - f->n * lh;
		for (k = 0; k < f->n; k++) {
			const bool low = k >= f->n - f->low;
			TTF_Font *fl = low ? words_font(HOT_SUPPORT) : fw;
			const int h = low ? DS_LINE_SUPPORT : lh;

			ui_text(r, fl, f->line[k], q->kind == CODEPAGE_STEP ? x + HOT_DISC + HOT_DISC_GAP : x, ui_cap_y(fl, y + h / 2), -1, ink);
			y += h;
		}
		/* drawn in lines, said whole to the host's check */
		if (f->n > 0) {
			const char *said = private_plain(q->kind == CODEPAGE_ADDRESS ? q->more : q->kind == CODEPAGE_LINK ? q->name : q->value);

			if (f->n > 1) ui_fit_drawn(said);
			ui_fit_cut(said, (char (*)[LB_LINE])f->line, f->n);
		}
	}
}

/* `s` on up to two lines of `f`, the capitals of one line, or of the middle of
 * two `step` apart, at `cy` */
static void head_lines(SDL_Renderer *r, TTF_Font *f, const char *s, int x, int cy, int step, int room, SDL_Color c)
{
	char lines[2][LB_LINE];
	const int n = ui_balance_lines(f, s, room, 2, lines);

	if (n > 1) ui_fit_drawn(private_plain(s));
	for (int i = 0; i < n; i++) ui_text(r, f, lines[i], x, ui_cap_y(f, cy + (2 * i - (n - 1)) * step / 2), -1, c);
}

/* Zyper, and beside him the title and its line: each smaller where it is
 * wider than the page. Past that the title is cut and the line, a file's news,
 * slides, or with `tall`, no code under them, it goes over two lines. A title
 * alone stands at the middle of him, on two lines where it needs them. */
static void head_draw(SDL_Renderer *r, const char *title, const char *sub, codepage_state st, bool tall, unsigned now)
{
	TTF_Font *ft = ui_font(UI_F_TITLE), *fs = ui_font(UI_F_META);
	const int x1 = ZYPEROS_SCREEN_W - HOT_LEFT;
	const int dots = st == CODEPAGE_WAITS ? 3 * DOT + 2 * DS_GRID : st == CODEPAGE_HERE ? DOT : 0;
	const SDL_Color c = st == CODEPAGE_WARN ? ui_col(theme()->warning, 255) : UI_TEXT_SOFT;
	int x = HOT_LEFT, room, w;
	char fit[192];

	if (!look_zyper_off()) {
		const float smile = st == CODEPAGE_WARN ? 0.0f : 1.0f;
		const int cx = HOT_LEFT + HOT_ZYPER_H / 2;
		float sc = 1.0f, sy;
		SDL_Rect q;
		int cell, zw = HOT_ZYPER_H, dx = 0;

		/* his cells' left on the page's own, whatever a cell is there */
		SDL_RenderGetScale(r, &sc, &sy);
		if (sc > 0.0f && zyper_cells_box(r, (float)cx, HOT_ZYPER_Y, HOT_ZYPER_H, ZYPER_TILT_DEG, smile, &q, &cell)) {
			zw = (int)((float)q.w / sc + 0.5f);
			dx = HOT_LEFT - (int)((float)q.x / sc + 0.5f);
		}
		draw_zyper(r, (float)(cx + dx), HOT_ZYPER_Y, HOT_ZYPER_H, ZYPER_TILT_DEG, smile, 0.0f, 255);
		x += zw + 3 * DS_GRID;
	}
	room = x1 - x;
	if (!sub || !*sub) {
		head_lines(r, ft, title, x, HOT_ZYPER_Y, 2 * DS_PAGE_HEAD_STEP, room, UI_TEXT);
		return;
	}
	if (ui_text_width(ft, title) > room) ft = ui_font(UI_F_LABEL);
	ui_fit_text(ft, title, fit, sizeof fit, room);
	ui_text(r, ft, fit, x, ui_cap_y(ft, HOT_TITLE_Y), -1, UI_TEXT);
	room -= dots ? dots + 2 * DS_GRID : 0;
	if (tall && ui_text_width(fs, sub) > room) {
		head_lines(r, fs, sub, x, HOT_SUB_Y + DS_LINE_META / 2, DS_LINE_META, room, c);
		return;
	}
	if (ui_text_width(fs, sub) > room) fs = words_font(HOT_SUPPORT);
	w = ui_text_width(fs, sub);
	if (w <= room) ui_text(r, fs, sub, x, ui_cap_y(fs, HOT_SUB_Y), -1, c);
	else ui_text_marquee(r, fs, sub, x, ui_cap_y(fs, HOT_SUB_Y), w = room, now, c);
	dots_draw(r, x + w + 2 * DS_GRID, HOT_SUB_Y, x1, st, now);
}

/* The page's rows: the line under the title and the code, live for one that
 * is anybody's; the keys and the numbers; and two for each part, what it says
 * and what kind it is */
enum { CP_TOP, CP_KEYS, CP_PART, CP_ROWS = CP_PART + 2 * CODEPAGE_PARTS };

void codepage_show(app *a, const codepage *p)
{
	menu_row rows[CP_ROWS];
	char say[48], kind[CODEPAGE_PARTS][8];
	int i, n = CP_PART;

	snprintf(say, sizeof say, "%d %d %d %d %d %d", (int)p->state, p->step_now, p->dim, p->percent, p->warn, p->quiet);
	rows[CP_TOP] = (menu_row){ p->sub ? p->sub : "", p->qr ? p->qr : "", p->open };
	rows[CP_KEYS] = (menu_row){ p->legend, say, false };
	for (i = 0; i < p->n; i++) {
		snprintf(kind[i], sizeof kind[i], "%d", (int)p->part[i].kind);
		rows[n++] = (menu_row){ p->part[i].name, p->part[i].value, false };
		rows[n++] = (menu_row){ kind[i], p->part[i].more, false };
	}
	panel_show(a, PANEL_CODE, p->title, rows, n, -1, 0, 0u, NULL, false, 0, NULL);
}

void codepage_panel(app *a, const char *heading, const menu_row *rows, int n, mm_pose pose)
{
	const SDL_Rect screen = { 0, 0, ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H };
	bool posed = pose.scale != 1.0f || pose.alpha != 1.0f;
	int state = 0, dim = 0, i;
	codepage p;

	if (n < CP_PART) return;
	p = (codepage){ .title = heading, .sub = rows[CP_TOP].label, .qr = rows[CP_TOP].value, .open = rows[CP_TOP].live,
	                .legend = rows[CP_KEYS].label };
	if (rows[CP_KEYS].value) sscanf(rows[CP_KEYS].value, "%d %d %d %d %d %d", &state, &p.step_now, &dim, &p.percent, &p.warn, &p.quiet);
	p.state = (codepage_state)state;
	p.dim = dim != 0;
	for (i = CP_PART; i + 1 < n && p.n < CODEPAGE_PARTS; i += 2)
		p.part[p.n++] = (codepage_part){ (codepage_kind)atoi(rows[i + 1].label), rows[i].label, rows[i].value, rows[i + 1].value };
	if (posed) posed = panel_pass_begin(a);
	codepage_draw(a, &p, anim_now());
	if (posed) panel_pass_end(a, &screen, pose);
}

ds_page_frame codepage_ground(app *a)
{
	ds_page_frame pf = ds_page_frame_of(!look_zyper_off());
	const int more = pf.body.y - HOT_BODY_Y;

	draw_background(a);
	pf.x0 = pf.body.x = HOT_LEFT;
	pf.x1 = ZYPEROS_SCREEN_W - HOT_LEFT;
	pf.body.w = pf.x1 - pf.x0;
	pf.body.y = pf.body_y = HOT_BODY_Y;
	pf.body.h += more;
	return pf;
}

void codepage_head(app *a, const char *title, const char *sub, codepage_state st, unsigned now)
{
	head_draw(a->r, title, sub, st, true, now);
}

ds_page_frame codepage_page(app *a, const char *title, const char *sub, codepage_state st, unsigned now)
{
	const ds_page_frame pf = codepage_ground(a);

	codepage_head(a, title, sub, st, now);
	return pf;
}

/* The bar at the foot of a tile whose code is dimmed: as far in as the light
 * round a code, in the light theme's colors, as the tile is */
static void tile_bar(SDL_Renderer *r, int x, int y, int side, int percent)
{
	const ds_theme *t = &DS_THEME[DS_LIGHT];
	const SDL_Rect q = { x + 4 * DS_GRID, y + side - 3 * DS_GRID, side - 8 * DS_GRID, UI_BAR_H };

	ds_bar_in(r, &q, q.w * (percent < 0 ? 0 : percent > 100 ? 100 : percent) / 100, ui_col(t->track, 255), ui_col(t->accent_ink, 255));
}

void codepage_tile(SDL_Renderer *r, const codepage *p, int x, int y, int side)
{
	if (!p->qr || !*p->qr) {
		hotpanel_code_none(r, x, y, side);
		return;
	}
	if (!p->open) private_mark();
	hotpanel_code_in_open(r, x, y, side, side / (hotpanel_code_modules(p->qr) + 2 * (p->quiet ? p->quiet : HOT_QUIET)), p->qr);
	if (!p->dim) return;
	ui_round_rect(r, &(SDL_Rect){ x + DS_FRAME, y + DS_FRAME, side - 2 * DS_FRAME, side - 2 * DS_FRAME }, DS_RADIUS_ROW - DS_FRAME,
	              ui_col(DS_THEME[DS_LIGHT].surface, 191));
	tile_bar(r, x, y, side, p->percent);
}

void codepage_draw(app *a, const codepage *p, unsigned now)
{
	SDL_Renderer *r = a->r;
	const int w = ZYPEROS_SCREEN_W, foot = canvas_foot_y();
	const int side = hotfit_tile(w, foot), top = hotfit_tile_y(w, foot), room = hotfit_room(w, foot);

	/* The whole page, before its code is there too */
	if (!p->open) private_mark();   /* also with an empty tile: the column has its PIN */
	draw_background(a);
	head_draw(r, p->title, p->sub, p->state, false, now);
	codepage_tile(r, p, HOT_LEFT, top, side);
	codepage_column(r, p, w - HOT_LEFT - room, top, room, side, now);
	ds_panel_legend(r, p->legend, DS_INSET, w - DS_INSET, foot);
}

/* ---- the cable's PIN ------------------------------------------------------- */

int codepage_pin_w(const char *pin)
{
	const int n = (int)strlen(pin);

	return n * CODEPAGE_KEY_W + (n - 1) * CODEPAGE_KEY_GAP;
}

void codepage_pin(SDL_Renderer *r, int x, int y, const char *pin)
{
	const ds_theme *t = theme();
	TTF_Font *f = ui_font(UI_F_TITLE);

	for (; *pin; pin++, x += CODEPAGE_KEY_W + CODEPAGE_KEY_GAP) {
		SDL_Rect k = { x, y, CODEPAGE_KEY_W, CODEPAGE_KEY_H };
		char d[2] = { *pin, '\0' };

		ui_round_rect(r, &k, DS_RADIUS_KEY, ui_col(t->edge, 255));
		ui_round_rect(r, &(SDL_Rect){ k.x + DS_FRAME, k.y + DS_FRAME, k.w - DS_FRAME * 2, k.h - DS_FRAME * 2 },
		              DS_RADIUS_KEY - DS_FRAME, ui_col(t->raised, 255));
		ui_text(r, f, d, k.x + k.w / 2, ui_cap_y(f, k.y + k.h / 2), 0, UI_TEXT);
	}
}
