/* SPDX-License-Identifier: MIT */
/* pages.c: every screen of Files, drawn.
 *
 * A page on the ground, built as the launcher's List view and the store
 * are: the status corner, the path as the heading, rows at the left 56
 * tall from y 200 with the plate under the cursor, and the item under the
 * cursor large at the right. All of it in the canvas's units, 768 high on
 * every handheld: on a wider canvas the box grows a little and the list
 * takes the rest; on a square one there is no room for a box beside the
 * list, so the list takes the width and A's word joins the keys at the
 * foot. Colors are the theme's roles, sizes are the system's type roles,
 * and no text is smaller than the smallest of them. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE   /* strcasestr() */
#endif
#include "files.h"

#include <SDL.h>

#include <stdio.h>
#include <string.h>
#include <strings.h>

#define LIST_X    40
#define LIST_Y    200
#define ROW_H     56
#define HEAD_Y    132     /* the heading's line, 40 tall */
#define HEAD_H    40
#define PANEL_ROW ZY_MENU_ROW
/* A job's panel waits this long before it shows: one that is over at once
 * (a move in one card is a rename) only says what it did */
#define JOB_QUIET_MS 250

/* ---- Small things ---- */

static const zy_theme *theme(files *f)
{
	return zy_theme_of(f->app);
}

static int wide(files *f)
{
	return zy_screen_of(f->app)->units_w;
}

/* A canvas with no room for the box beside the list: a square panel */
static bool narrow(files *f)
{
	return wide(f) < 900;
}

static int px_of(zy_text_role role)
{
	static const int PX[ZY_TEXT_ROLES] = {
		[ZY_TEXT_TITLE] = ZY_TYPE_TITLE,     [ZY_TEXT_LABEL] = ZY_TYPE_LABEL,   [ZY_TEXT_MENU] = ZY_TYPE_MENU,
		[ZY_TEXT_META] = ZY_TYPE_META,       [ZY_TEXT_SUPPORT] = ZY_TYPE_SUPPORT, [ZY_TEXT_CHROME] = ZY_TYPE_CHROME,
		[ZY_TEXT_GAME_TITLE] = ZY_TYPE_GAME_TITLE,
	};

	return PX[role];
}

static int text_w(files *f, zy_text_role role, const char *s)
{
	int w = 0;

	zy_text_size(f->app, role, s, &w, NULL);
	return w;
}

/* One line with its capitals' middle at `mid` */
static int line(files *f, zy_text_role role, int x, int mid, zy_color c, const char *s)
{
	return zy_text(f->app, role, x, mid - px_of(role) * 2 / 5, c, s);
}

static int line_fit(files *f, zy_text_role role, int x, int mid, int w, zy_color c, const char *s, int mode)
{
	return zy_text_fit(f->app, role, x, mid - px_of(role) * 2 / 5, w, c, s, mode);
}

static void line_right(files *f, zy_text_role role, int right, int mid, zy_color c, const char *s)
{
	line(f, role, right - text_w(f, role, s), mid, c, s);
}

/* In the middle of a place `w` wide, cut where it is wider */
static void line_mid(files *f, zy_text_role role, int x, int mid, int w, zy_color c, const char *s)
{
	const int tw = text_w(f, role, s);

	if (tw >= w) line_fit(f, role, x, mid, w, c, s, ZY_FIT_ELLIPSIS);
	else line(f, role, x + (w - tw) / 2, mid, c, s);
}

static void fill(files *f, int x, int y, int w, int h, zy_color c)
{
	zy_fill_round(f->app, x, y, w, h, 0, c);
}

static void clip(files *f, int x, int y, int w, int h)
{
	SDL_Rect r = { zy_px(f->app, x), zy_px(f->app, y), zy_px(f->app, x + w) - zy_px(f->app, x),
		       zy_px(f->app, y + h) - zy_px(f->app, y) };

	SDL_RenderSetClipRect(zy_renderer(f->app), &r);
}

static void unclip(files *f)
{
	SDL_RenderSetClipRect(zy_renderer(f->app), NULL);
}

/* A name in the strong face (the game title's role), wrapped to `most`
 * lines the role's line apart, the last one cut with its sign where more is
 * left: how many lines it takes, and the lines drawn with the first one's
 * capitals as a row of 44 has them from y */
static int name_count(files *f, const char *s, int w, int most)
{
	const int lines = zy_text_line_count(f->app, ZY_TEXT_GAME_TITLE, w, s);

	return lines < 1 ? 1 : lines > most ? most : lines;
}

static int name_lines(files *f, const char *s, int x, int y, int w, int most, zy_color c)
{
	return zy_text_lines(f->app, ZY_TEXT_GAME_TITLE, x, y + 6, w, most, ZY_TEXT_LEFT, c, s) / ZY_LINE_GAME_TITLE;
}

/* The height those lines take: the first as a row of 44, each next one the
 * role's line under it */
static int name_height(int lines)
{
	return 44 + (lines - 1) * ZY_LINE_GAME_TITLE;
}

/* ---- The heading and the count ---- */

/* Words in a row at the heading's place: a path, a slash between its
 * folders (`slash`), the last one in the text's own color */
static void heading_words(files *f, const char *const *word, int n, bool slash, int count_w)
{
	const zy_theme *t = theme(f);
	/* What the count at the right leaves, and a section's gap */
	const int room = wide(f) - 2 * ZY_MARGIN - (count_w ? count_w + ZY_SPACE_4 : 0), mid = HEAD_Y + HEAD_H / 2, gap = 12;
	int total = 0, x = ZY_MARGIN;

	for (int i = 0; i < n; i++)
		total += text_w(f, ZY_TEXT_SUPPORT, word[i]) + (!i ? 0 : slash ? 2 * gap + text_w(f, ZY_TEXT_SUPPORT, "/") : gap);
	/* A path longer than its place shows its end, where the player is,
	 * and fades out at its start */
	if (total > room) {
		x = ZY_MARGIN + room - total;
		clip(f, ZY_MARGIN, HEAD_Y, room, HEAD_H);
	}
	for (int i = 0; i < n; i++) {
		if (i) x += gap;
		if (i && slash) x += line(f, ZY_TEXT_SUPPORT, x, mid, t->text_dim, "/") + gap;
		x += line(f, ZY_TEXT_SUPPORT, x, mid, i == n - 1 ? t->text : t->text_soft, word[i]);
	}
	if (total > room) {
		unclip(f);
		art_fade(f, ZY_MARGIN, HEAD_Y, 48, HEAD_H, t->ground, true);
	}
}

static void heading_place(files *f, const place *p, int count_w)
{
	const char *word[DEPTH + 2];
	int n = 0;

	word[n++] = W(f, cards_name(p->card));
	for (int i = 0; i < p->n; i++) word[n++] = p->part[i];
	heading_words(f, word, n, true, count_w);
}

/* The count at the heading's right; how wide it is */
static int count_words(files *f, const char *s, zy_color c)
{
	line_right(f, ZY_TEXT_SUPPORT, wide(f) - ZY_MARGIN, HEAD_Y + HEAD_H / 2, c, s);
	return text_w(f, ZY_TEXT_SUPPORT, s);
}

/* ---- The list's rows ---- */

/* Whether an entry is one of the carried ones, in the folder they are
 * carried from */
static bool is_carried(files *f, const entry *e)
{
	if (!f->carrying || f->carry.from.card != f->at.card || f->carry.from.n != f->at.n || f->carry.from.zip != f->at.zip)
		return false;
	for (int i = 0; i < f->at.n; i++)
		if (strcmp(f->carry.from.part[i], f->at.part[i])) return false;
	for (int i = 0; i < f->carry.n; i++)
		if (!strcmp(f->carry.e[i].name, e->name)) return true;
	return false;
}

