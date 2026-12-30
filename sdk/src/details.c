/* SPDX-License-Identifier: MIT */
/* Details: the menu X opens for the item under the cursor, as the system
 * draws a menu.
 *
 * One panel over the screen, on the scrim, the question's own panel: the
 * item's name as its heading over a rule, and under it what can be done
 * with the item, a row each in menu. The row under the cursor is the
 * accent's fill, which glides from row to row. The app's own rows come
 * first, in the order it gave them, each with a value at its end where the
 * app gave it one; then Favorite, with On or Off at the row's end, and
 * Delete last, its word in the warning's color while the cursor is not on
 * it. Those two words are the system's, in the player's language
 * (words.h), so every app's Details says them the same way.
 *
 * The measures are the system's menu panel's: a panel of ZY_PANEL_W with
 * ZY_MENU_PAD of padding, the heading in label over ZY_MENU_PAD, its rule,
 * half a padding, the rows ZY_MENU_ROW tall and a padding under the last;
 * a row's words a padding in from the panel's sides and the fill half a
 * padding in; a value at the row's right end in text-dim, with a row's
 * height of air between it and the row's words. A heading too long for one
 * line slides, as a name does. A row's words too long for their room, which
 * is what the value leaves, are set in meta, and past that the row under
 * the cursor slides and the others are cut.
 *
 * A panel is no higher than the screen leaves it under TOP and over
 * ZY_INSET. More rows than that holds are a window on the list, as many
 * whole rows as fit, and the list goes round in it as the system's long
 * menus do: past the last row a seam, the heading's rule across the middle
 * of a row's height, then the first row again. The window moves only when
 * the cursor would leave it, and then the rows give: they start where they
 * were and slide a row into place in ZY_MS_QUICK, while the fill holds
 * still at the window's edge. A small triangle over the window and one
 * under it, ZY_MORE_W by ZY_MORE_H in text-dim and ZY_RELATED clear of the
 * rows, say the list goes on both ways.
 *
 * A note, where the app gave one, is the foot of a list as the system
 * draws one under an option's choices: a rule half a padding under the
 * rows, then the note in meta and text-dim, each line in the middle, with
 * a sixth of a padding over and under it, and the panel's own padding
 * under that is the foot's smaller one (seven twelfths). It takes no
 * cursor. Over a window that scrolls the foot stays still, the triangle
 * under the window has its own room over the foot's rule, and the padding
 * under it is whole. Nothing of a note is cut: the panel grows by its
 * lines, the window gets shorter for them, and a note that would leave no
 * row in sight is refused.
 *
 * Up and Down move the cursor as a list's (zy_scroll): round on a press,
 * to the end when held. A takes the row. B closes it, and so does X: the
 * button that opened it. It ends cut short where the system took the app's
 * turn first (a pause, a quit, the second card gone out), and the event
 * that cut it is the app's next. A row is the player's from the press that
 * took it, whatever comes while the panel leaves.
 *
 * It opens in ZY_MS_MOVE from 96% of its size and leaves in ZY_MS_EXIT; a
 * press while it leaves ends it at once. It sounds as the system's menus
 * do: move, accept, back, and deny where there is nothing to open. */
#include "internal.h"
#include "words.h"

#include <zyper/tokens.h>

#include <SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A panel is never higher than this, clear of where a screen's header is */
#define TOP       96
#define OPEN_FROM 0.96f
/* The most rows a menu has: the app's and the system's two */
#define ROWS      (ZY_DETAILS_ROWS + 2)
/* No result yet */
#define NONE      (-100)

struct row {
	const char *label, *value;   /* the value NULL for a row with none */
	int  result;                 /* what zy_details returns for it */
	bool loses;                  /* its word in the warning's color */
};

struct lay {
	int x, y, w, h;              /* the panel */
	int head_h, rows_y;
	struct row row[ROWS];
	int n;
	int vis;                     /* the rows in sight: all of them, or a window's */
	const char *note;            /* NULL for none */
	int note_lines, rule_y, note_y;
};

/* Whether the rows are a window on a list that goes round */
static bool round_list(const struct lay *l)
{
	return l->vis < l->n;
}

