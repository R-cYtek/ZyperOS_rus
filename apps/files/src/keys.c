/* SPDX-License-Identifier: MIT */
/* keys.c: what each button does on each screen.
 *
 * Every press is answered: it moves, opens or does something, with the
 * system's sound for it, or it says with the deny sound that nothing here
 * takes it. Up, Down, L1 and R1 in a list are the system's own moves
 * (zy_scroll_press): a press goes round the ends, a held direction stops at
 * the end with the edge sound. */
#include "files.h"

#include <SDL.h>

#include <ctype.h>
#include <string.h>

#define NONE ((zy_sound_id)-1)
/* A held button repeats after this long, and then this often, as the
 * system's keyboard repeats one */
#define HOLD_MS   300
#define REPEAT_MS 90

static bool is_way(zy_button_id b)
{
	return b == ZY_UP || b == ZY_DOWN || b == ZY_LEFT || b == ZY_RIGHT || b == ZY_L1 || b == ZY_R1;
}

/* ---- The panels ---- */

static zy_sound_id panel_key(files *f, zy_button_id b, bool again)
{
	prow rows[8];
	const int n = panel_rows(f, rows);
	const prow *r;

	if (f->prow >= n) f->prow = n - 1;
	r = &rows[f->prow];
	if (b == ZY_UP || b == ZY_DOWN) {
		const int to = f->prow + (b == ZY_UP ? -1 : 1);

		/* Round the ends on a press, and no further when held */
		if (to < 0 || to >= n) {
			if (again) return NONE;
			f->prow = (to + n) % n;
		} else {
			f->prow = to;
		}
		return ZY_SOUND_MOVE;
	}
	if (again) return NONE;
	/* START closes the Options it opened, the list's and the editor's */
	if (b == ZY_B || (b == ZY_START && f->panel != P_SORT)) {
		if (f->panel == P_SORT) {
			f->panel = P_OPTS;
			f->prow = 2;
		} else {
			f->panel = P_NONE;
		}
		return ZY_SOUND_BACK;
	}
	if ((b == ZY_LEFT || b == ZY_RIGHT) && !strcmp(r->id, "sort")) {
		f->sort = (f->sort + (b == ZY_LEFT ? SORTS - 1 : 1)) % SORTS;
		f->scroll.cursor = f->scroll.top = 0;
		files_list(f, NULL);
		files_save(f);
		return ZY_SOUND_MOVE;
	}
	if ((b == ZY_LEFT || b == ZY_RIGHT || b == ZY_A) && !strcmp(r->id, "hidden")) {
		char keep[NAME_ROOM];

		/* The cursor stays on its item where that is still shown */
		snprintf(keep, sizeof keep, "%s", files_cursor(f));
		f->hidden = !f->hidden;
		files_list(f, keep);
		files_save(f);
		return ZY_SOUND_MOVE;
	}
	if (b != ZY_A) return NONE;
	if (r->dead) return ZY_SOUND_DENY;
	return panel_take(f, r);
}

/* ---- The cards page ---- */

static zy_sound_id places_key(files *f, zy_button_id b, bool again)
{
	const int n = files_cards(f);

	if (b == ZY_LEFT || b == ZY_RIGHT || b == ZY_UP || b == ZY_DOWN) {
		const int to = f->pc + (b == ZY_LEFT || b == ZY_UP ? -1 : 1);

		if (to < 0 || to >= n) {
			if (again) return NONE;
			f->pc = (to + n) % n;
		} else {
			f->pc = to;
		}
		return ZY_SOUND_MOVE;
	}
	if (again) return NONE;
	if (b == ZY_A) {
		memset(&f->at, 0, sizeof f->at);
		f->at.card = f->pc;
		f->at.zip = -1;
		f->view = V_LIST;
		f->scroll.cursor = f->scroll.top = 0;
		files_list(f, NULL);
		return ZY_SOUND_ACCEPT;
	}
	if (b == ZY_Y && f->carrying) {
		carry_drop(f);
		files_pop(f, W(f, "say.nothing"));
		return ZY_SOUND_BACK;
	}
	return b == ZY_B ? files_out(f) : NONE;
}

/* ---- The pages over the list ---- */

static zy_sound_id details_for(files *f, const entry *e)
{
	picked_set(f, &f->target, e);
	if (!f->target.n) return ZY_SOUND_DENY;
	/* The system's panel, over this frame's picture: it sounds itself */
	f->modal = M_DETAILS;
	return NONE;
}

static zy_sound_id info_key(files *f, zy_button_id b, bool again)
{
	const entry *e = &f->info.e;

	if (again) return NONE;
	if (b == ZY_B) {
		info_close(f);
		return files_back(f);
	}
	if (b == ZY_A) return files_open_entry(f, e);
	if (b == ZY_X) return details_for(f, e);
	return NONE;
}