static void rows_draw(files *f, int x, int w, int rows, bool quiet)
{
	const zy_theme *t = theme(f);
	const entries *l = &f->list;
	const int cur = f->scroll.cursor, top = f->scroll.top, row = cur - top;
	const Uint32 now = zy_time(f->app);
	float plate = (float)(LIST_Y + row * ROW_H);
	int shift = 0, first;

	/* The plate glides from the row it was on */
	if (f->plate_ms && f->plate_row != row) {
		f->plate_from = (float)(LIST_Y + f->plate_row * ROW_H);
		f->plate_ms = now;
	}
	if (!f->plate_ms) f->plate_ms = now - ZY_MS_MOVE;
	f->plate_row = row;
	if (now - f->plate_ms < ZY_MS_MOVE)
		plate = f->plate_from + (plate - f->plate_from) * zy_ease(ZY_MS_MOVE_CURVE, (float)(now - f->plate_ms) / ZY_MS_MOVE);
	else
		f->plate_from = plate;
	/* The plate under the cursor, lifted off the ground as the system
	 * lifts what its cursor is on */
	zy_lift(f->app, x, (int)(plate + 0.5f), w, ROW_H, ZY_RADIUS_ROW, ZY_LIFT_FOCUS);
	zy_fill_round(f->app, x, (int)(plate + 0.5f), w, ROW_H, ZY_RADIUS_ROW, t->dark ? t->raised : t->surface);

	/* The window glides with the plate when the list scrolls: the rows
	 * come from where they were, inside the list's own place */
	if (f->win_top >= 0 && f->win_top != top && top - f->win_top <= ROWS && f->win_top - top <= ROWS) {
		f->win_from = (float)((top - f->win_top) * ROW_H) + (now - f->win_ms < ZY_MS_MOVE ? f->win_from *
		              (1 - zy_ease(ZY_MS_MOVE_CURVE, (float)(now - f->win_ms) / ZY_MS_MOVE)) : 0);
		f->win_ms = now;
	}
	f->win_top = top;
	if (f->win_ms && now - f->win_ms < ZY_MS_MOVE)
		shift = (int)(f->win_from * (1 - zy_ease(ZY_MS_MOVE_CURVE, (float)(now - f->win_ms) / ZY_MS_MOVE)));
	clip(f, x, LIST_Y, w, rows * ROW_H);
	first = top - (shift < 0 ? (-shift + ROW_H - 1) / ROW_H : 0);
	for (int i = first < 0 ? 0 : first; i < l->n && i < top + rows + (shift > 0 ? (shift + ROW_H - 1) / ROW_H : 0); i++) {
		const entry *e = &l->e[i];
		const int y = LIST_Y + (i - top) * ROW_H + shift, mid = y + ROW_H / 2;
		const bool on = i == cur, mark = e->sel || e->kept;
		const zy_color ink = on ? t->text : f->carrying && !e->folder ? t->text_dim : t->text_soft;
		int room = w - 80 - 20 - (mark ? 46 : 0);

		art_icon(f, e, x + 16, y + 4, 48);
		/* A search's result with no box beside the list to say where it
		 * is: the folder it is in, at its row's end */
		if (e->where && narrow(f)) {
			const char *last = strrchr(e->where, '/');
			const char *in = !*e->where ? W(f, cards_name(f->query_from.card)) : last ? last + 1 : e->where;
			int lw = text_w(f, ZY_TEXT_SUPPORT, in);

			if (lw > w * 3 / 10) lw = w * 3 / 10;
			/* Under the cursor it slides with the name, each its own length */
			line_fit(f, ZY_TEXT_SUPPORT, x + w - 20 - lw, mid, lw, t->text_dim, in, on && !quiet ? ZY_FIT_SLIDE : ZY_FIT_ELLIPSIS);
			room -= lw + 16;
		}
		/* The name under the cursor slides where it is too long; while a
		 * panel is over the list it stands still, cut */
		line_fit(f, ZY_TEXT_META, x + 80, mid, room, ink, e->name, on && !quiet ? ZY_FIT_SLIDE : ZY_FIT_ELLIPSIS);
		if (e->sel) art_tick(f, x + w - 20 - 15, mid);
		else if (e->kept) art_lock(f, x + w - 20 - 13, mid, t->text_dim);
		/* What is carried is still here until it is put down: paler */
		if (is_carried(f, e)) {
			zy_color veil = on ? (t->dark ? t->raised : t->surface) : t->ground;

			veil.a = 153;
			zy_fill_round(f->app, x + 8, y + 2, w - 16, ROW_H - 4, 0, veil);
		}
	}
	unclip(f);
	if (top > 0) art_more(f, x + w / 2, LIST_Y - 16, false);
	if (top + rows < l->n) art_more(f, x + w / 2, LIST_Y + rows * ROW_H + 6, true);
}

/* ---- The box: the item under the cursor ---- */

/* The two lines of facts under a name */
static void facts(files *f, const entry *e, char *one, size_t room1, char *two, size_t room2)
{
	const glance *g = &f->glance;
	char label[96], size[32], date[48], n[64];

	kind_label(f, e->name, e->folder, e->kept, label, sizeof label);
	zy_size_text(f->app, (unsigned long long)(e->bytes), size, sizeof size);
	date_words(f, e->when, date, sizeof date);
	snprintf(one, room1, "%s", label);
	if (e->folder) {
		if (g->inside >= 0) {
			items_words(f, g->inside, n, sizeof n);
			say(two, room2, W(f, "fact.two"), n, date, NULL);
		} else {
			snprintf(two, room2, "%s", date);
		}
		return;
	}
	say(two, room2, W(f, "fact.two"), size, date, NULL);
	if (f->view == V_LIST && files_bios(f, &f->at, e, n, sizeof n)) {
		/* In Bios: which system the file is for, where the system knows it */
		say(one, room1, W(f, "fact.bios"), n, NULL, NULL);
	} else if (e->what.k == K_PIC && g->pw > 0) {
		snprintf(n, sizeof n, "%d x %d", g->pw, g->ph);
		say(one, room1, W(f, "fact.two"), label, n, NULL);
	} else if (e->what.k == K_ZIP && g->inside >= 0) {
		items_words(f, g->inside, n, sizeof n);
		say(one, room1, W(f, "fact.inside"), label, n, NULL);
	} else if (e->what.k == K_TEXT && g->lines >= 0) {
		snprintf(n, sizeof n, "%d", g->lines);
		say(one, room1, W(f, g->lines == 1 ? "fact.line" : "fact.lines"), label, n, NULL);
	}
}

static void box_art(files *f, const entry *e, int x, int y, int w, int h)
{
	const zy_theme *t = theme(f);
	const glance *g = &f->glance;
	int iw, ih;

	if (e->what.k == K_PIC && !e->folder && g->image && zy_image_size(g->image, &iw, &ih) && iw > 0 && ih > 0) {
		/* The picture whole, at its own shape, in the middle */
		int pw = h * iw / ih, ph = h;

		if (pw > w) {
			pw = w;
			ph = w * ih / iw;
		}
		zy_lift(f->app, x + (w - pw) / 2, y + (h - ph) / 2, pw, ph, ZY_RADIUS_CHIP, ZY_LIFT_FOCUS_SMALL);
		zy_image_draw_round(g->image, x + (w - pw) / 2, y + (h - ph) / 2, pw, ph, ZY_RADIUS_CHIP, ZY_IMAGE_SMOOTH);
		return;
	}
	zy_lift(f->app, x, y, w, h, ZY_RADIUS_CARD, ZY_LIFT_FOCUS);
	zy_fill_round(f->app, x, y, w, h, ZY_RADIUS_CARD, t->surface);
	if (e->what.k == K_TEXT && !e->folder && g->read && g->text[0][0]) {
		/* A sheet with its first lines, fading out at its foot */
		for (int i = 0; i < 7 && 20 + (i + 1) * ZY_LINE_CHROME <= h; i++)
			line_fit(f, ZY_TEXT_CHROME, x + 28, y + 20 + i * ZY_LINE_CHROME + ZY_LINE_CHROME / 2, w - 56, t->text_soft,
			         g->text[i], ZY_FIT_ELLIPSIS);
		art_fade_down(f, x + 4, y + h * 6 / 10, w - 8, h - h * 6 / 10 - 8, t->surface, 0, 255);
		return;
	}
	art_icon(f, e, x + (w - 144) / 2, y + (h - 144) / 2, 144);
}

static void box_draw(files *f, const entry *e, int x, int w, const char *extra, const char *a, bool quiet)
{
	const zy_theme *t = theme(f);
	const int foot = LIST_Y + 448 - 40, lines = name_count(f, e->name, w, 2);
	/* The picture gives up height first: what the name, the two lines of
	 * facts and A's word leave it, 248 at the most on a wide canvas */
	const int left = 448 - 16 - name_height(lines) - 2 * ZY_LINE_SUPPORT - 16 - 40, most = wide(f) >= 1300 ? 248 : 216;
	const int h = left < most ? left : most;
	char one[200], two[120];
	int y;

	box_art(f, e, x, LIST_Y, w, h);
	y = LIST_Y + h + 16;
	y += name_height(name_lines(f, e->name, x, y, w, 2, t->text));
	facts(f, e, one, sizeof one, two, sizeof two);
	/* What it is, or where a search's result is, and its size and date:
	 * each whole, sliding where it is long, as the name in its row does.
	 * They are the lines of what the cursor is on. */
	line_fit(f, ZY_TEXT_SUPPORT, x, y + ZY_LINE_SUPPORT / 2, w, t->text_dim, extra ? extra : one, quiet ? ZY_FIT_ELLIPSIS : ZY_FIT_SLIDE);
	y += ZY_LINE_SUPPORT;
	line_fit(f, ZY_TEXT_SUPPORT, x, y + ZY_LINE_SUPPORT / 2, w, t->text_soft, two, quiet ? ZY_FIT_ELLIPSIS : ZY_FIT_SLIDE);
	/* A's word, as the launcher's list has it under its picture */
	zy_glyph_on_accent(f->app, ZY_A, x, foot, 40);
	line(f, ZY_TEXT_SUPPORT, x + 40 + 12, foot + 20, t->text_soft, a);
}