/* False, with zy_error set, for a note that leaves no row in sight */
static bool layout(zy_app *app, const zy_details_menu *m, struct lay *l)
{
	const zy_screen *s = &app->screen;
	const int pad = ZY_MENU_PAD, wide = s->units_w - 2 * ZY_INSET;
	const int avail = s->units_h - TOP - ZY_INSET;
	/* What a foot takes of the panel under its rows: its rule's row, the
	 * note with its air, and over a window the triangle's room */
	const int rule_h = pad / 2 + ZY_RULE, air = pad / 6, mark = ZY_MORE_H + ZY_RELATED;
	int i, top, foot = 0;

	memset(l, 0, sizeof *l);
	for (i = 0; i < m->n; i++) l->row[l->n++] = (struct row){ m->rows[i], m->values ? m->values[i] : NULL, i, false };
	if (m->flags & (ZY_DETAILS_WITH_FAVORITE | ZY_DETAILS_IS_FAVORITE))
		l->row[l->n++] = (struct row){ zy__word(app, ZY_WORD_FAVORITE),
		                               zy__word(app, m->flags & ZY_DETAILS_IS_FAVORITE ? ZY_WORD_ON : ZY_WORD_OFF),
		                               ZY_DETAILS_FAVORITE, false };
	if (m->flags & ZY_DETAILS_WITH_DELETE)
		l->row[l->n++] = (struct row){ zy__word(app, ZY_WORD_DETAILS_DELETE), NULL, ZY_DETAILS_DELETE, true };
	l->w = ZY_PANEL_W < wide ? ZY_PANEL_W : wide;
	l->head_h = ZY_TYPE_LABEL + pad;
	top = l->head_h + pad / 2;
	if (l->n && m->note && *m->note) {
		l->note = m->note;
		l->note_lines = zy_text_line_count(app, ZY_TEXT_META, l->w - 2 * pad, m->note);
		foot = rule_h + air + l->note_lines * ZY_LINE_META + air;
	}
	l->vis = l->n;
	/* All of it, the foot's smaller padding under a note */
	l->h = top + l->n * ZY_MENU_ROW + (foot ? foot + pad - pad * 5 / 12 : pad);
	if (l->h > avail) {
		/* A window: as many whole rows as the screen leaves, the foot
		 * still under them */
		if (foot) foot += mark;
		l->vis = (avail - top - foot - pad) / ZY_MENU_ROW;
		if (l->vis < 1) {
			zy__fail("zy_details: its note takes %d lines, which leaves no row in sight: a note is a sentence or two",
			         l->note_lines);
			return false;
		}
		if (l->vis > l->n) l->vis = l->n;
		l->h = top + l->vis * ZY_MENU_ROW + foot + pad;
	}
	l->x = (s->units_w - l->w) / 2;
	l->y = (s->units_h - l->h) / 2;
	if (l->y < TOP) l->y = TOP;
	l->rows_y = l->y + top;
	l->rule_y = l->rows_y + l->vis * ZY_MENU_ROW + (round_list(l) ? mark : 0);
	l->note_y = l->rule_y + rule_h + air;
	return true;
}

/* The row a slot of the list holds. Where the list goes round its slots
 * have no end: after the last row's comes the seam's, then the first row's
 * again; -1 for the seam, and for a slot a list that fits does not have. */
static int row_of(const struct lay *l, int slot)
{
	const int len = l->n + 1;

	if (!round_list(l)) return slot >= 0 && slot < l->n ? slot : -1;
	slot = (slot % len + len) % len;
	return slot == l->n ? -1 : slot;
}

/* The slot of `row` nearest to the slot `near`: a step past the end is
 * two slots on, over the seam, and not the list's length back */
static int slot_near(const struct lay *l, int row, int near)
{
	const int len = l->n + 1;
	int best, k;

	if (!round_list(l)) return row;
	best = near - (near % len + len) % len + row;
	for (k = -1; k <= 1; k += 2)
		if (abs(best + k * len - near) < abs(best - near)) best += k * len;
	return best;
}

/* A box given in units, its edges on whole pixels */
static void box(zy_app *app, int x, int y, int w, int h, int radius, zy_color c)
{
	const float x0 = (float)zy_px(app, x), y0 = (float)zy_px(app, y);

	zy__round(app, x0, y0, (float)zy_px(app, x + w) - x0, (float)zy_px(app, y + h) - y0,
	          zy__pxf(app, (float)radius), 0, c);
}

static int text_w(zy_app *app, zy_text_role role, const char *s)
{
	int w = 0;

	zy_text_size(app, role, s, &w, NULL);
	return w;
}

/* One row's words, their capitals' middle in the middle of the row whose
 * top is `y`: the label from the left, the value at the right end. `on`:
 * the cursor is on it. */
