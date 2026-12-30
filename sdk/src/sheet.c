/* SPDX-License-Identifier: MIT */
/* The bottom sheet: the system's bottom menu for an app's own page.
 *
 * It is the launcher's (src/ds/bottom_menu.c), its measures the same tokens
 * (ZY_BOTTOM_*): the scrim, a panel that is ZY_BOTTOM_SIDE from the
 * screen's sides with its foot the screen's, the title, its lines, the
 * rule, and ZY_BOTTOM_ROWS rows at the most, the one under the cursor on
 * the accent's fill. More rows are gone through in a window, with the more
 * marks over and under it, and beside it a bar: the rail's width, as high
 * as the rows, its thumb as much of it as is in sight. It stands between
 * the fill's end and the panel's edge, so no row is narrower for it.
 *
 * It rises ZY_BOTTOM_RISE in ZY_MS_MOVE from the time it is told it
 * opened. It keeps nothing between frames, so an app that asks for a row's
 * place too gives both calls the frame's one reading of the clock (`now`):
 * a millisecond between two readings is a pixel of the rise. */
#include "internal.h"

#include <zyper/tokens.h>

/* The two sizes it writes in are roles of the system's */
_Static_assert(ZY_BOTTOM_TITLE_SIZE == ZY_TYPE_GAME_TITLE && ZY_BOTTOM_ROW_SIZE == ZY_TYPE_META, "the sheet's sizes have a role");

struct lay {
	int x, y, w, h;      /* the panel, where it is now */
	int rule_y, rows_y;
	int vis, top;        /* the rows in sight, and the first of them */
	bool rises;
};

static bool layout(zy_app *app, const zy_sheet *s, struct lay *l, const char *who)
{
	const zy_screen *sc;
	int lines, body;

	if (!zy__can_draw(app, who)) return false;
	if (!s || !s->rows || s->n < 1 || s->cursor < 0 || s->cursor >= s->n) {
		zy__fail("%s: %s", who, !s || !s->rows || s->n < 1 ? "a sheet with no rows" : "its cursor is on none of its rows");
		return false;
	}
	sc = &app->screen;
	lines = s->n_lines < 0 ? 0 : s->n_lines > ZY_SHEET_LINES ? ZY_SHEET_LINES : s->n_lines;
	body = ZY_BOTTOM_TOP + ZY_BOTTOM_TITLE + lines * ZY_BOTTOM_LINE;
	l->vis = s->n < ZY_BOTTOM_ROWS ? s->n : ZY_BOTTOM_ROWS;
	/* The window goes only as far as the cursor makes it */
	l->top = s->top > s->n - l->vis ? s->n - l->vis : s->top;
	if (l->top < s->cursor - l->vis + 1) l->top = s->cursor - l->vis + 1;
	if (l->top > s->cursor) l->top = s->cursor;
	if (l->top < 0) l->top = 0;
	l->x = ZY_BOTTOM_SIDE;
	l->w = sc->units_w - 2 * ZY_BOTTOM_SIDE;
	l->h = body + ZY_BOTTOM_ROWS_AT + l->vis * ZY_BOTTOM_ROW + ZY_BOTTOM_FOOT;
	l->y = sc->units_h - l->h;
	l->rises = false;
	if (s->at) {
		const unsigned since = (s->now ? s->now : zy__ms(app)) - s->at;

		if (since < ZY_MS_MOVE) {
			l->rises = true;
			l->y += (int)((float)ZY_BOTTOM_RISE * (1 - zy_ease(ZY_MS_MOVE_CURVE, (float)since / ZY_MS_MOVE)) + 0.5f);
		}
	}
	l->rule_y = l->y + body + ZY_BOTTOM_RULE_AT;
	l->rows_y = l->y + body + ZY_BOTTOM_ROWS_AT;
	return true;
}

/* A line of `role`, `size` high, its capitals' middle at `mid` */
static void words(zy_app *app, zy_text_role role, int size, int x, int mid, int w, zy_color c, const char *s, bool on)
{
	if (s && *s && w > 0) zy_text_fit(app, role, x, mid - size * 2 / 5, w, c, s, on ? ZY_FIT_SLIDE : ZY_FIT_ELLIPSIS);
}