/* ---- The tray: what is carried, and where it would go ---- */

#define ACT_GAP 14

static int act_glyph(int h)
{
	return h >= 72 ? 40 : 32;
}

/* What the tray's button takes across for START's glyph, which is a pill
 * with its word on some handhelds, and the longer of its two words */
static int act_need(files *f, int h, zy_text_role role)
{
	const int move = text_w(f, role, W(f, "tray.move")), copy = text_w(f, role, W(f, "tray.copy"));
	int gw = 0;

	zy_glyph_size(f->app, ZY_START, act_glyph(h), &gw, NULL);
	return 16 + gw + ACT_GAP + (move > copy ? move : copy) + 16;
}

static void act_button(files *f, int x, int y, int w, int h, zy_text_role role, bool dead)
{
	const zy_theme *t = theme(f);
	const zy_color ink = dead ? t->text_dim : t->on_accent;
	const char *word = W(f, f->carry_move ? "tray.move" : "tray.copy");
	const int glyph = act_glyph(h);
	int gw = 0, gx;

	/* Both words a step smaller where one is long for the button */
	if (act_need(f, h, role) > w) role = role == ZY_TEXT_MENU ? ZY_TEXT_META : ZY_TEXT_SUPPORT;
	zy_glyph_size(f->app, ZY_START, glyph, &gw, NULL);
	gx = x + (w - gw - ACT_GAP - text_w(f, role, word)) / 2;
	zy_fill_round(f->app, x, y, w, h, ZY_RADIUS_ROW, dead ? t->raised : t->accent);
	if (gx < x + 8) gx = x + 8;
	if (dead) {
		/* The key as it is drawn anywhere, paler as its word is */
		zy_color veil = t->raised;

		veil.a = 128;
		zy_glyph(f->app, ZY_START, gx, y + (h - glyph) / 2, glyph, false);
		zy_fill_round(f->app, gx, y + (h - glyph) / 2, gw, glyph, glyph / 2, veil);
	} else {
		zy_glyph_on_accent(f->app, ZY_START, gx, y + (h - glyph) / 2, glyph);
	}
	line_fit(f, role, gx + gw + ACT_GAP, y + h / 2, x + w - 4 - (gx + gw + ACT_GAP), ink, word, ZY_FIT_ELLIPSIS);
}

static void carried_words(files *f, char *cap, size_t room1, char *from, size_t room2)
{
	char size[32];

	snprintf(cap, room1, "%s", W(f, f->carry_move ? "tray.moving" : "tray.copying"));
	zy_size_text(f->app, (unsigned long long)(f->carry.bytes), size, sizeof size);
	say(from, room2, W(f, "tray.from"), size, place_name(f, &f->carry.from), NULL);
}

static void tray_draw(files *f, int x, int w)
{
	const zy_theme *t = theme(f);
	const picked *c = &f->carry;
	const bool dead = f->carry_why[0] != '\0';
	const int in = x + 32, room = w - 64, foot = LIST_Y + 448 - 22;
	const bool two = dead && text_w(f, ZY_TEXT_SUPPORT, f->carry_why) > room;
	const int why_h = two ? 72 : 36, act_y = foot - why_h - 8 - 72, most = two ? 2 : 3;
	char cap[64], from[200], words[96], n[16];
	int y = LIST_Y + 26, from_h;

	art_box(f, x, LIST_Y, w, 448, ZY_RADIUS_CARD, t->surface, t->edge, ZY_FRAME);
	line(f, ZY_TEXT_SUPPORT, in, y + ZY_LINE_SUPPORT / 2, t->text_dim, W(f, f->carry_move ? "tray.moving" : "tray.copying"));
	y += ZY_LINE_SUPPORT;
	carried_words(f, cap, sizeof cap, from, sizeof from);
	/* How much it is and where from: whole, on two lines where the place's
	 * name is long, standing on the button */
	from_h = zy_text_box(f->app, ZY_TEXT_SUPPORT, in, 0, room, ZY_TEXT_MEASURE, t->text_dim, from);
	if (c->n == 1) {
		name_lines(f, c->e[0].name, in, y + 4, room, (act_y - 10 - from_h - y - 4) / 44 < 3 ? 2 : 3, t->text);
	} else {
		const int show = c->n <= most ? c->n : most - 1;

		snprintf(n, sizeof n, "%d", c->n);
		say(words, sizeof words, W(f, "n.items"), n, NULL, NULL);
		line(f, ZY_TEXT_MENU, in, y + ZY_LINE_MENU / 2, t->text, words);
		y += ZY_LINE_MENU;
		for (int i = 0; i < show; i++, y += 44) {
			art_icon(f, &c->e[i], in - 6, y + 2, 40);
			line_fit(f, ZY_TEXT_SUPPORT, in + 44, y + 22, room - 44, t->text_soft, c->e[i].name, ZY_FIT_ELLIPSIS);
		}
		if (c->n > most) {
			snprintf(n, sizeof n, "%d", c->n - most + 1);
			say(words, sizeof words, W(f, "tray.more"), n, NULL, NULL);
			line(f, ZY_TEXT_SUPPORT, in, y + 22, t->text_soft, words);
		}
	}
	zy_text_box(f->app, ZY_TEXT_SUPPORT, in, act_y - 10 - from_h, room, ZY_TEXT_LEFT, t->text_dim, from);
	act_button(f, in, act_y, room, 72, ZY_TEXT_MENU, dead);
	/* Why it cannot go here, in the place a press would act */
	if (two) zy_text_box(f->app, ZY_TEXT_SUPPORT, in, foot - why_h, room, ZY_TEXT_CENTER, f->carry_warn ? t->warning : t->text_dim, f->carry_why);
	else if (dead) line_mid(f, ZY_TEXT_SUPPORT, in, foot - why_h / 2, room, f->carry_warn ? t->warning : t->text_dim, f->carry_why);
}

/* On a square canvas the tray is a bar under the rows */
static void tray_bar(files *f, int y)
{
	const zy_theme *t = theme(f);
	/* The button is wider only where its words need it, a step smaller */
	const int need = act_need(f, 64, ZY_TEXT_SUPPORT);
	const int x = LIST_X, w = wide(f) - 2 * LIST_X, bw = need > 264 ? need : 264;
	const bool dead = f->carry_why[0] != '\0';
	/* Tall enough for why it cannot go here, where that takes three lines */
	const int said = dead ? zy_text_box(f->app, ZY_TEXT_SUPPORT, x + 24, y, w - bw - 64, ZY_TEXT_MEASURE, t->text, f->carry_why) : 0;
	const int h = said + 24 > 96 ? said + 24 : 96;
	char cap[64], from[200], words[NAME_ROOM + 80], n[16];

	art_box(f, x, y, w, h, ZY_RADIUS_CARD, t->surface, t->edge, ZY_FRAME);
	carried_words(f, cap, sizeof cap, from, sizeof from);
	if (f->carry.n == 1) {
		say(words, sizeof words, W(f, f->carry_move ? "tray.moving.one" : "tray.copying.one"), f->carry.e[0].name, NULL, NULL);
	} else {
		snprintf(n, sizeof n, "%d", f->carry.n);
		say(words, sizeof words, W(f, f->carry_move ? "tray.moving.many" : "tray.copying.many"), n, NULL, NULL);
	}
	if (dead) {
		/* Why it cannot go here takes the bar's words, on two lines
		 * where it is long: the button beside it is the one it is about */
		zy_text_box(f->app, ZY_TEXT_SUPPORT, x + 24, y + (h - said) / 2, w - bw - 64, ZY_TEXT_LEFT,
		            f->carry_warn ? t->warning : t->text_soft, f->carry_why);
	} else {
		line_fit(f, ZY_TEXT_SUPPORT, x + 24, y + 30, w - bw - 64, t->text, words, ZY_FIT_ELLIPSIS);
		line_fit(f, ZY_TEXT_SUPPORT, x + 24, y + 66, w - bw - 64, t->text_dim, from, ZY_FIT_ELLIPSIS);
	}
	act_button(f, x + w - bw - 16, y + (h - 64) / 2, bw, 64, ZY_TEXT_META, dead);
}

/* ---- The list page ---- */

static int foot_draw(files *f, const zy_hint *hints, int n)
{
	size_t at = 0;

	f->foot[0] = '\0';
	for (int i = 0; i < n && at < sizeof f->foot; i++) {
		const int b = hints[i].button;
		const char *name = b == ZY_A ? "A" : b == ZY_B ? "B" : b == ZY_X ? "X" : b == ZY_Y ? "Y" : b == ZY_START ? "START" : b == ZY_R1 ? "R1" :
		                   b == ZY_GLYPH_LEFT_RIGHT ? "LEFT RIGHT" : b == ZY_GLYPH_UP_DOWN ? "UP DOWN" : "DPAD";

		at += (size_t)snprintf(f->foot + at, sizeof f->foot - at, "|%s=%s", name, hints[i].word);
	}
	return zy_legend(f->app, hints, n);
}