static void row_words(zy_app *app, const struct lay *l, const struct row *r, int y, bool on)
{
	const zy_theme *t = &app->look.theme;
	const int pad = ZY_MENU_PAD, x = l->x + pad, mid = y + ZY_MENU_ROW / 2;
	const zy_color ink = on ? t->on_accent : r->loses ? t->warning : t->text_soft;
	zy_text_role role = ZY_TEXT_MENU;
	int room = l->w - 2 * pad, size = ZY_TYPE_MENU;

	if (r->value && *r->value) {
		const int vw = text_w(app, ZY_TEXT_MENU, r->value);

		zy_text(app, ZY_TEXT_MENU, l->x + l->w - pad - vw, mid - ZY_TYPE_MENU * 2 / 5, on ? t->on_accent : t->text_dim,
		        r->value);
		/* A row's height of air between the two, as a menu's rows keep */
		room -= vw + ZY_MENU_ROW;
	}
	if (text_w(app, role, r->label) > room) {
		role = ZY_TEXT_META;
		size = ZY_TYPE_META;
	}
	zy_text_fit(app, role, x, mid - size * 2 / 5, room, ink, r->label, on ? ZY_FIT_SLIDE : ZY_FIT_ELLIPSIS);
}

struct state {
	int   cursor;     /* the row under the cursor */
	int   slot;       /* ...and its slot */
	int   first;      /* the first slot in sight */
	float plate;      /* where the fill is, in rows under the window's top */
	float give;       /* how far the rows still are from their places, in rows */
};

static void panel(zy_app *app, const zy_details_menu *m, const struct lay *l, const struct state *st)
{
	const zy_theme *t = &app->look.theme;
	const int pad = ZY_MENU_PAD, room = l->w - 2 * pad, cx = l->x + l->w / 2;
	const int rows_h = l->vis * ZY_MENU_ROW, give = (int)(st->give * (float)ZY_MENU_ROW);
	const char *head = m->heading ? m->heading : "";
	const float row_px = (float)(zy_px(app, l->rows_y + ZY_MENU_ROW) - zy_px(app, l->rows_y));
	const float py = (float)zy_px(app, l->rows_y) + st->plate * row_px, px = (float)zy_px(app, l->x + pad / 2);
	const struct zy_pose *p = &app->pose;
	int v, hw;

	box(app, l->x, l->y, l->w, l->h, ZY_RADIUS_PANEL, t->edge);
	box(app, l->x + ZY_FRAME, l->y + ZY_FRAME, l->w - 2 * ZY_FRAME, l->h - 2 * ZY_FRAME, ZY_RADIUS_PANEL - ZY_FRAME,
	    t->surface);

	/* The heading in the middle of its band, over its rule: a name, which
	 * slides where it is longer than the band */
	hw = text_w(app, ZY_TEXT_LABEL, head);
	if (hw <= room) zy_text(app, ZY_TEXT_LABEL, l->x + (l->w - hw) / 2, l->y + pad / 2, t->text_soft, head);
	else zy_text_fit(app, ZY_TEXT_LABEL, l->x + pad, l->y + pad / 2, room, t->text_soft, head, ZY_FIT_SLIDE);
	box(app, l->x + pad, l->y + l->head_h, room, ZY_RULE, 0, t->edge);

	/* The fill where its row rests. On a scroll it holds still at the
	 * window's edge, and the rows slide into it. */
	zy__round(app, px, (float)(int)(py + 0.5f), (float)zy_px(app, l->x + l->w - pad / 2) - px, row_px,
	          zy__pxf(app, ZY_RADIUS_ROW), 0, t->accent);
	if (round_list(l)) {
		/* Nothing of a row is drawn outside the window, while the rows
		 * give either */
		const SDL_Rect window = { (int)((float)zy_px(app, l->x + ZY_FRAME) * p->k + p->ox),
		                          (int)((float)zy_px(app, l->rows_y) * p->k + p->oy),
		                          (int)((float)zy_px(app, l->w - 2 * ZY_FRAME) * p->k),
		                          (int)((float)(zy_px(app, l->rows_y + rows_h) - zy_px(app, l->rows_y)) * p->k) };

		SDL_RenderSetClipRect(app->renderer, &window);
	}
	/* Two slots more at each end than the window has, for the rows that
	 * give */
	for (v = st->first - 2; v < st->first + l->vis + 2; v++) {
		const int r = row_of(l, v), y = l->rows_y + (v - st->first) * ZY_MENU_ROW + give;

		if (r >= 0) row_words(app, l, &l->row[r], y, r == st->cursor);
		else if (round_list(l)) box(app, l->x + pad, y + (ZY_MENU_ROW - ZY_RULE) / 2, room, ZY_RULE, 0, t->edge);
	}
	if (round_list(l)) {
		SDL_RenderSetClipRect(app->renderer, NULL);
		/* A list that goes round carries on both ways, always */
		zy__more(app, cx, l->rows_y - ZY_RELATED - ZY_MORE_H, true);
		zy__more(app, cx, l->rows_y + rows_h + ZY_RELATED, false);
	}
	if (l->note) {
		box(app, l->x + pad, l->rule_y + pad / 2, room, ZY_RULE, 0, t->edge);
		zy_text_lines(app, ZY_TEXT_META, l->x + pad, l->note_y, room, l->note_lines, ZY_TEXT_CENTER, t->text_dim, l->note);
	}
}