static zy_sound_id text_key(files *f, zy_button_id b, bool again)
{
	/* A page is the lines the screen shows (pages.c says how many) */
	const int rows = f->text.rows > 0 ? f->text.rows : 1;
	const int most = f->text.n > rows ? f->text.n - rows : 0, was = f->text.at;
	int by = b == ZY_UP ? -1 : b == ZY_DOWN ? 1 : b == ZY_L1 ? -rows : b == ZY_R1 ? rows : 0;

	if (!by) {
		if (again) return NONE;
		if (b == ZY_B) {
			text_close(f);
			return files_back(f);
		}
		if (b == ZY_X) return details_for(f, &f->text.e);
		/* A edits, where the file is one the editor takes */
		if (b == ZY_A && editor_can(f)) return editor_open(f);
		return NONE;
	}
	f->text.at += by;
	if (f->text.at < 0) f->text.at = 0;
	if (f->text.at > most) f->text.at = most;
	if (f->text.at != was) {
		f->edged = false;
		return ZY_SOUND_MOVE;
	}
	/* The end says so once, however long the button is held */
	if (again && f->edged) return NONE;
	f->edged = true;
	return ZY_SOUND_EDGE;
}

/* The text editor: the cursor on a line of the file */
static zy_sound_id edit_key(files *f, zy_button_id b, bool again)
{
	const int rows = f->ed.rows > 0 ? f->ed.rows : 1;

	switch (b) {
	case ZY_UP: return editor_step(f, -1, false, again);
	case ZY_DOWN: return editor_step(f, 1, false, again);
	case ZY_L1: return editor_step(f, -rows, true, again);
	case ZY_R1: return editor_step(f, rows, true, again);
	default: break;
	}
	if (again) {
		/* Held, Left and Right go on from match to match */
		if ((b == ZY_LEFT || b == ZY_RIGHT) && editor_hits(f) > 1) return editor_match(f, b == ZY_LEFT ? -1 : 1);
		return NONE;
	}
	switch (b) {
	case ZY_L2: return editor_step(f, -f->ed.doc->n, true, false);
	case ZY_R2: return editor_step(f, f->ed.doc->n, true, false);
	case ZY_LEFT: return editor_match(f, -1);
	case ZY_RIGHT: return editor_match(f, 1);
	case ZY_A: return editor_change(f);
	case ZY_B: return editor_leave(f);
	case ZY_X:
		/* The system's panel, over this frame's picture: it sounds itself */
		f->modal = M_EDIT_DETAILS;
		return NONE;
	case ZY_Y:
		/* While Find's matches are marked, the foot has no Undo to name */
		return f->ed.find[0] ? NONE : editor_undo(f);
	case ZY_START:
		f->panel = P_EDIT;
		f->prow = 0;
		return ZY_SOUND_ACCEPT;
	default:
		return NONE;
	}
}

/* How far a zoomed picture moves a press, and how far it can go: until
 * its edge is at the screen's */
#define PAN 128

static void pic_reach(files *f, int *rx, int *ry)
{
	const zy_screen *s = zy_screen_of(f->app);
	int iw = 4, ih = 3, w, h;

	if (f->pic.image) zy_image_size(f->pic.image, &iw, &ih);
	w = s->units_w;
	h = w * ih / (iw ? iw : 1);
	if (h > s->units_h) {
		h = s->units_h;
		w = h * iw / (ih ? ih : 1);
	}
	*rx = w * f->pic.zoom > s->units_w ? (w * f->pic.zoom - s->units_w) / 2 : 0;
	*ry = h * f->pic.zoom > s->units_h ? (h * f->pic.zoom - s->units_h) / 2 : 0;
}

