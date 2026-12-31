/* SPDX-License-Identifier: GPL-3.0-only */
/* A question with two answers (src/ds/confirm.h) */
#include "ds/confirm.h"

#include "config.h"      /* CFG_NO_COLOR: a lift in no system's color */
#include "design.h"
#include "ds/layout.h"
#include "ds/mark.h"     /* ds_more */
#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* `text` with the space between a number and its unit kept: "4.1 MB", "1,2 Go"
 * never broken across two lines (a no-break space, which Lexend and the CJK
 * faces have, as French's before "?" is) */
static const char *units_kept(const char *text)
{
	static char out[2048];
	size_t i, o = 0;

	for (i = 0; text[i] && o + 3 < sizeof out; i++) {
		if (text[i] == ' ' && i > 0 && text[i - 1] >= '0' && text[i - 1] <= '9') {
			size_t k = i + 1;

			while ((text[k] >= 'A' && text[k] <= 'Z') || (text[k] >= 'a' && text[k] <= 'z')) k++;
			if (k > i + 1 && k - i - 1 <= 2 && (text[i + 1] == 'K' || text[i + 1] == 'M' ||
			    text[i + 1] == 'G' || text[i + 1] == 'T' || text[i + 1] == 'k' || text[i + 1] == 'B') &&
			    !((text[k] >= 'A' && text[k] <= 'Z') || (text[k] >= 'a' && text[k] <= 'z'))) {
				out[o++] = (char)0xC2;
				out[o++] = (char)0xA0;
				continue;
			}
		}
		out[o++] = text[i];
	}
	out[o] = '\0';
	return out;
}

/* Whether a space stands before the text's last line, `last`, in the text */
static bool broke_at_space(const char *text, const char *last)
{
	size_t n = strlen(text), k = strlen(last);

	while (n && text[n - 1] == ' ') n--;
	return n > k && !strncmp(text + n - k, last, k) && text[n - k - 1] == ' ';
}

/* The lines `text` takes at `w` in `f`, filled, each as full as it goes (lb_fill), into
 * `out`; more than DS_CONFIRM_LINES says DS_CONFIRM_LINES + 1. Filled, not balanced:
 * balanced lines come out near one length, well short of the answers' row
 * under them (1.1.1-rc.8's Switch to Test: five lines of 450 px over a 576 px
 * row on the Pixel 2), and the question is to stand as wide as that row */
static int lines_of(TTF_Font *f, const char *text, int w, char out[DS_CONFIRM_LINES][LB_LINE])
{
	static char big[DS_CONFIRM_LINES + 1][LB_LINE];
	int n;

	if (!text || !*text) return 0;
	text = units_kept(text);
	n = ui_fill_lines(f, text, w, DS_CONFIRM_LINES + 1, big);
	if (n < 0) n = 0;
	/* No word alone on the last line (filling left "quiser." alone under
	 * Portuguese's Switch to Test): the line before gives it its own last
	 * word, when both fit together and the line before keeps one. Words are
	 * what spaces part, so Chinese, broken between characters, stays filled,
	 * and a Japanese word broken so (after a file's name, which has its
	 * space) is whole again with none put in it */
	if (n >= 2 && n <= DS_CONFIRM_LINES && !strchr(big[n - 1], ' ')) {
		char *cut = strrchr(big[n - 2], ' '), two[LB_LINE];

		if (cut && cut > big[n - 2] &&
		    snprintf(two, sizeof two, "%s%s%s", cut + 1, broke_at_space(text, big[n - 1]) ? " " : "",
		             big[n - 1]) < (int)sizeof two &&
		    ui_text_width(f, two) <= w) {
			*cut = '\0';
			memcpy(big[n - 1], two, sizeof two);
		}
	}
	memcpy(out, big, sizeof big[0] * (size_t)(n < DS_CONFIRM_LINES ? n : DS_CONFIRM_LINES));
	return n;
}

/* What an answer's words and B's glyph take, its slab's ends and all */
static int answer_need(TTF_Font *f, const char *word, unsigned mark)
{
	return ui_text_width(f, word ? word : "") + 2 * DS_CONFIRM_WORD_PAD +
	       (mark & DS_CONFIRM_B ? DS_CONFIRM_GLYPH + DS_CONFIRM_GLYPH_GAP : 0);
}

/* What the word the right answer reads while rows are hidden takes: the
 * word, the list's more mark after it, its slab's ends and all */
static int more_need(TTF_Font *f, const char *word)
{
	return ui_text_width(f, word) + DS_CONFIRM_GLYPH_GAP + DS_MORE_W + 2 * DS_CONFIRM_WORD_PAD;
}

/* The most an answer takes in `f`: the right one of a question with rows is
 * sized for the wider of its two words, so its slab holds still when the
 * word changes */
static int answer_most(TTF_Font *f, const ds_answers *c, int i)
{
	int need = answer_need(f, c->word[i], c->mark[i]);

	if (i == 1 && c->more && *c->more) {
		int more = more_need(f, c->more);

		if (more > need) need = more;
	}
	return need;
}

void ds_answers_layout(const ds_answers *c, int x, int y, int w, ds_answers_lay *l)
{
	TTF_Font *fm = ui_font(UI_F_MENU), *fs = ui_font(UI_F_META);
	const int row = DS_MENU_ROW, half = (w - DS_CONFIRM_GAP) / 2;
	const int na = c->word[1] ? 2 : 1;
	int i;

	/* Side by side, each in its half, in **menu** when both fit theirs, in
	 * **meta** (the pair keeps one size) when one does not, stacked only
	 * when one does not fit its half even then. One answer alone has the
	 * whole width, as a stacked one */
	*l = (ds_answers_lay){ .side = na == 2, .whole = true };
	for (i = 0; i < na; i++)
		if (answer_most(fm, c, i) > half) l->small = true;
	if (l->small)
		for (i = 0; i < na; i++)
			if (answer_most(fs, c, i) > half) l->side = false;
	if (!l->side) {
		l->small = false;
		for (i = 0; i < na; i++)
			if (answer_most(fm, c, i) > w) l->small = true;
		for (i = 0; i < na; i++)
			if (answer_most(fs, c, i) > w) l->whole = false;
	}
	l->h = l->side ? row : na * row;
	for (i = 0; i < na; i++)
		l->slab[i] = l->side ? (SDL_Rect){ x + i * (half + DS_CONFIRM_GAP), y, half, row }
		                     : (SDL_Rect){ x, y + i * row, w, row };
}

/* One thing of the rows' window: a row, or after the last of them the
 * sentence */
static int item_h(const ds_confirm_lay *l, int i, int nrows)
{
	if (nrows > DS_CONFIRM_ROWS) nrows = DS_CONFIRM_ROWS;
	return i < nrows ? l->row_h[i] : l->note_h;
}

/* The rows' window `win` tall: its last place (the fewest things from the
 * end on that fill it); what each place shows, in `shown` (a place a
 * thing at the most); and the least a place before the last shows, `win`
 * itself where the window has one place */
static int window_at(const ds_confirm_lay *l, int nitems, int nrows, int win, int shown[DS_CONFIRM_ROWS + 1],
                     int *least)
{
	int from, h, k, last;

	for (k = nitems, h = 0; k > 1 && h + item_h(l, k - 1, nrows) <= win; k--) h += item_h(l, k - 1, nrows);
	last = k < nitems ? k : nitems - 1;
	*least = win;
	for (from = 0; from <= last; from++) {
		for (k = from, h = 0; k < nitems && (k == from || h + item_h(l, k, nrows) <= win); k++)
			h += item_h(l, k, nrows);
		if (shown) shown[from] = h;
		if (from < last && h < *least) *least = h;
	}
	return last;
}

void ds_confirm_layout(const ds_confirm *c, int screen_w, int screen_h, int top, int avail,
                       ds_confirm_lay *l)
{
	TTF_Font *fh = ui_font(UI_F_LABEL), *fm = ui_font(UI_F_MENU), *fs = ui_font(UI_F_META);
	const int pad = DS_MENU_PAD, rule_h = pad / 2 + DS_RULE;
	const int step_m = ui_font_line(UI_F_MENU) + pad / 3, step_s = ui_font_line(UI_F_META) + pad / 3;
	const ds_answers answers = { { c->answer[0], c->answer[1] }, { c->mark[0], c->mark[1] }, 0.0f, false, 0, -1, 0.0f,
	                             c->rows && c->nrows > 0 ? c->more : NULL, false };
	ds_answers_lay al;
	int content_off, room, full, qh, n, fit, i, nitems = 0;
	const char *heading = c->heading ? c->heading : "";

	memset(l, 0, sizeof *l);
	l->whole = true;
	l->content_w = c->width;
	l->panel.w = c->width + 2 * pad;

	/* The heading: the action, on one line; a word too long is broken onto
	 * two, never slid (my pick, 2026-11-22) */
	l->head_lines = 1;
	snprintf(l->head[0], sizeof l->head[0], "%s", heading);
	const int head_room = c->width - (c->icon ? 88 : 0);
	if (ui_text_width(fh, heading) > head_room) {
		int k = ui_balance_lines(fh, heading, head_room, 2, l->head);

		l->head_lines = k > 1 ? 2 : 1;
		for (i = 0; i < l->head_lines; i++)
			if (ui_text_width(fh, l->head[i]) > head_room) l->whole = false;
	}
	l->head_h = ui_font_line(UI_F_LABEL) * l->head_lines + pad;
	content_off = l->head_h + pad / 2;

	/* The answers, whose height the question's room depends on; placed
	 * under it below */
	full = l->panel.w - 2 * DS_CONFIRM_INSET;
	ds_answers_layout(&answers, 0, 0, full, &al);
	l->side = al.side;
	l->small = al.small;
	if (!al.whole) l->whole = false;

	/* The question: wrapped in **menu** to the answers' row, so its lines
	 * stand as wide as the two slabs under them (seen on 1.1.1-rc.8's
	 * Switch to Test, 2026-12-01: the content's width, then balanced, left
	 * it a narrow column over a full-width row); in **meta** when that does
	 * not fit over the answers; scrolling in its room only past that */
	/* What it asks for, each row as tall as its reason needs (src/ds/askrow.h),
	 * a gap over the first: their room comes off the question's */
	for (i = 0; c->rows && i < c->nrows && i < DS_CONFIRM_ROWS; i++) {
		l->row_h[i] = ds_ask_row_height(&c->rows[i], c->width, DS_CONFIRM_ASK_ROW, DS_CONFIRM_ASK_ART);
		l->rows_h += l->row_h[i];
		nitems++;
	}
	if (l->rows_h) {
		l->note_h = ds_ask_note_height(c->note, c->width);
		l->rows_h += l->note_h;
		if (l->note_h) nitems++;
	}
	l->rows_win = l->rows_h;
	l->rows_to = nitems;
	if (l->rows_h && c->text && *c->text) l->rows_h += DS_CONFIRM_ASK_GAP;
	/* The rows and the sentence that do not all fit under the question
	 * set whole in **meta**: a window of as many whole ones as fit, and
	 * the more mark's band under it */
	if (nitems) {
		const int gap = l->rows_h - l->rows_win;
		/* ...and the rule over the answers has its room first: rows
		 * that fit only by pushing it out do not fit, their last
		 * reason on the answers */
		const int most = avail - content_off - pad - al.h - gap - rule_h -
		                 lines_of(fs, c->text, full, l->lines) * step_s;

		if (l->rows_win > most) {
			int from, h, k;
			const int room_win = most - DS_CONFIRM_ASK_GAP > DS_CONFIRM_ASK_ROW ? most - DS_CONFIRM_ASK_GAP
			                                                                  : DS_CONFIRM_ASK_ROW;
			int shown[DS_CONFIRM_ROWS + 1], tallest = 0, before = 0, places, band = -1, least;

			for (k = 0; k < nitems; k++)
				if (item_h(l, k, c->nrows) > tallest) tallest = item_h(l, k, c->nrows);
			/* The window is as tall as what it shows, not as tall as
			 * the room: a panel is as tall as what is in it (DESIGN.md
			 * 11.3), and whole rows in all of the room left a band of
			 * nothing under them, most of a row tall. It is as tall as
			 * the most the room lets a place before the last show, so
			 * no place shows less than the room has for it; or as tall
			 * as the last place, which is what is left, where that is
			 * taller and leaves less empty before it (a row and a long
			 * sentence, which a lower window would part). A last place
			 * that holds much more than the others never makes the
			 * window taller: that would leave its band at every place
			 * before it. Never lower than the tallest thing in it, and
			 * one height, with the panel, at every place. */
			places = window_at(l, nitems, c->nrows, room_win, shown, &least) + 1;
			for (k = 0; k < places - 1; k++)
				if (shown[k] > before) before = shown[k];
			l->rows_win = room_win;
			for (k = 0; k < places; k++) {
				const int win = shown[k];

				if (win < before || win < tallest || win > room_win) continue;
				window_at(l, nitems, c->nrows, win, NULL, &least);
				if (band < 0 || win - least < band || (win - least == band && win > l->rows_win)) {
					band = win - least;
					l->rows_win = win;
				}
			}
			l->rows_most = window_at(l, nitems, c->nrows, l->rows_win, NULL, &least);
			from = c->rows_first < 0 ? 0 : c->rows_first > l->rows_most ? l->rows_most : c->rows_first;
			for (k = from, h = 0; k < nitems && (k == from || h + item_h(l, k, c->nrows) <= l->rows_win); k++)
				h += item_h(l, k, c->nrows);
			l->rows_from = from;
			l->rows_to = k;
			l->rows_h = gap + l->rows_win + DS_CONFIRM_ASK_GAP;
		}
	}
	/* A question with rows keeps its rule over the answers, at every place
	 * of their window: its room is no room of the question's */
	room = avail - content_off - pad - al.h - l->rows_h - (nitems ? rule_h : 0);
	if (room < step_s) room = step_s;
	l->window = room;
	l->step = step_m;
	n = lines_of(fm, c->text, full, l->lines);
	fit = room / step_m;
	if (n > fit) {
		l->meta = true;
		l->step = step_s;
		n = lines_of(fs, c->text, full, l->lines);
		fit = room / step_s;
		if (n > fit) {
			l->scroll = true;
			l->whole = false;
			if (n > DS_CONFIRM_LINES) n = DS_CONFIRM_LINES;
		}
	}
	l->nlines = n;
	qh = l->scroll ? fit * l->step : n * l->step;
	/* A rule between the question and its answers where there is room, so
	 * a long question does not read on into Delete */
	l->rule = n > 0 && (nitems || (l->scroll ? room - qh >= rule_h : (n < fit || room - n * l->step >= rule_h)));
	if (l->scroll) l->window = qh;

	l->rows_y = content_off + qh;
	l->panel.h = content_off + qh + l->rows_h + (l->rule ? rule_h : 0) + al.h + pad;
	l->panel.x = (screen_w - l->panel.w) / 2;
	l->panel.y = (screen_h - l->panel.h) / 2;
	if (l->panel.y < top) l->panel.y = top;
	l->content_x = l->panel.x + pad;
	l->q_y = content_off;

	ds_answers_layout(&answers, l->panel.x + DS_CONFIRM_INSET, l->panel.y + content_off + qh + l->rows_h +
	                  (l->rule ? rule_h : 0),
	                  full, &al);
	l->ans[0] = al.slab[0];
	l->ans[1] = al.slab[1];
}

static SDL_Color mix(SDL_Color a, SDL_Color b, float t)
{
	if (t < 0.0f) t = 0.0f;
	if (t > 1.0f) t = 1.0f;
	return (SDL_Color){ (Uint8)(a.r + (b.r - a.r) * t + 0.5f), (Uint8)(a.g + (b.g - a.g) * t + 0.5f),
	                    (Uint8)(a.b + (b.b - a.b) * t + 0.5f), 255 };
}

/* `q` drawn `k` of the way to its pressed size, about its middle */
static SDL_Rect pressed(SDL_Rect q, float k)
{
	float s = 1.0f - (1.0f - DS_CONFIRM_PRESS / 100.0f) * k;
	int w = (int)lroundf(q.w * s), h = (int)lroundf(q.h * s);

	return (SDL_Rect){ q.x + (q.w - w) / 2, q.y + (q.h - h) / 2, w, h };
}

/* The answers: a raised slab each, radius.row, the focus fill gliding
 * between them; the answer that loses something in **warning** at rest,
 * every focused one **on-accent** on lime as every focus is */
void ds_answers_draw(SDL_Renderer *r, const ds_answers *c, const ds_answers_lay *l)
{
	const ds_theme *thm = theme();
	const SDL_Color on = ui_col(thm->on_accent, 255);
	const float fill = c->fill < 0.0f ? 0.0f : c->fill > 1.0f ? 1.0f : c->fill;
	const SDL_Rect a = l->slab[0], b = l->slab[1];
	TTF_Font *fa = ui_font(l->small ? UI_F_META : UI_F_MENU);
	const int na = c->word[1] ? 2 : 1;
	SDL_Rect f;
	int i;

	for (i = 0; i < na; i++) {
		SDL_Rect s = c->pressed == i ? pressed(l->slab[i], c->press) : l->slab[i];

		ui_round_rect(r, &s, DS_RADIUS_ROW, ui_col(thm->raised, 255));
	}
	f = (SDL_Rect){ (int)lroundf(a.x + (b.x - a.x) * fill), (int)lroundf(a.y + (b.y - a.y) * fill),
	                (int)lroundf(a.w + (b.w - a.w) * fill), a.h };
	if (c->pressed >= 0 && c->pressed == c->sel) f = pressed(f, c->press);
	if (!c->away) ui_round_rect(r, &f, DS_RADIUS_ROW, ui_col(thm->accent, 255));

	for (i = 0; i < na; i++) {
		/* The right answer while rows are hidden under a question's window:
		 * the word that says what A does there, and the list's more mark
		 * after it, in the word's own ink */
		const bool reads_on = i == 1 && c->reads_on && c->more && *c->more;
		const char *word = reads_on ? c->more : c->word[i] ? c->word[i] : "";
		float w = c->away ? 0.0f : 1.0f - fabsf(fill - (float)i);
		SDL_Color rest = c->mark[i] & DS_CONFIRM_WARN ? ui_col(thm->warning, 255) : UI_TEXT_SOFT;
		SDL_Color ink = mix(rest, on, w);
		bool glyph = (c->mark[i] & DS_CONFIRM_B) != 0;
		int ww = ui_text_width(fa, word);
		int gs = DS_CONFIRM_GLYPH;
		int total = ww + (glyph ? gs + DS_CONFIRM_GLYPH_GAP : 0) + (reads_on ? DS_CONFIRM_GLYPH_GAP + DS_MORE_W : 0);
		SDL_Rect s = l->slab[i];
		int mid = s.y + s.h / 2, x = s.x + (s.w - total) / 2;

		if (c->pressed == i) gs = (int)lroundf(gs * (1.0f - (1.0f - DS_CONFIRM_PRESS / 100.0f) * c->press));
		if (glyph) {
			ui_button(r, "B", x + DS_CONFIRM_GLYPH / 2, mid, gs,
			          w > 0.5f ? UI_BUTTON_ON_ACCENT : UI_BUTTON_PLAIN);
			x += DS_CONFIRM_GLYPH + DS_CONFIRM_GLYPH_GAP;
		}
		ui_text(r, fa, word, x, ui_cap_y(fa, mid), -1, ink);
		if (reads_on)
			ds_more(r, (float)(x + ww + DS_CONFIRM_GLYPH_GAP) + DS_MORE_W / 2.0f, (float)mid - DS_MORE_H / 2.0f,
			        false, ink);
	}
}

void ds_confirm_draw(SDL_Renderer *r, const ds_confirm *c, int screen_w, int screen_h, int top,
                     int avail, mm_pose pose, const ds_pass *pass)
{
	const ds_theme *thm = theme();
	TTF_Font *fh = ui_font(UI_F_LABEL), *fm = ui_font(UI_F_MENU), *fs = ui_font(UI_F_META);
	const int pad = DS_MENU_PAD, line_head = ui_font_line(UI_F_LABEL);
	static ds_confirm_lay l;
	bool posed;
	int i, cx, y;

	ds_confirm_layout(c, screen_w, screen_h, top, avail, &l);
	posed = ds_panel_open(r, &l.panel, CFG_NO_COLOR, pose, pass);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	cx = l.panel.x + l.panel.w / 2;

	/* The heading, its ink centered in its band as every menu's is
	 * (src/menu_panel.c), over the rule in **edge** */
	{
		int asc = fh ? TTF_FontAscent(fh) : line_head;
		int cap = fh ? ui_cap_height(fh) : asc;
		int block = cap + (l.head_lines - 1) * line_head;
		int hy = l.panel.y + UI_PANEL_BORDER + (l.head_h - UI_PANEL_BORDER - block) / 2 - (asc - cap);

		if (c->icon) {
			int wide = 0;

			for (i = 0; i < l.head_lines; i++) {
				const int w = ui_text_width(fh, l.head[i]);
				if (w > wide) wide = w;
			}
			c->icon(r, cx - (wide + 88) / 2 + 32, l.panel.y + l.head_h / 2);
		}
		for (i = 0; i < l.head_lines; i++)
			ui_text(r, fh, l.head[i], cx + (c->icon ? 44 : 0), hy + i * line_head, 0, UI_TEXT_SOFT);
		if (l.head_lines > 1) ui_fit_drawn(c->heading);
		ds_panel_rule(r, l.content_x, l.panel.y + l.head_h, l.content_w, ui_col(thm->edge, 255));
	}

	/* The question, its lines centered in **text-dim**: the answers are
	 * what the eye goes to */
	{
		TTF_Font *f = l.meta ? fs : fm;
		int qy = l.panel.y + l.q_y, off = 0, qh = l.scroll ? l.window : l.nlines * l.step;

		if (l.scroll) {
			off = ui_pingpong(l.nlines * l.step - l.window, c->phase);
			SDL_RenderSetClipRect(r, &(SDL_Rect){ l.panel.x, qy, l.panel.w, l.window });
		}
		for (i = 0; i < l.nlines; i++)
			ui_text(r, f, l.lines[i], cx, ui_cap_y(f, qy - off + i * l.step + l.step / 2), 0, UI_TEXT_DIM);
		if (l.scroll) SDL_RenderSetClipRect(r, NULL);
		/* drawn in lines, so said whole to the host's check */
		if (!l.scroll && l.nlines > 1) ui_fit_drawn(c->text);
		y = qy + qh;
		/* What it asks for: its rows from the content's left, under the
		 * question and a gap */
		if (l.rows_h) {
			const int nrows = c->nrows < DS_CONFIRM_ROWS ? c->nrows : DS_CONFIRM_ROWS;
			const int wy = l.panel.y + l.rows_y + (l.nlines > 0 ? DS_CONFIRM_ASK_GAP : 0);
			int ry = wy;

			/* The window's whole rows, and the sentence when it is one
			 * of them; the more marks while there is more either way */
			for (i = l.rows_from; i < l.rows_to; i++) {
				if (i < nrows)
					ds_ask_row_draw(r, &c->rows[i], l.content_x, ry, l.content_w, DS_CONFIRM_ASK_ROW, DS_CONFIRM_ASK_ART);
				else
					ds_ask_note_draw(r, c->note, l.content_x, ry, l.content_w);
				ry += item_h(&l, i, c->nrows);
			}
			if (l.rows_from > 0) ds_more(r, (float)cx, (float)(wy - DS_MORE_H - 4), true, UI_TEXT_DIM);
			if (l.rows_from < l.rows_most) ds_more(r, (float)cx, (float)(wy + l.rows_win + 4), false, UI_TEXT_DIM);
			y += l.rows_h;
		}
		if (l.rule) ds_panel_rule(r, l.content_x, y + (pad / 2 - DS_RULE) / 2, l.content_w,
		                          ui_col(thm->edge, 255));
	}

	/* The answers, their fill gliding between them */
	{
		const ds_answers answers = { { c->answer[0], c->answer[1] }, { c->mark[0], c->mark[1] }, c->fill, false,
		                             c->sel, c->pressed, c->press, c->more, ds_confirm_reads_on(&l, l.rows_from) };
		const ds_answers_lay al = { { l.ans[0], l.ans[1] }, l.side, l.small, l.whole, 0 };

		ds_answers_draw(r, &answers, &al);
	}
	ds_panel_close(&l.panel, pose, posed, pass);
}