static void list_draw(files *f)
{
	const zy_theme *t = theme(f);
	const bool small = narrow(f), found = f->view == V_SEARCH, quiet = f->panel != P_NONE || f->job != NULL;
	const int W_ = wide(f), bw = small ? 0 : W_ >= 1300 ? 520 : 448, bx = W_ - ZY_MARGIN - bw;
	const int pw = small ? W_ - 2 * LIST_X : bx - 48 - LIST_X, n = f->list.n;
	const entry *e = n ? &f->list.e[f->scroll.cursor] : NULL;
	zy_hint hint[6];
	char words[PATH_ROOM + 64], a[16], b[16];
	int hints = 0, top, rows, count_w = 0;

	/* The keys first: what they leave is the list's */
	if (found) {
		if (small && e) hint[hints++] = (zy_hint){ ZY_A, W(f, "do.show") };
		hint[hints++] = (zy_hint){ ZY_B, W(f, "key.back") };
		if (e && !f->carrying) hint[hints++] = (zy_hint){ ZY_X, zy_details_word(f->app) };
	} else {
		/* What is carried is put down in a folder: A opens one, and no file */
		if (f->carrying && e && e->folder) hint[hints++] = (zy_hint){ ZY_A, W(f, "do.open") };
		else if (!f->carrying && small && e) hint[hints++] = (zy_hint){ ZY_A, a_word(f, e) };
		if (f->nsel) hint[hints++] = (zy_hint){ ZY_B, W(f, "key.clear") };
		else if (f->at.n) hint[hints++] = (zy_hint){ ZY_B, W(f, "key.back") };
		else if (files_cards(f) > 1) hint[hints++] = (zy_hint){ ZY_B, W(f, "key.cards") };
		else if (!f->carrying) hint[hints++] = (zy_hint){ ZY_B, W(f, "key.apps") };
		if (f->carrying) {
			hint[hints++] = (zy_hint){ ZY_Y, W(f, "cancel") };
		} else if (n) {
			hint[hints++] = (zy_hint){ ZY_Y, W(f, "key.select") };
			hint[hints++] = (zy_hint){ ZY_X, zy_details_word(f->app) };
		}
		/* With something carried START is the tray's button */
		if (!f->carrying) hint[hints++] = (zy_hint){ ZY_START, W(f, "key.options") };
	}
	top = foot_draw(f, hint, hints);
	rows = (top - ZY_FOOT_GAP - LIST_Y) / ROW_H;
	if (rows > ROWS) rows = ROWS;
	if (small && f->carrying) rows -= 2;
	if (rows < 1) rows = 1;
	if (f->scroll.rows != rows) {
		f->scroll.rows = rows;
		zy_scroll_hold(f->app, &f->scroll);
	}
	zy_statusbar(f->app);

	if (f->nsel) {
		snprintf(a, sizeof a, "%d", f->nsel);
		say(words, sizeof words, W(f, "count.selected"), a, NULL, NULL);
		count_w = count_words(f, words, t->accent_ink);
	} else if (n) {
		snprintf(a, sizeof a, "%d", f->scroll.cursor + 1);
		snprintf(b, sizeof b, "%d", n);
		say(words, sizeof words, W(f, "count.at"), a, b, NULL);
		count_w = count_words(f, words, t->text_dim);
	}
	if (found) {
		const char *word[1];
		char asked[240];

		/* What was asked and where, as one sentence of the language */
		say(asked, sizeof asked, W(f, "found.in"), f->query, place_name(f, &f->query_from), NULL);
		word[0] = asked;
		heading_words(f, word, 1, false, count_w);
		if (!n) {
			say(words, sizeof words, W(f, "found.none"), f->query, NULL, NULL);
			line_mid(f, ZY_TEXT_MENU, ZY_MARGIN, 380 + ZY_LINE_MENU / 2, W_ - 2 * ZY_MARGIN, t->text_soft, words);
			say(words, sizeof words, W(f, "found.looked"), place_name(f, &f->query_from), NULL, NULL);
			zy_text_box(f->app, ZY_TEXT_META, ZY_MARGIN, 380 + ZY_LINE_MENU + 12, W_ - 2 * ZY_MARGIN, ZY_TEXT_CENTER, t->text_dim, words);
			return;
		}
	} else {
		heading_place(f, &f->at, count_w);
	}

	/* Across the page, or beside the tray while something is carried; on
	 * two lines where one is too long for its place */
	if (!n) {
		const int ex = f->carrying && !small ? LIST_X : ZY_MARGIN, ew = f->carrying && !small ? pw : W_ - 2 * ZY_MARGIN;

		const int eh = zy_text_box(f->app, files_none_role(f, ew), ex, 380, ew, ZY_TEXT_CENTER, t->text_soft, files_none(f));

		/* An empty folder nothing can be put in says so at once */
		if (f->here_kept && !found)
			zy_text_box(f->app, ZY_TEXT_META, ex, 380 + eh + 12, ew, ZY_TEXT_CENTER, t->text_dim,
			            files_why_kept(f, &f->at, NULL));
	} else {
		rows_draw(f, LIST_X, pw, rows, quiet);
	}

	if (small) {
		if (f->carrying && !found) tray_bar(f, LIST_Y + rows * ROW_H + 16);
		return;
	}
	if (f->carrying && !found) {
		tray_draw(f, bx, bw);
	} else if (e && found) {
		char in[PATH_ROOM + 64];
		size_t len = (size_t)snprintf(in, sizeof in, "%s", W(f, cards_name(f->query_from.card)));

		/* Where it was found, from the card's top */
		if (e->where && *e->where) len += (size_t)snprintf(in + len, sizeof in - len, " / ");
		for (const char *c = e->where ? e->where : ""; *c && len + 4 < sizeof in; c++) {
			if (*c == '/') len += (size_t)snprintf(in + len, sizeof in - len, " / ");
			else in[len++] = *c;
		}
		in[len] = '\0';
		say(words, sizeof words, W(f, "found.where"), in, NULL, NULL);
		box_draw(f, e, bx, bw, words, W(f, "do.show"), quiet);
	} else if (e) {
		box_draw(f, e, bx, bw, NULL, a_word(f, e), quiet);
	}
}

/* ---- The cards page ---- */

static void places_draw(files *f)
{
	const zy_theme *t = theme(f);
	const int W_ = wide(f), n = files_cards(f);
	const bool stack = W_ < 976 + 2 * ZY_INSET;
	const int tw = stack ? W_ - 2 * ZY_MARGIN : 472, th = stack ? 184 : 280, x0 = stack ? ZY_MARGIN : (W_ - 976) / 2;
	/* The cards' names: both a step smaller where a language's is long
	 * for its tile */
	const int name_room = tw - 64 - (stack ? 64 + 24 : 0);
	zy_text_role name_role = ZY_TEXT_MENU;
	zy_hint hint[2];
	char words[200], room[32], all[32], count[32];
	int hints = 0;

	if (!f->carrying) hint[hints++] = (zy_hint){ ZY_B, W(f, "key.apps") };

	for (int i = 0; i < n; i++)
		if (text_w(f, ZY_TEXT_MENU, W(f, cards_name(i))) > name_room) name_role = ZY_TEXT_META;
	hint[hints++] = (zy_hint){ ZY_A, W(f, "do.open") };
	if (f->carrying) hint[hints++] = (zy_hint){ ZY_Y, W(f, "cancel") };
	foot_draw(f, hint, hints);
	zy_statusbar(f->app);
	line(f, ZY_TEXT_TITLE, x0 + (stack ? 0 : 16), 116 + ZY_LINE_TITLE / 2, t->text, W(f, "places.title"));
	line(f, ZY_TEXT_META, x0 + (stack ? 0 : 16), 192 + 22, t->text_dim, W(f, "places.sub"));
	for (int i = 0; i < n; i++) {
		const bool on = i == f->pc;
		const int x = stack ? x0 : x0 + i * 504, y = stack ? 248 + i * (th + 24) : 280;
		const zy_color back = on ? t->accent : t->surface, ink = on ? t->on_accent : t->text;
		const zy_color soft = on ? t->on_accent : t->text_soft;
		long long total = 0, left = 0;
		int tx = x + 32, ty = y + 32, used = 0;

		if (on) zy_fill_round(f->app, x, y, tw, th, ZY_RADIUS_CARD, t->accent);
		else art_box(f, x, y, tw, th, ZY_RADIUS_CARD, t->surface, t->edge, ZY_FRAME);
		art_card(f, i, x + 32, y + 32, 64, ink, back);
		if (stack) {
			/* The mark at the left, its words beside it */
			tx += 64 + 24;
			ty -= 8;
		} else {
			ty += 64 + 18;
		}
		line_fit(f, name_role, tx, ty + ZY_LINE_MENU / 2, x + tw - 32 - tx, ink, W(f, cards_name(i)), ZY_FIT_ELLIPSIS);
		if (cards_room(f->app, i, &total, &left) && total > 0) {
			const long long gb = 1000LL * 1000 * 1000;

			zy_size_text(f->app, (unsigned long long)(left), room, sizeof room);
			/* A card's size as its box says it: whole gigabytes */
			if (total >= gb && total < 1000 * gb) size_whole_gb(f, total, all, sizeof all);
			else zy_size_text(f->app, (unsigned long long)(total), all, sizeof all);
			say(words, sizeof words, W(f, "places.room"), room, all, NULL);
			/* A step smaller where the numbers are long: never cut */
			line_fit(f, text_w(f, ZY_TEXT_META, words) <= x + tw - 32 - tx ? ZY_TEXT_META : ZY_TEXT_SUPPORT, tx,
			         ty + ZY_LINE_MENU + 6 + 20, x + tw - 32 - tx, soft, words, ZY_FIT_ELLIPSIS);
			used = (int)((total - left) * (tw - 64) / total);
		}
		zy_fill_round(f->app, x + 32, y + th - 32 - ZY_BAR, tw - 64, ZY_BAR, ZY_BAR / 2, on ? art_mix(t->on_accent, t->accent, 22) : t->track);
		if (used > 0) zy_fill_round(f->app, x + 32, y + th - 32 - ZY_BAR, used < ZY_BAR ? ZY_BAR : used, ZY_BAR, ZY_BAR / 2, on ? t->on_accent : t->accent_ink);
	}
	if (f->carrying) {
		snprintf(count, sizeof count, "%d", f->carry.n);
		say(words, sizeof words, W(f, f->carry_move ? (f->carry.n == 1 ? "places.move.one" : "places.move.many") :
		    f->carry.n == 1 ? "places.copy.one" : "places.copy.many"), count, NULL, NULL);
		line_mid(f, ZY_TEXT_SUPPORT, ZY_MARGIN, (stack ? 646 : 636) + 18, W_ - 2 * ZY_MARGIN, t->accent_ink, words);
	}
}