static zy_sound_id pic_key(files *f, zy_button_id b, bool again)
{
	viewing *p = &f->pic;
	const bool rested = zy_time(f->app) - p->touched > 2000;
	const int dx = b == ZY_LEFT ? 1 : b == ZY_RIGHT ? -1 : 0, dy = b == ZY_UP ? 1 : b == ZY_DOWN ? -1 : 0;
	int rx, ry, x, y, to;

	/* Any press brings the name's card back */
	p->touched = zy_time(f->app);
	if (!dx && !dy) {
		if (again) return NONE;
		if (b == ZY_B) {
			pic_close(f);
			return files_back(f);
		}
		if (b == ZY_X) return details_for(f, &p->list.e[p->i]);
		if (b == ZY_A && p->image) {
			p->zoom = p->zoom > 1 ? 1 : 2;
			p->x = p->y = 0;
			return ZY_SOUND_ACCEPT;
		}
		return b == ZY_A ? ZY_SOUND_DENY : NONE;
	}
	if (p->zoom > 1) {
		pic_reach(f, &rx, &ry);
		x = p->x + dx * PAN;
		y = p->y + dy * PAN;
		x = x > rx ? rx : x < -rx ? -rx : x;
		y = y > ry ? ry : y < -ry ? -ry : y;
		if (x == p->x && y == p->y) return again ? NONE : ZY_SOUND_EDGE;
		p->x = x;
		p->y = y;
		return ZY_SOUND_MOVE;
	}
	if (!dx) return rested ? ZY_SOUND_MOVE : NONE;
	to = p->i - dx;
	if (to < 0 || to >= p->list.n) return again ? NONE : ZY_SOUND_EDGE;
	p->i = to;
	pic_show(f);
	p->slide = -dx;
	p->slide_ms = zy_time(f->app);
	return ZY_SOUND_MOVE;
}

/* ---- The list ---- */

/* The first letter a name is filed under, folders before files */
static int letter_of(const entry *e)
{
	return (e->folder ? 0 : 256) + toupper((unsigned char)e->name[0]);
}

static zy_sound_id list_step(files *f, const zy_event *ev)
{
	const int was = f->scroll.cursor;

	if (!f->list.n) return ZY_SOUND_EDGE;
	zy_scroll_press(f->app, &f->scroll, ev);
	f->edged = false;
	if (f->scroll.cursor == was) return ZY_SOUND_EDGE;
	f->moved_ms = zy_time(f->app);
	return ZY_SOUND_MOVE;
}

static zy_sound_id list_letter(files *f, zy_button_id b, bool again)
{
	const entries *l = &f->list;
	const int n = l->n, d = b == ZY_LEFT ? -1 : 1;
	int i = f->scroll.cursor, key;

	if (!n) return ZY_SOUND_EDGE;
	key = letter_of(&l->e[i]);
	while (i + d >= 0 && i + d < n && letter_of(&l->e[i]) == key) i += d;
	if (letter_of(&l->e[i]) == key) {
		/* No other letter that way: round the end on a press */
		if (again) return NONE;
		i = d < 0 ? n - 1 : 0;
	}
	if (d < 0) {
		/* To the first of the letter before */
		key = letter_of(&l->e[i]);
		while (i > 0 && letter_of(&l->e[i - 1]) == key) i--;
	}
	if (i == f->scroll.cursor) return ZY_SOUND_EDGE;
	f->scroll.cursor = i;
	zy_scroll_hold(f->app, &f->scroll);
	f->moved_ms = zy_time(f->app);
	return ZY_SOUND_MOVE;
}

static zy_sound_id list_key(files *f, const zy_event *ev, bool again)
{
	const zy_button_id b = ev->button;
	entry *e = f->list.n ? &f->list.e[f->scroll.cursor] : NULL;

	if (b == ZY_UP || b == ZY_DOWN || b == ZY_L1 || b == ZY_R1) return again ? NONE : list_step(f, ev);
	if (b == ZY_LEFT || b == ZY_RIGHT) {
		/* A letter where the list is in the names' order; a page elsewhere */
		if (f->sort != SORT_NAME || f->view == V_SEARCH) {
			zy_event page = *ev;

			if (again) return NONE;
			page.button = b == ZY_LEFT ? ZY_L1 : ZY_R1;
			return list_step(f, &page);
		}
		return list_letter(f, b, again);
	}
	if (again) return NONE;
	if (f->view == V_SEARCH) {
		if (b == ZY_B) {
			files_search_end(f);
			return ZY_SOUND_BACK;
		}
		if (b == ZY_A && e) {
			files_show_found(f);
			return ZY_SOUND_ACCEPT;
		}
		/* Details for the result, as its own folder's list has them */
		if (b == ZY_X && e && !f->carrying) {
			files_at_found(f, e);
			return details_for(f, e);
		}
		return b == ZY_A ? ZY_SOUND_DENY : NONE;
	}
	switch (b) {
	case ZY_A:
		if (!e || (f->carrying && !e->folder)) return ZY_SOUND_DENY;
		return files_open_entry(f, e);
	case ZY_B:
		if (f->nsel) {
			for (int i = 0; i < f->list.n; i++) f->list.e[i].sel = false;
			f->nsel = 0;
			return ZY_SOUND_BACK;
		}
		return files_up(f);
	case ZY_START:
		/* What is carried is put down here; Options waits until the
		 * hands are free */
		if (f->carrying) return carry_put(f);
		f->panel = P_OPTS;
		f->prow = 0;
		return ZY_SOUND_ACCEPT;
	case ZY_Y:
		if (f->carrying) {
			carry_drop(f);
			files_pop(f, W(f, "say.nothing"));
			return ZY_SOUND_BACK;
		}
		if (!e) return ZY_SOUND_DENY;
		e->sel = !e->sel;
		f->nsel += e->sel ? 1 : -1;
		/* On to the next, so a run of them is a run of presses */
		if (f->scroll.cursor < f->list.n - 1) {
			f->scroll.cursor++;
			zy_scroll_hold(f->app, &f->scroll);
			f->moved_ms = zy_time(f->app);
		}
		return ZY_SOUND_ACCEPT;
	case ZY_X:
		/* Details, and nothing else: none of its rows could be taken
		 * with something carried */
		if (!e || f->carrying) return ZY_SOUND_DENY;
		return details_for(f, NULL);
	default:
		return NONE;
	}
}