/* The picture the renderer holds, as a texture; NULL where it cannot be read */
static SDL_Texture *picture(zy_app *app)
{
	SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, app->screen.w, app->screen.h, 32, SDL_PIXELFORMAT_ARGB8888);
	SDL_Texture *t = NULL;

	if (s && SDL_RenderReadPixels(app->renderer, NULL, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch) == 0)
		t = SDL_CreateTextureFromSurface(app->renderer, s);
	if (t) SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
	if (s) SDL_FreeSurface(s);
	return t;
}

/* The app's frame again, as it was when it opened the menu */
static void under(zy_app *app, SDL_Texture *frame)
{
	const zy_color g = app->look.theme.ground;

	if (frame) {
		SDL_RenderCopy(app->renderer, frame, NULL, NULL);
	} else {
		SDL_SetRenderDrawColor(app->renderer, g.r, g.g, g.b, 255);
		SDL_RenderClear(app->renderer);
	}
}

const char *zy_details_word(zy_app *app)
{
	return app ? zy__word(app, ZY_WORD_DETAILS) : "Details";
}

int zy_details(zy_app *app, const zy_details_menu *menu)
{
	const bool clipped = app && app->renderer && SDL_RenderIsClipEnabled(app->renderer);
	zy_event_type kept[ZY_LIFE];
	int nkept = 0, taken = NONE, i;
	Uint32 t0, moved_t0, leave_t0 = 0, glide_ms = ZY_MS_QUICK;
	float plate_from = 0, give_from = 0;
	bool cut = false, done = false, leaves = false;
	struct state st = { 0, 0, 0, 0, 0 };
	struct zy_modal modal;
	SDL_Texture *frame;
	zy_scroll list;
	SDL_Rect clip;
	Uint8 r, g, b, a;
	struct lay l;

	/* Not opened is not chosen */
	if (!zy__can_draw(app, "zy_details") || !menu) return ZY_DETAILS_CUT;
	if (menu->n < 0 || menu->n > ZY_DETAILS_ROWS || (menu->n && !menu->rows)) {
		zy__fail("zy_details: %d rows of the app's own, and a Details menu has %d at the most", menu->n, ZY_DETAILS_ROWS);
		return ZY_DETAILS_CUT;
	}
	for (i = 0; i < menu->n; i++)
		if (!menu->rows[i] || !*menu->rows[i]) {
			zy__fail("zy_details: its row %d has no words", i);
			return ZY_DETAILS_CUT;
		}
	if (!layout(app, menu, &l)) return ZY_DETAILS_CUT;
	if (!l.n) {
		/* Nothing more for this item: the press does nothing here. A note
		 * alone is no menu either: what an app only has to say is a notice
		 * (zy_ask). */
		zy_sound(app, ZY_SOUND_DENY);
		return ZY_DETAILS_CLOSED;
	}
	memset(&list, 0, sizeof list);
	list.count = l.n;
	list.rows = l.vis;
	zy__modal_open(app, &modal);
	zy_sound(app, ZY_SOUND_ACCEPT);
	/* What the app set for its own drawing is put back as it was */
	SDL_GetRenderDrawColor(app->renderer, &r, &g, &b, &a);
	SDL_RenderGetClipRect(app->renderer, &clip);
	SDL_RenderSetClipRect(app->renderer, NULL);
	frame = picture(app);
	t0 = moved_t0 = zy__ms(app);

	while (!done && !cut) {
		const Uint32 now = zy__ms(app);
		float open, close = 0, sx, sy, on_its_way;
		struct zy_pose was;
		bool moved = false;
		zy_event ev;

		while (!cut && zy_poll(app, &ev)) {
			if (zy__modal_cut(app, ev.type)) {
				/* The app's to answer, and at once: the menu is over */
				if (nkept < ZY_LIFE) kept[nkept++] = ev.type;
				cut = true;
			} else if (ev.type == ZY_EV_RESUME || ev.type == ZY_EV_CARD) {
				/* Not the menu's: the app's, after it */
				if (nkept < ZY_LIFE) kept[nkept++] = ev.type;
			} else if (taken != NONE) {
				/* A press while it leaves: no motion makes anyone wait */
				if (ev.type == ZY_EV_DOWN) done = true;
			} else if (zy_scroll_press(app, &list, &ev)) {
				moved = true;
			} else if (ev.type != ZY_EV_DOWN) {
				continue;
			} else if (ev.button == ZY_A) {
				taken = l.row[list.cursor].result;
				zy_sound(app, ZY_SOUND_ACCEPT);
			} else if (ev.button == ZY_B || ev.button == ZY_X) {
				taken = ZY_DETAILS_CLOSED;
				zy_sound(app, ZY_SOUND_BACK);
			} else if (ev.button == ZY_UP || ev.button == ZY_DOWN) {
				/* One row has nowhere to go */
				zy_sound(app, ZY_SOUND_EDGE);
			}
			if (taken != NONE && !leaves) {
				leaves = true;
				leave_t0 = now;
			}
		}
		if (cut || done) break;
		if (taken == NONE && zy_scroll_hold(app, &list)) moved = true;
		/* Where the fill and the rows are now, each on its way to its
		 * place */
		on_its_way = 1 - zy_ease(ZY_MS_QUICK_CURVE, (float)(now - moved_t0) / (float)glide_ms);
		st.plate = (float)(st.slot - st.first) + (plate_from - (float)(st.slot - st.first)) * on_its_way;
		st.give = give_from * on_its_way;
		if (moved) {
			const int was_first = st.first;

			/* The cursor's slot, and the window only as far as it must go
			 * for the cursor to be in it. The fill goes on from where it
			 * is, also from between two rows, and so do the rows: they
			 * start where they were and give a row, for a step and not
			 * for a jump (a window's worth by a shoulder). Both are in
			 * place sooner while a held direction goes faster. */
			st.cursor = list.cursor;
			st.slot = slot_near(&l, st.cursor, st.slot);
			if (st.slot < st.first) st.first = st.slot;
			if (st.slot > st.first + l.vis - 1) st.first = st.slot - l.vis + 1;
			glide_ms = zy__scroll_glide(app, &list, ZY_MS_QUICK);
			plate_from = st.plate;
			give_from = abs(st.first - was_first) <= 2 ? st.give + (float)(st.first - was_first) : 0;
			st.give = give_from;
			moved_t0 = now;
			zy_sound(app, ZY_SOUND_MOVE);
		}

		open = zy_ease(ZY_MS_MOVE_CURVE, (float)(now - t0) / ZY_MS_MOVE);
		if (leaves) {
			const Uint32 since = now - leave_t0;

			if (since >= ZY_MS_EXIT) break;
			close = zy_ease(ZY_MS_EXIT_CURVE, (float)since / ZY_MS_EXIT);
		}

		under(app, frame);
		was = zy__pose_push(app, 0, 0, 1, open * (1 - close));
		zy__round(app, 0, 0, (float)app->screen.w, (float)app->screen.h, 0, 0, app->look.theme.scrim);
		zy__pose_pop(app, was);
		sx = (float)zy_px(app, l.x + l.w / 2);
		sy = (float)zy_px(app, l.y + l.h / 2);
		was = zy__pose_push(app, sx, sy, OPEN_FROM + (1 - OPEN_FROM) * open * (1 - close), open * (1 - close));
		panel(app, menu, &l, &st);
		zy__pose_pop(app, was);
		zy_present(app);
	}

	/* The renderer holds the app's frame again, for the zy_present that
	 * follows the menu in the app's own loop */
	under(app, frame);
	if (frame) SDL_DestroyTexture(frame);
	SDL_SetRenderDrawColor(app->renderer, r, g, b, a);
	if (clipped) SDL_RenderSetClipRect(app->renderer, &clip);
	/* The presses made in it go with it, and what the system said
	 * meanwhile is the app's next events, in the order it said them */
	zy__modal_close(app, &modal);
	for (i = nkept - 1; i >= 0; i--) zy__life_unpoll(app, kept[i]);
	/* A row taken stands, whatever cut its leaving short */
	return taken != NONE ? taken : cut ? ZY_DETAILS_CUT : ZY_DETAILS_CLOSED;
}