/* ---- Details ---- */

static void wait_ring(files *f, int cx, int cy)
{
	const zy_theme *t = theme(f);
	const float at = (float)(zy_time(f->app) % 900) * 360.0f / 900.0f;

	zy_ring(f->app, cx, cy, 18, 6, 0, 360, t->track);
	zy_ring(f->app, cx, cy, 18, 6, at, at + 90, t->accent_ink);
}

static void info_draw(files *f)
{
	const zy_theme *t = theme(f);
	const details *d = &f->info;
	const entry *e = &d->e;
	const int W_ = wide(f), left = ZY_MARGIN, right = W_ - ZY_MARGIN;
	const bool zipped = d->at.zip >= 0;
	const bool can = e->folder || (!zipped && (e->what.k == K_PIC || e->what.k == K_TEXT || e->what.k == K_ZIP));
	struct { const char *key; char value[PATH_ROOM + 64]; bool ring; } row[8];
	zy_hint hint[3];
	char size[32], count[48], n[64];
	int rows = 0, hints = 0, kw;
	bool slid = false;

	hint[hints++] = (zy_hint){ ZY_B, W(f, "key.back") };
	if (can) hint[hints++] = (zy_hint){ ZY_A, a_word(f, e) };
	hint[hints++] = (zy_hint){ ZY_X, zy_details_word(f->app) };
	foot_draw(f, hint, hints);
	zy_statusbar(f->app);

	art_icon(f, e, left, 104, 144);
	/* The name as a title, on two lines at the most; a longer one in the
	 * list's own size, on three */
	if (zy_text_box(f->app, ZY_TEXT_TITLE, left + 168, 104, right - left - 168, ZY_TEXT_MEASURE, t->text, e->name) <= 2 * ZY_LINE_TITLE)
		zy_text_box(f->app, ZY_TEXT_TITLE, left + 168, 104, right - left - 168, ZY_TEXT_LEFT, t->text, e->name);
	else
		name_lines(f, e->name, left + 168, 104, right - left - 168, 3, t->text);
	fill(f, left, 280, right - left, ZY_RULE, t->edge);

	memset(row, 0, sizeof row);
	row[rows].key = "info.kind";
	kind_label(f, e->name, e->folder, e->kept, row[rows++].value, sizeof row[0].value);
	row[rows].key = "info.size";
	if (e->folder && !d->counted) {
		snprintf(row[rows].value, sizeof row[0].value, "%s", W(f, "info.counting"));
		row[rows].ring = true;
	} else if (e->folder) {
		zy_size_text(f->app, (unsigned long long)(d->bytes), size, sizeof size);
		items_words(f, d->count, count, sizeof count);
		say(row[rows].value, sizeof row[0].value, W(f, "info.size.in"), size, count, NULL);
	} else {
		zy_size_text(f->app, (unsigned long long)(e->bytes), row[rows].value, sizeof row[0].value);
	}
	rows++;
	row[rows].key = "info.changed";
	date_words(f, e->when, row[rows++].value, sizeof row[0].value);
	row[rows].key = "info.where";
	place_words(f, &d->at, row[rows++].value, sizeof row[0].value);
	if (e->what.k == K_PIC && d->pw > 0) {
		snprintf(n, sizeof n, "%d x %d", d->pw, d->ph);
		row[rows].key = "info.picture";
		say(row[rows++].value, sizeof row[0].value, W(f, "info.pixels"), n, NULL, NULL);
	}
	if (e->what.k == K_GAME && !e->folder) {
		/* Its shelf is the folder of Roms it is in: a fact, not a guess */
		row[rows].key = "info.shelf";
		if (d->at.n >= 2 && !strcasecmp(d->at.part[0], "Roms") && d->at.zip < 0)
			snprintf(row[rows++].value, sizeof row[0].value, "%s", d->at.part[1]);
		else
			snprintf(row[rows++].value, sizeof row[0].value, "%s", W(f, "info.shelf.none"));
	}
	if (files_bios(f, &d->at, e, n, sizeof n)) {
		row[rows].key = "info.bios";
		snprintf(row[rows++].value, sizeof row[0].value, "%s", n);
	}
	if (d->zip_read) {
		zy_size_text(f->app, (unsigned long long)(d->zip_bytes), size, sizeof size);
		items_words(f, d->zip_n, count, sizeof count);
		row[rows].key = "info.inside";
		say(row[rows++].value, sizeof row[0].value, W(f, "info.inside.of"), count, size, NULL);
	}
	if (e->kept) {
		row[rows].key = "info.kept";
		snprintf(row[rows++].value, sizeof row[0].value, "%s", files_why_kept(f, &d->at, e->folder ? e->name : NULL));
	}
	for (int i = 0; i < rows; i++) {
		const int mid = 296 + i * ROW_H + ROW_H / 2;
		int vw = text_w(f, ZY_TEXT_META, row[i].value), room;

		kw = line(f, ZY_TEXT_META, left, mid, t->text_dim, W(f, row[i].key));
		room = right - left - kw - 32 - (row[i].ring ? 48 : 0);
		/* A value longer than its place shows whole, sliding. One line
		 * slides at a time: the first that is too long, and a later one
		 * is cut with its sign. */
		if (vw > room) {
			line_fit(f, ZY_TEXT_META, right - room, mid, room, t->text, row[i].value, slid ? ZY_FIT_ELLIPSIS : ZY_FIT_SLIDE);
			slid = true;
			vw = room;
		} else {
			line(f, ZY_TEXT_META, right - vw, mid, t->text, row[i].value);
		}
		if (row[i].ring) wait_ring(f, right - vw - 12 - 18, mid);
	}
}

/* ---- The text page ---- */

#define TEXT_TOP  192
#define TEXT_STEP 48
#define TEXT_ROWS 10