/* ---- Every press ---- */

static zy_sound_id press_on(files *f, const zy_event *ev, bool again)
{
	const zy_button_id b = ev->button;

	if (f->job) {
		/* A job runs: B asks whether to stop it, and nothing else is heard */
		if (b == ZY_B && !again && f->job->started && !f->job->asked_stop) {
			f->modal = M_STOP;
			return ZY_SOUND_ACCEPT;
		}
		return NONE;
	}
	if (f->panel != P_NONE) return panel_key(f, b, again);
	switch (f->view) {
	case V_PLACES: return places_key(f, b, again);
	case V_INFO: return info_key(f, b, again);
	case V_TEXT: return text_key(f, b, again);
	case V_EDIT: return edit_key(f, b, again);
	case V_PIC: return pic_key(f, b, again);
	default: return list_key(f, ev, again);
	}
}

/* X, Y and START are asked of every page: one that has nothing for them says
 * no. What opened a panel of the system's has its sound from that. */
static zy_sound_id press(files *f, const zy_event *ev, bool again)
{
	const zy_sound_id sound = press_on(f, ev, again);
	const zy_button_id b = ev->button;

	if (sound == NONE && f->modal == M_NONE && (b == ZY_X || b == ZY_Y || b == ZY_START)) return ZY_SOUND_DENY;
	return sound;
}

void keys_event(files *f, const zy_event *ev)
{
	const bool in_list = (f->view == V_LIST || f->view == V_SEARCH) && f->panel == P_NONE && !f->job;

	if (ev->type == ZY_EV_UP) {
		if (f->held.button == (int)ev->button + 1) f->held.button = 0;
		/* The list's own hold ends with its button */
		zy_scroll_press(f->app, &f->scroll, ev);
		return;
	}
	/* What repeats while held: a direction, but in a list Up, Down, L1 and
	 * R1, which the list repeats itself */
	f->held.button = 0;
	if (is_way(ev->button) && !(in_list && ev->button != ZY_LEFT && ev->button != ZY_RIGHT)) {
		f->held.button = (int)ev->button + 1;
		f->held.since = f->held.last = zy_time(f->app);
	}
	f->edged = false;
	f->sounded = (int)press(f, ev, false);
	files_sound(f, f->sounded);
}

void keys_tick(files *f)
{
	const bool in_list = (f->view == V_LIST || f->view == V_SEARCH) && f->panel == P_NONE && !f->job;
	const Uint32 now = zy_time(f->app);

	if (in_list) {
		const int was = f->scroll.cursor, held = f->scroll.held;

		if (zy_scroll_hold(f->app, &f->scroll) && f->scroll.cursor != was) {
			files_sound(f, ZY_SOUND_MOVE);
			f->moved_ms = now;
		} else if (held && f->scroll.held && !f->edged && now - f->scroll.since >= HOLD_MS &&
		           now - f->moved_ms >= REPEAT_MS &&
		           (f->scroll.cursor == 0 || f->scroll.cursor == f->list.n - 1)) {
			/* Held against the end: said once */
			const zy_button_id b = (zy_button_id)(f->scroll.held - 1);
			const bool up = b == ZY_UP || b == ZY_L1;

			if ((up && f->scroll.cursor == 0) || (!up && f->scroll.cursor == f->list.n - 1)) {
				f->edged = true;
				files_sound(f, ZY_SOUND_EDGE);
			}
		}
	}
	if (f->held.button) {
		const zy_button_id b = (zy_button_id)(f->held.button - 1);
		zy_event ev = { .type = ZY_EV_DOWN, .button = b };

		if (!zy_button(f->app, b)) {
			f->held.button = 0;
		} else if (now - f->held.since >= HOLD_MS && now - f->held.last >= REPEAT_MS) {
			f->held.last = now;
			files_sound(f, press(f, &ev, true));
		}
	}
}