static void row_draw(zy_app *app, const struct lay *l, const zy_sheet_row *r, int y, bool on)
{
	const zy_theme *t = &app->look.theme;
	const int x = l->x + ZY_BOTTOM_PAD, mid = y + ZY_BOTTOM_ROW / 2, room = l->w - 2 * ZY_BOTTOM_PAD;
	zy_color over = t->on_accent;
	int left = room;

	if (r->dead) over.a = 140;
	if (on) zy_fill_round(app, l->x + ZY_BOTTOM_FILL_IN, y, l->w - 2 * ZY_BOTTOM_FILL_IN, ZY_BOTTOM_ROW, ZY_RADIUS_ROW, t->accent);
	if (r->value && *r->value) {
		int ww = 0, vw = 0, most;

		zy_text_size(app, ZY_TEXT_META, r->word, &ww, NULL);
		zy_text_size(app, ZY_TEXT_META, r->value, &vw, NULL);
		/* The value has what the words leave, and half the row at the least */
		most = room - ZY_BOTTOM_VALUE_GAP - ww;
		if (most < room / 2) most = room / 2;
		if (vw > most) vw = most;
		words(app, ZY_TEXT_META, ZY_TYPE_META, x + room - vw, mid, vw, on ? over : t->text_dim, r->value, on);
		left = room - vw - ZY_BOTTOM_VALUE_GAP;
	}
	words(app, ZY_TEXT_META, ZY_TYPE_META, x, mid, left, on ? over : r->dead ? t->text_dim : t->text_soft, r->word, on);
}

int zy_sheet_draw(zy_app *app, const zy_sheet *s)
{
	const zy_theme *t;
	struct lay l;
	int k, y, inner;

	if (!layout(app, s, &l, "zy_sheet_draw")) return -1;
	t = &app->look.theme;
	inner = l.w - 2 * ZY_BOTTOM_PAD;
	zy__round(app, 0, 0, (float)app->screen.w, (float)app->screen.h, 0, 0, t->scrim);
	/* The foot's corners are under the screen's edge, risen or rising */
	k = l.h + ZY_RADIUS_PANEL + ZY_BOTTOM_RISE;
	zy_fill_round(app, l.x, l.y, l.w, k, ZY_RADIUS_PANEL, t->edge);
	zy_fill_round(app, l.x + ZY_FRAME, l.y + ZY_FRAME, l.w - 2 * ZY_FRAME, k - 2 * ZY_FRAME, ZY_RADIUS_PANEL - ZY_FRAME, t->surface);
	y = l.y + ZY_BOTTOM_TOP;
	words(app, ZY_TEXT_GAME_TITLE, ZY_TYPE_GAME_TITLE, l.x + ZY_BOTTOM_PAD, y + ZY_BOTTOM_TITLE / 2, inner, t->text, s->title, false);
	y += ZY_BOTTOM_TITLE;
	for (k = 0; k < s->n_lines && k < ZY_SHEET_LINES; k++, y += ZY_BOTTOM_LINE)
		words(app, ZY_TEXT_META, ZY_TYPE_META, l.x + ZY_BOTTOM_PAD, y + ZY_BOTTOM_LINE / 2, inner, t->text_dim, s->line[k], false);
	zy_fill_round(app, l.x + ZY_BOTTOM_PAD, l.rule_y, inner, ZY_RULE, 0, t->edge);
	if (l.vis < s->n) {
		const int bx = l.x + l.w - ZY_BOTTOM_BAR_IN - ZY_BAR, high = l.vis * ZY_BOTTOM_ROW, cx = l.x + l.w / 2;

		/* (the upper mark's foot is on the first row's edge: the rows go over it) */
		if (l.top > 0) zy__more(app, cx, l.rule_y + ZY_RULE + ZY_BOTTOM_MORE_UP, true);
		if (l.top + l.vis < s->n) zy__more(app, cx, l.rows_y + high + ZY_BOTTOM_MORE_DOWN, false);
		zy_fill_round(app, bx, l.rows_y, ZY_BAR, high, ZY_BAR / 2, t->track);
		zy_fill_round(app, bx, l.rows_y + high * l.top / s->n, ZY_BAR, high * l.vis / s->n, ZY_BAR / 2, t->text_dim);
	}
	for (k = 0; k < l.vis; k++)
		row_draw(app, &l, &s->rows[l.top + k], l.rows_y + k * ZY_BOTTOM_ROW, l.top + k == s->cursor);
	/* It moves: zy_sliding says so until a frame is shown at rest */
	if (l.rises) app->slide_drawn = true;
	return l.top;
}

bool zy_sheet_row_box(zy_app *app, const zy_sheet *s, int row, int *x, int *y, int *w, int *h)
{
	struct lay l;

	if (!layout(app, s, &l, "zy_sheet_row_box") || row < l.top || row >= l.top + l.vis) return false;
	if (x) *x = l.x + ZY_BOTTOM_PAD;
	if (y) *y = l.rows_y + (row - l.top) * ZY_BOTTOM_ROW;
	if (w) *w = l.w - 2 * ZY_BOTTOM_PAD;
	if (h) *h = ZY_BOTTOM_ROW;
	return true;
}