static void text_draw(files *f)
{
	const zy_theme *t = theme(f);
	reading *r = &f->text;
	const int W_ = wide(f);
	zy_hint hint[5];
	char pct[16];
	int hints = 0, count_w = 0, most, rows;

	/* Every key the page can have, so that the lines it shows do not
	 * change with them: ten where the keys are one row. A edits, where
	 * the file is one the editor takes. */
	hint[hints++] = (zy_hint){ ZY_B, W(f, "key.back") };
	hint[hints++] = (zy_hint){ ZY_GLYPH_UP_DOWN, W(f, "key.scroll") };
	hint[hints++] = (zy_hint){ ZY_R1, W(f, "key.page") };
	if (editor_can(f)) hint[hints++] = (zy_hint){ ZY_A, W(f, "key.edit") };
	hint[hints++] = (zy_hint){ ZY_X, zy_details_word(f->app) };
	rows = (zy_legend_measure(f->app, hint, hints) - TEXT_TOP) / TEXT_STEP;
	r->rows = rows > TEXT_ROWS ? TEXT_ROWS : rows < 1 ? 1 : rows;
	most = r->n > r->rows ? r->n - r->rows : 0;
	if (r->at > most) r->at = most;
	if (!most) {
		/* All of it is on the page: no key scrolls it */
		memmove(hint + 1, hint + 3, (size_t)(hints - 3) * sizeof *hint);
		hints -= 2;
	}
	foot_draw(f, hint, hints);
	zy_statusbar(f->app);
	if (most && !r->why[0]) {
		snprintf(pct, sizeof pct, "%d%%", r->at * 100 / most);
		count_w = count_words(f, pct, t->text_dim);
	}
	{
		const char *word[2] = { place_name(f, &f->at), r->e.name };

		heading_words(f, word, 2, true, count_w);
	}
	if (r->why[0]) {
		zy_text_box(f->app, ZY_TEXT_META, ZY_MARGIN, 340, W_ - 2 * ZY_MARGIN, ZY_TEXT_CENTER, t->text_soft, r->why);
		return;
	}
	for (int i = 0; i < r->rows && r->at + i < r->n; i++) {
		const int at = r->at + i;

		if (!r->len[at] || !f->page) continue;
		zy_font_draw(f->page, (float)ZY_MARGIN, (float)(TEXT_TOP + i * TEXT_STEP + TEXT_STEP / 2) + (float)ZY_TYPE_META * 0.35f,
		             t->text_soft, r->bytes + r->off[at], (size_t)r->len[at]);
	}
	/* More above or below: the lines fade into the ground there */
	if (r->at > 0) art_fade_down(f, ZY_MARGIN, TEXT_TOP, W_ - 2 * ZY_MARGIN, 28, t->ground, 255, 0);
	if (r->at < most) {
		art_fade_down(f, ZY_MARGIN, TEXT_TOP + r->rows * TEXT_STEP - 28, W_ - 2 * ZY_MARGIN, 28, t->ground, 0, 255);
		art_more(f, W_ / 2, TEXT_TOP + r->rows * TEXT_STEP + 4, true);
	}
}

/* ---- The picture page ---- */

/* ---- The text editor ---- */

/* A line as the list draws it: a tab as the room of four spaces, and
 * nothing a face cannot draw */
static void edit_clean(const char *in, char *out, size_t room)
{
	size_t n = 0;

	for (; *in && n + 5 < room; in++) {
		const unsigned char c = (unsigned char)*in;

		if (c == '\t') {
			memcpy(out + n, "    ", 4);
			n += 4;
		} else {
			out[n++] = c < ' ' || c == 0x7F ? ' ' : (char)c;
		}
	}
	/* Never the first bytes of a letter alone */
	while (n > 0 && *in && ((unsigned char)out[n - 1] & 0xC0) == 0x80) n--;
	if (n > 0 && *in && ((unsigned char)out[n - 1] & 0xC0) == 0xC0) n--;
	out[n] = '\0';
}

/* The rows the line under the cursor takes when it is whole: where each
 * starts and how many bytes it draws, into `off` and `len`, `most` of them
 * at the most */
static int edit_wrap(files *f, const char *text, float width, int *off, int *len, int most)
{
	size_t n = strlen(text), at = 0;
	int rows = 0;

	while (at < n && rows < most) {
		size_t fit = 0, took = zy_font_break(f->page, text + at, n - at, width, &fit, NULL);

		if (!took) break;
		off[rows] = (int)at;
		len[rows++] = (int)fit;
		at += took;
	}
	if (!rows) {
		off[0] = len[0] = 0;
		rows = 1;
	}
	return rows;
}

/* The mark behind what Find looks for, in a row drawn from `text` */
static void edit_mark(files *f, const char *text, int n, float x, int y)
{
	const zy_theme *t = theme(f);
	const size_t q = strlen(f->ed.find);
	zy_color fill = t->accent;
	const char *at = text;

	if (!q) return;
	fill.a = 120;
	while ((at = strcasestr(at, f->ed.find)) && at + q <= text + n) {
		float before = 0, w = 0;

		zy_font_measure(f->page, text, (size_t)(at - text), &before);
		zy_font_measure(f->page, at, q, &w);
		zy_fill_round(f->app, (int)(x + before) - 3, y + 6, (int)w + 6, TEXT_STEP - 12, 8, fill);
		at += q;
	}
}

static void edit_draw(files *f)
{
	enum { PIECES = TEXT_ROWS };
	static char shown[ZY_TYPE_LINE_ROOM * 4];
	size_t value = 0, value_n = 0;
	const zy_theme *t = theme(f);
	editing *e = &f->ed;
	const edit_doc *d = e->doc;
	const int W_ = wide(f);
	const bool finding = e->find[0] != '\0';
	bool on = false;
	const bool quick = editor_quick(f, &on);
	zy_hint hint[6];
	char count[40], num[16];
	int off[PIECES], len[PIECES];
	int hints = 0, foot, count_w, num_w, x, y, i, pieces = 1;
	float width;

	hint[hints++] = (zy_hint){ ZY_B, W(f, finding ? "key.clearfind" : "key.back") };
	if (finding && editor_hits(f) > 1) hint[hints++] = (zy_hint){ ZY_GLYPH_LEFT_RIGHT, W(f, "key.nextmatch") };
	/* A line too long for the keyboard is not changed: A says so */
	if (quick || strlen(d->line[e->cur].text) < ZY_TYPE_LINE_ROOM)
		hint[hints++] = (zy_hint){ ZY_A, W(f, !quick ? "key.change" : on ? "key.turnoff" : "key.turnon") };
	hint[hints++] = (zy_hint){ ZY_X, zy_details_word(f->app) };
	if (!finding && d->nundo) hint[hints++] = (zy_hint){ ZY_Y, W(f, "key.undo") };
	hint[hints++] = (zy_hint){ ZY_START, W(f, "key.options") };
	foot = foot_draw(f, hint, hints);
	zy_statusbar(f->app);
	e->rows = (foot - TEXT_TOP) / TEXT_STEP;
	if (e->rows > TEXT_ROWS) e->rows = TEXT_ROWS;
	if (e->rows < 1) e->rows = 1;

	/* Where the cursor is, with a dot before it while the text is not the card's */
	snprintf(count, sizeof count, "%d / %d", e->cur + 1, d->n);
	count_w = count_words(f, count, t->text_dim);
	if (edit_dirty(d)) {
		zy_fill_round(f->app, W_ - ZY_MARGIN - count_w - 12 - 14, HEAD_Y + HEAD_H / 2 - 7, 14, 14, 7, t->accent_ink);
		count_w += 26;
	}
	{
		const char *word[2] = { place_name(f, &f->at), e->e.name };

		heading_words(f, word, 2, true, count_w);
	}
	/* The numbers' column is as wide as the last line's number */
	snprintf(num, sizeof num, "%d", d->n);
	num_w = text_w(f, ZY_TEXT_SUPPORT, num);
	if (num_w < 44) num_w = 44;
	x = ZY_MARGIN + num_w + 24;
	width = (float)(W_ - ZY_MARGIN - x);
	/* The cursor's line is whole in the window, however many rows it
	 * takes: the lines over it give way */
	edit_clean(d->line[e->cur].text, shown, sizeof shown);
	pieces = edit_wrap(f, shown, width, off, len, e->rows);
	while (e->top < e->cur && e->cur - e->top + pieces > e->rows) e->top++;

	y = TEXT_TOP;
	for (i = e->top; i < d->n && y < TEXT_TOP + e->rows * TEXT_STEP; i++) {
		const bool cur = i == e->cur;
		const int rows = cur ? pieces : 1;
		const float base = (float)(y + TEXT_STEP / 2) + (float)ZY_TYPE_META * 0.35f;

		if (!cur) edit_clean(d->line[i].text, shown, sizeof shown);
		else edit_clean(d->line[e->cur].text, shown, sizeof shown);
		if (cur) {
			/* The plate itself is over its shadow, as in the list */
			zy_lift(f->app, ZY_MARGIN - 20, y, W_ - 2 * ZY_MARGIN + 40, rows * TEXT_STEP, ZY_RADIUS_ROW, ZY_LIFT_FOCUS);
			zy_fill_round(f->app, ZY_MARGIN - 20, y, W_ - 2 * ZY_MARGIN + 40, rows * TEXT_STEP, ZY_RADIUS_ROW,
			              t->dark ? t->raised : t->surface);
		}
		/* A line that is not what the card has */
		if (d->line[i].changed) zy_fill_round(f->app, ZY_MARGIN - 12, y + 10, 6, rows * TEXT_STEP - 20, 3, t->accent_ink);
		snprintf(num, sizeof num, "%d", i + 1);
		line_right(f, ZY_TEXT_SUPPORT, ZY_MARGIN + num_w, y + TEXT_STEP / 2, t->text_dim, num);
		if (!cur) {
			size_t fit = 0;

			zy_font_break(f->page, shown, strlen(shown), width, &fit, NULL);
			if (finding) edit_mark(f, shown, (int)fit, (float)x, y);
			/* A line longer than its row is cut at its end, with the sign for it */
			zy_font_fit(f->page, (float)x, base, width, t->text_soft, shown, strlen(shown), ZY_FIT_ELLIPSIS);
		} else if (quick && pieces == 1 && edit_quick_at(shown, &value, &value_n)) {
			/* The value A turns, in the accent's ink */
			float w = 0, at = (float)x;

			at += zy_font_draw(f->page, at, base, t->text, shown, value);
			zy_font_measure(f->page, shown + value, value_n, &w);
			zy_font_draw(f->page, at, base, t->accent_ink, shown + value, value_n);
			zy_font_draw(f->page, at + w, base, t->text, shown + value + value_n, strlen(shown + value + value_n));
		} else {
			for (int k = 0; k < rows; k++) {
				if (finding) edit_mark(f, shown + off[k], len[k], (float)x, y + k * TEXT_STEP);
				zy_font_draw(f->page, (float)x, base + (float)(k * TEXT_STEP), t->text, shown + off[k], (size_t)len[k]);
			}
		}
		y += rows * TEXT_STEP;
	}
	/* More over the window, and under it */
	if (e->top > 0) art_more(f, W_ / 2, TEXT_TOP - 16, false);
	if (i < d->n) art_more(f, W_ / 2, TEXT_TOP + e->rows * TEXT_STEP + 4, true);
}

static void pic_draw(files *f)
{
	const zy_theme *t = theme(f);
	viewing *p = &f->pic;
	const zy_screen *s = zy_screen_of(f->app);
	const entry *e = &p->list.e[p->i];
	const Uint32 now = zy_time(f->app), idle = now - p->touched;
	const int W_ = s->units_w, H = s->units_h;
	/* The card and the keys go down after 2 s of no press, and a picture
	 * that could not be opened keeps them, since they say so */
	const bool rest = idle > 2000 && !p->failed && f->panel == P_NONE && f->modal == M_NONE;
	float gone = rest ? zy_ease(ZY_MS_MOVE_CURVE, (float)(idle - 2000) / ZY_MS_MOVE) : 0;
	zy_color black = t->ink, band = t->ground;
	char dims[32], size[32], at[16], of[16], words[200];
	zy_hint hint[4];
	int hints = 0, iw, ih;

	black.a = 255;
	fill(f, 0, 0, W_, H, black);
	if (p->image && zy_image_size(p->image, &iw, &ih) && iw > 0 && ih > 0) {
		/* Whole, as large as the screen takes it; twice that zoomed */
		int w = W_, h = W_ * ih / iw, slide = 0;

		if (h > H) {
			h = H;
			w = H * iw / ih;
		}
		if (p->slide && now - p->slide_ms < ZY_MS_MOVE)
			slide = (int)((float)(p->slide * 96) * (1 - zy_ease(ZY_MS_MOVE_CURVE, (float)(now - p->slide_ms) / ZY_MS_MOVE)));
		w *= p->zoom;
		h *= p->zoom;
		/* Pixel art stays sharp: a picture no larger than the screen is
		 * not smoothed when it is drawn larger */
		zy_image_draw(p->image, (W_ - w) / 2 + p->x + slide, (H - h) / 2 + p->y, w, h,
		              p->w && p->w * 2 <= s->w ? ZY_IMAGE_NEAREST : ZY_IMAGE_SMOOTH);
		/* ...and fades in as it slides: the page's black over it, going */
		if (p->slide && now - p->slide_ms < ZY_MS_MOVE) {
			black.a = (unsigned char)(255 * (1 - zy_ease(ZY_MS_MOVE_CURVE, (float)(now - p->slide_ms) / ZY_MS_MOVE)));
			fill(f, 0, 0, W_, H, black);
			black.a = 255;
		}
	}
	if (gone >= 1) return;

	/* Over the picture: a band of the ground for the keys, and the name */
	{
		const int down = (int)(gone * 24);
		const unsigned char solid = (unsigned char)(255 * (1 - gone));
		zy_color card = t->surface, edge = t->edge, ink = t->text, dim = t->text_dim;
		int cw, x = ZY_MARGIN, y = 96 + down;

		art_fade_down(f, 0, H - 168 + down, W_, 100, band, 0, (int)(235 * (1 - gone)));
		band.a = (unsigned char)(235 * (1 - gone));
		fill(f, 0, H - 68 + down, W_, 68, band);
		if (!gone) {
			hint[hints++] = (zy_hint){ ZY_B, W(f, "key.back") };
			if (p->zoom > 1) hint[hints++] = (zy_hint){ ZY_GLYPH_DPAD, W(f, "key.move") };
			else if (p->list.n > 1) hint[hints++] = (zy_hint){ ZY_GLYPH_LEFT_RIGHT, W(f, "key.next") };
			if (p->image) hint[hints++] = (zy_hint){ ZY_A, W(f, p->zoom > 1 ? "key.fit" : "key.zoom") };
			hint[hints++] = (zy_hint){ ZY_X, zy_details_word(f->app) };
			foot_draw(f, hint, hints);
		}
		if (p->w > 0) snprintf(dims, sizeof dims, "%d x %d", p->w, p->h);
		else snprintf(dims, sizeof dims, "%s", W(f, "pic.cannot"));
		if (p->failed && p->w > 0) snprintf(dims, sizeof dims, "%s", W(f, "pic.cannot"));
		zy_size_text(f->app, (unsigned long long)(e->bytes), size, sizeof size);
		snprintf(at, sizeof at, "%d", p->i + 1);
		snprintf(of, sizeof of, "%d", p->list.n);
		say(words, sizeof words, W(f, "pic.of"), at, of, NULL);
		{
			char all[260];

			say(all, sizeof all, W(f, "pic.facts"), dims, size, words);
			cw = text_w(f, ZY_TEXT_META, e->name);
			if (text_w(f, ZY_TEXT_SUPPORT, all) > cw) cw = text_w(f, ZY_TEXT_SUPPORT, all);
			if (cw > W_ - 2 * ZY_MARGIN - 56) cw = W_ - 2 * ZY_MARGIN - 56;
			card.a = edge.a = (unsigned char)(237 * (1 - gone));
			ink.a = dim.a = solid;
			zy_fill_round(f->app, x, y, cw + 56, 18 + 44 + 36 + 18, ZY_RADIUS_ROW, edge);
			zy_fill_round(f->app, x + 2, y + 2, cw + 52, 18 + 44 + 36 + 14, ZY_RADIUS_ROW - 2, card);
			line_fit(f, ZY_TEXT_META, x + 28, y + 18 + 22, cw, ink, e->name, ZY_FIT_SLIDE);
			line_fit(f, ZY_TEXT_SUPPORT, x + 28, y + 18 + 44 + 18, cw, dim, all, ZY_FIT_ELLIPSIS);
		}
	}
}

/* ---- The panels over a page ---- */

static void scrim(files *f)
{
	fill(f, 0, 0, wide(f), zy_screen_of(f->app)->units_h, theme(f)->scrim);
}

/* A panel's slab with its heading over a rule; where its body starts */
static int panel_slab(files *f, int x, int y, int w, int h, const char *title)
{
	const zy_theme *t = theme(f);

	art_box(f, x, y, w, h, ZY_RADIUS_PANEL, t->surface, t->edge, ZY_FRAME);
	line_mid(f, ZY_TEXT_LABEL, x + ZY_MENU_PAD, y + ZY_MENU_PAD / 2 + ZY_TYPE_LABEL * 2 / 5, w - 2 * ZY_MENU_PAD, t->text_soft, title);
	fill(f, x + ZY_MENU_PAD, y + ZY_TYPE_LABEL + ZY_MENU_PAD, w - 2 * ZY_MENU_PAD, ZY_RULE, t->edge);
	return y + ZY_TYPE_LABEL + ZY_MENU_PAD + 13;
}

static int panel_w(files *f)
{
	const int most = wide(f) - 2 * ZY_INSET;

	return ZY_PANEL_W < most ? ZY_PANEL_W : most;
}

static void panel_draw(files *f)
{
	const zy_theme *t = theme(f);
	prow rows[8];
	const int n = panel_rows(f, rows), w = panel_w(f), x = (wide(f) - w) / 2;
	const int in = ZY_CONFIRM_INSET;
	bool dead = false;
	char title[160];
	int h, y, top;

	if (f->prow >= n) f->prow = n - 1;
	for (int i = 0; i < n; i++) dead = dead || rows[i].dead;
	h = 124 + n * PANEL_ROW + (dead ? 70 : 0) + 28;
	y = (zy_screen_of(f->app)->units_h - h) / 2;
	scrim(f);
	panel_title(f, title, sizeof title);
	top = panel_slab(f, x, y, w, h, title);
	for (int i = 0; i < n; i++) {
		const prow *r = &rows[i];
		const int ry = top + i * PANEL_ROW, mid = ry + PANEL_ROW / 2;
		const bool on = i == f->prow;
		const zy_color ink = on ? t->on_accent : r->dead ? t->text_dim : t->text_soft;
		const zy_color soft = on ? t->on_accent : t->text_dim;
		int vw = 0;

		if (on) zy_fill_round(f->app, x + in, ry, w - 2 * in, PANEL_ROW, ZY_RADIUS_ROW, t->accent);
		if (r->tick) {
			art_check(f, x + w - 2 * in - 17, mid, 34, ink);
			vw = 34 + 24;
		} else if (r->value[0]) {
			vw = text_w(f, ZY_TEXT_MENU, r->value);
			line(f, ZY_TEXT_MENU, x + w - 2 * in - vw, mid, soft, r->value);
			vw += 24;
		}
		line_fit(f, ZY_TEXT_MENU, x + 2 * in, mid, w - 4 * in - vw, ink, r->label, ZY_FIT_ELLIPSIS);
	}
	if (dead) {
		/* Why the row under the cursor is dead, under a rule: the line is
		 * always there, so the panel holds its size as the cursor moves */
		const int ny = top + n * PANEL_ROW;

		const char *why = rows[f->prow].why;
		/* In the rows' second size where it fits, a step smaller where it
		 * does not, and sliding only where that is too long too */
		const zy_text_role role = text_w(f, ZY_TEXT_META, why) <= w - 4 * in ? ZY_TEXT_META : ZY_TEXT_SUPPORT;

		fill(f, x + 2 * in, ny + 14, w - 4 * in, ZY_RULE, t->edge);
		if (rows[f->prow].dead) line_fit(f, role, x + 2 * in, ny + 30 + 20, w - 4 * in, t->text_soft, why, ZY_FIT_SLIDE);
	}
}

static void job_draw(files *f)
{
	/* What runs, as one sentence for one item and one for several */
	static const char *const TITLE[][2] = {
		[JOB_COPY] = { "job.copy.one", "job.copy.many" },       [JOB_MOVE] = { "job.move.one", "job.move.many" },
		[JOB_DELETE] = { "job.delete.one", "job.delete.many" }, [JOB_EXTRACT] = { "job.extract.one", "job.extract.many" },
		[JOB_UNZIP] = { "job.copy.one", "job.copy.many" },
	};
	const zy_theme *t = theme(f);
	job *j = f->job;
	const Uint32 ran = zy_time(f->app) - j->since;
	const int w = panel_w(f), x = (wide(f) - w) / 2, y = 210, h = 348;
	const int cx = x + ZY_MENU_PAD + 64, cy = y + 136 + 64, tx = x + ZY_MENU_PAD + 128 + 32, tw = x + w - ZY_MENU_PAD - tx;
	char title[160], n[16], count[64], one[200], two[200], done[32], all[32], at[16], secs[16], place[64], pct[16];
	fop_progress p;
	float share;
	int gw = 0, ww, sx;

	if (!j->started || ran < JOB_QUIET_MS) return;
	job_progress(j, &p);
	share = p.bytes > 0 ? (float)p.bytes_done / (float)p.bytes : p.files > 0 ? (float)p.files_done / (float)p.files : 0;
	if (share > 1) share = 1;
	if (share < 0) share = 0;
	scrim(f);
	snprintf(n, sizeof n, "%d", j->n);
	say(title, sizeof title, W(f, TITLE[j->kind][j->n != 1]), n, NULL, NULL);
	panel_slab(f, x, y, w, h, title);

	zy_ring(f->app, cx, cy, 58, 12, 0, 360, t->track);
	if (share > 0) zy_ring(f->app, cx, cy, 58, 12, 0, 360 * share, t->accent_ink);
	snprintf(pct, sizeof pct, "%d%%", (int)(share * 100 + 0.5f));
	line(f, ZY_TEXT_META, cx - text_w(f, ZY_TEXT_META, pct) / 2, cy, t->text, pct);

	line_fit(f, ZY_TEXT_META, tx, y + 142 + 22, tw, t->text, p.name, ZY_FIT_ELLIPSIS);
	snprintf(at, sizeof at, "%d", p.items_done < j->n ? p.items_done + 1 : j->n);
	zy_size_text(f->app, (unsigned long long)(p.bytes_done), done, sizeof done);
	zy_size_text(f->app, (unsigned long long)(p.bytes), all, sizeof all);
	say(count, sizeof count, W(f, "job.at"), at, n, NULL);
	say(one, sizeof one, W(f, "job.bytes"), count, done, all);
	line_fit(f, ZY_TEXT_SUPPORT, tx, y + 142 + 44 + 18, tw, t->text_dim, one, ZY_FIT_ELLIPSIS);
	short_name(j->to_name, 20, place, sizeof place);
	if (j->asked_stop) {
		snprintf(two, sizeof two, "%s", W(f, "job.stopping"));
	} else if (j->kind == JOB_DELETE) {
		two[0] = '\0';
	} else if (ran > 1000 && p.bytes_done > 0 && p.bytes > p.bytes_done) {
		/* What is left at the pace so far, in whole seconds */
		const double left = (double)(p.bytes - p.bytes_done) * ((double)ran / 1000.0) / (double)p.bytes_done;

		snprintf(secs, sizeof secs, "%d", (int)left + 1);
		say(two, sizeof two, W(f, "job.left"), secs, place, NULL);
	} else {
		say(two, sizeof two, W(f, "job.to"), place, NULL, NULL);
	}
	line_fit(f, ZY_TEXT_SUPPORT, tx, y + 142 + 44 + 36 + 18, tw, t->text_dim, two, ZY_FIT_ELLIPSIS);

	/* B's key and its word, in the panel's foot */
	if (!j->asked_stop) {
		zy_glyph_size(f->app, ZY_B, ZY_HINT_GLYPH, &gw, NULL);
		ww = text_w(f, ZY_TEXT_CHROME, W(f, "ask.stop.stop"));
		sx = x + (w - gw - ZY_HINT_GAP - ww) / 2;
		zy_glyph(f->app, ZY_B, sx, y + h - 26 - 36, ZY_HINT_GLYPH, false);
		line(f, ZY_TEXT_CHROME, sx + gw + ZY_HINT_GAP, y + h - 26 - 20, t->text_soft, W(f, "ask.stop.stop"));
	}
}

void pages_draw(files *f)
{
	const zy_theme *t = theme(f);
	SDL_Renderer *r = zy_renderer(f->app);

	SDL_SetRenderDrawColor(r, t->ground.r, t->ground.g, t->ground.b, 255);
	SDL_RenderClear(r);
	switch (f->view) {
	case V_PLACES: places_draw(f); break;
	case V_INFO: info_draw(f); break;
	case V_TEXT: text_draw(f); break;
	case V_PIC: pic_draw(f); break;
	case V_EDIT: edit_draw(f); break;
	default: list_draw(f); break;
	}
	if (f->panel != P_NONE) panel_draw(f);
	if (f->job) job_draw(f);
	/* The system is at work on a card for the app, and no job's panel
	 * says so: a ring, once the wait is one a player sees */
	if (f->asking && zy_time(f->app) - f->asking >= JOB_QUIET_MS && !(f->job && f->job->started)) {
		const int side = 176, x = (wide(f) - side) / 2, y = (zy_screen_of(f->app)->units_h - side) / 2;
		const int cx = x + side / 2, cy = y + side / 2;
		unsigned long long done = 0, total = 0;

		zy_lift(f->app, x, y, side, side, ZY_RADIUS_PANEL, ZY_LIFT_PANEL);
		art_box(f, x, y, side, side, ZY_RADIUS_PANEL, t->surface, t->edge, ZY_FRAME);
		zy_ring(f->app, cx, cy, 58, 12, 0, 360, t->track);
		if (zy_card_progress(f->app, f->asking_id, &done, &total) && total) {
			/* A BIOS file's copy says how far it is: its share, as a
			 * job's ring has it */
			const float share = done >= total ? 1 : (float)done / (float)total;
			char pct[16];

			if (share > 0) zy_ring(f->app, cx, cy, 58, 12, 0, 360 * share, t->accent_ink);
			snprintf(pct, sizeof pct, "%d%%", (int)(share * 100 + 0.5f));
			line(f, ZY_TEXT_META, cx - text_w(f, ZY_TEXT_META, pct) / 2, cy, t->text, pct);
		} else {
			/* Any other change says only that it is done: the ring turns */
			const float at = (float)(zy_time(f->app) % 900) * 360.0f / 900.0f;

			zy_ring(f->app, cx, cy, 58, 12, at, at + 90, t->accent_ink);
		}
	}
}
