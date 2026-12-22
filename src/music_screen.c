/* SPDX-License-Identifier: GPL-3.0-only */
/* MP4's music pages (DESIGN.md 11.86, my picks in the Music Player lab,
 * 2026-12-22): the Library, the artists, an artist, the songs, and an
 * album's page.
 *
 * MP4 opened on its shelf of albums, and an album was the only way to a
 * song. With a card of many albums that is a long row of covers, and a
 * song whose album is not remembered is not found at all. So music has a
 * first page, as a music player has: a short list of what there is to browse
 * by, with a picture of each beside it. The shelf is still there, as Albums.
 *
 * Every page is a list on the ground (src/ds/rows.h), run from here the way
 * MP4's other screens are: a function with its own loop, pushed by a call
 * and popped by a return, how it was left told to the page under it
 * (mp4_exit). What a page shows is src/mp4songs.h's, built from the card's
 * folders and the music index, and built again when either is read again.
 * No page waits for the index: a song it does not have yet is its file's
 * name.
 *
 * The keys, on every page: A opens or plays, B goes back, L1 and R1 jump a
 * letter in a list by name and a page elsewhere, SELECT opens Now Playing
 * while something plays or is paused, MENU is MP4's menu, SELECT with START
 * locks. */
#include "music_screen.h"

#include "app.h"
#include "aout_route.h"   /* mp4_screen_poll */
#include "design.h"
#include "ds/glyph.h"
#include "ds/layout.h"
#include "ds/rows.h"
#include "games.h"          /* games_frame: the shelf's line and keys */
#include "home.h"
#include "i18n.h"
#include "keyhints_draw.h"
#include "listbox.h"        /* gl_boxes_for: the List view's column and its media's box */
#include "mp4_screen.h"
#include "mp4c.h"
#include "mp4idx.h"
#include "mp4songs.h"
#include "mp4thumb.h"
#include "nowplaying_screen.h"
#include "panel.h"
#include "platform.h"
#include "theme.h"
#include "ui.h"
#include "uisound.h"
#include "usbdrive_screen.h"
#include "zyperdraw.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A cover's pixels: a row's (DS_ROWS_THUMB units, on any panel), a quarter
 * of the Library's picture, and a page's whole cover */
#define THUMB_PX  96
#define QUAD_PX   256
#define COVER_PX  512

/* ---- the model ------------------------------------------------------------ */

static ms_lib   g_ms;
static bool     g_ms_ok;
static unsigned g_ms_lib, g_ms_idx;

/* MP4's music as the pages browse it, built again when the library or the
 * index was read again; NULL with no memory */
static const ms_lib *music(void)
{
	if (g_ms_ok && g_ms_lib == g_mp4_gen && g_ms_idx == mp4idx_gen()) return &g_ms;
	if (g_ms_ok) ms_free(&g_ms);
	g_ms_ok = ms_build(&g_mp4, mp4idx_get(), &g_ms);
	g_ms_lib = g_mp4_gen;
	g_ms_idx = mp4idx_gen();
	return g_ms_ok ? &g_ms : NULL;
}

static bool loaded(void)
{
	const mu_now *mn = mp4c_now();

	return mn->state == MU_PLAYING || mn->state == MU_PAUSED;
}

/* How long something plays, as words: "36 min", "6 h 12 min"; "" for 0 */
static void length_words(int ms, char *out, size_t n)
{
	int min = (ms + 30000) / 60000;

	out[0] = '\0';
	if (ms <= 0) return;
	if (min >= 60) snprintf(out, n, T(S_MP4_LEN_H_MIN), min / 60, min % 60);
	else           snprintf(out, n, T(S_MP4_LEN_MIN), min < 1 ? 1 : min);
}

/* ---- a page ------------------------------------------------------------------ */

static app *g_lead_app;     /* the page that is drawing, for a row's cover */
static int  g_shot_row = -1; /* a shot's page: one frame, the cursor here */

typedef struct mpage mpage;
struct mpage {
	void *ctx;
	char  heading[300];
	/* The list: how many rows there are, built again each pass (a library
	 * read again, Now Playing's row coming and going) */
	int  (*count)(mpage *p);
	const char *(*name_of)(void *ctx, int i);
	const char *(*end_of)(void *ctx, int i);
	void (*lead)(void *ctx, SDL_Renderer *r, int i, SDL_Rect box, bool focus, SDL_Color ink);
	int  (*mark_of)(void *ctx, int i);
	/* Where the list stands on this canvas, and what stands beside it */
	void (*layout)(mpage *p, const shelf_frame *sf, const gl_boxes *b);
	void (*side)(app *a, mpage *p, const shelf_frame *sf, const gl_boxes *b, uint32_t *wait);
	/* The foot's keys, without SELECT's, which the runner adds */
	int  (*hints)(mpage *p, key_hint *h);
	/* A pressed on the focused row. True to leave the page, `how` said. */
	bool (*accept)(app *a, mpage *p, mp4_exit *how);
	/* The name row i is filed under, for L1 and R1; NULL: they page */
	const char *(*letter_of)(void *ctx, int i);
	SDL_Rect col;
	int rows, row_h, lead_w;
	int n, cursor;
	app *a;
	ds_rows_motion m;
};

/* After Now Playing or MP4's menu: whether the page under them is done too.
 * SELECT on Now Playing closes Now Playing alone (it was opened from a
 * page, and the page is still what was being looked at); the power button,
 * and a menu that ended what MP4 was opened over, close all of MP4. */
static bool after(app *a, mp4_exit got, mp4_exit *how)
{
	if (got == MP4_REBUILT) { *how = MP4_REBUILT; return true; }
	if (got == MP4_CLOSE && (g_mp4_gone || !a->running)) { *how = MP4_CLOSE; return true; }
	return false;
}

static void page_draw(app *a, mpage *p, uint32_t now, uint32_t *wait)
{
	SDL_Renderer *r = a->r;
	const shelf_frame sf = games_frame();
	const gl_boxes b = gl_boxes_for(sf.sys, ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H);
	TTF_Font *meta = page_font(PAGE_META), *chrome = page_font(PAGE_CHROME);
	const int sys_cy = sf.sys.y + sf.sys.h / 2;
	char count[40], fit[LB_LINE];
	key_hint h[KEYHINTS_MAX];
	uint32_t w;
	unsigned corner;
	int nh, cw;

	SDL_SetRenderDrawColor(r, UI_BG_R, UI_BG_G, UI_BG_B, 255);
	SDL_RenderClear(r);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	/* The shelf's wash along the foot, as Now Playing has it */
	ui_lift(r, &(SDL_Rect){ 0, ZYPEROS_SCREEN_H - sf.keys.h * 6, ZYPEROS_SCREEN_W, sf.keys.h * 12 },
	        ZYPEROS_ACCENT, UI_LIFT_WASH);

	p->layout(p, &sf, &b);
	/* The heading and the place, as the List view has them */
	snprintf(count, sizeof count, "%d / %d", p->n ? p->cursor + 1 : 0, p->n);
	cw = ui_text_tabular_width(chrome, count);
	ui_fit_text(meta, p->heading, fit, sizeof fit, sf.sys.w - cw - DS_HINTS_GAP);
	ui_text(r, meta, fit, sf.sys.x, ui_cap_y(meta, sys_cy), -1, UI_TEXT_SOFT);
	ui_text_tabular(r, chrome, count, sf.sys.x + sf.sys.w, ui_cap_y(chrome, sys_cy), 1, UI_TEXT_DIM);

	w = ds_rows_draw(&p->m, r, &(ds_rows){
		.col = p->col, .rows = p->rows, .row_h = p->row_h, .count = p->n, .cursor = p->cursor,
		.every = in_held_every(&a->in), .name_of = p->name_of, .end_of = p->end_of,
		.lead = p->lead, .lead_w = p->lead_w, .mark_of = p->mark_of,
	}, p->ctx, now, mq_phase(MQ_ROWS, p->cursor, p->n));
	if (w < *wait) *wait = w;
	if (p->side) p->side(a, p, &sf, &b, wait);

	nh = p->hints ? p->hints(p, h) : 0;
	if (loaded() && nh < KEYHINTS_MAX) h[nh++] = (key_hint){ "SELECT", T(S_MP4_LIB_NOW) };
	nh = keyhints_one_row(h, nh, sf.keys.w, KEYHINTS_GAP_SPREAD, keyhints_width, NULL);
	keyhints_draw(r, h, nh, sf.keys.x, sf.keys.x + sf.keys.w, sf.keys.y + sf.keys.h / 2, KEYHINTS_SPREAD,
	              true, 255);
	corner = draw_topbar(r, theme_index(), UI_TEXT_SOFT, *wait <= 50);
	if (corner < *wait) *wait = corner;
}

/* L1 or R1 in a list by name: to the first row of the letter before, or of
 * the next one. The row it lands on, or -1 at an end. */
static int letter_jump(mpage *p, int dir)
{
	char at[5], c[5];
	int i = p->cursor;

	ms_initial(p->letter_of(p->ctx, i), at);
	if (dir > 0) {
		for (i++; i < p->n; i++) {
			ms_initial(p->letter_of(p->ctx, i), c);
			if (strcmp(c, at)) return i;
		}
		return -1;
	}
	/* Back: this letter's first row, or from there the letter before's */
	for (; i > 0; i--) {
		ms_initial(p->letter_of(p->ctx, i - 1), c);
		if (strcmp(c, at)) break;
	}
	if (i < p->cursor) return i;
	if (i == 0) return -1;
	ms_initial(p->letter_of(p->ctx, i - 1), at);
	for (i--; i > 0; i--) {
		ms_initial(p->letter_of(p->ctx, i - 1), c);
		if (strcmp(c, at)) break;
	}
	return i;
}

static mp4_exit page_run(app *a, mpage *p)
{
	mp4_exit how = MP4_BACK;
	unsigned gen = g_mp4_gen, due = 0, drawn_state = 0;
	bool dirty = true;

	p->a = a;
	g_lead_app = a;
	if (g_shot_row >= 0) {
		/* A shot: the page as it stands, once, with nothing read */
		uint32_t wait = UINT32_MAX;

		p->n = p->count(p);
		p->cursor = g_shot_row < p->n ? g_shot_row : p->n ? p->n - 1 : 0;
		page_draw(a, p, plat_now_ms(), &wait);
		return MP4_BACK;
	}
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	mp4_input_reset();
	mq_reset(MQ_ROWS);

	while (!want_quit && a->running) {
		const mu_now *mn;
		unsigned state, now;
		int was = p->cursor, k;
		mp4_exit got;

		mp4_screen_poll();
		if (cover_answers()) dirty = true;
		if (mp4thumb_landed()) dirty = true;
		/* The library read again under the page: what it lists is gone */
		if (gen != g_mp4_gen) { how = MP4_REBUILT; break; }
		p->n = p->count(p);
		if (p->cursor >= p->n) p->cursor = p->n ? p->n - 1 : 0;
		mn = mp4c_now();
		state = (unsigned)mn->state * 4096u + (unsigned)mn->index + mp4idx_gen() * 65536u;
		if (state != drawn_state) { drawn_state = state; dirty = true; }

		mp4_input(a);
		if (a->in.quit_requested) { a->running = false; break; }
		if (usb_questions(a)) {
			plat_input_flush();
			memset(&a->in, 0, sizeof a->in);
			mp4_input_reset();
			dirty = true;
			continue;
		}
		if (a->in.pressed[IN_POWER] || idle_due(a)) { mp4_power(a); how = MP4_CLOSE; break; }

		if (p->n > 0) {
			if (in_repeat(&a->in, IN_UP))   p->cursor = list_step_heard(a, IN_UP, p->n, p->cursor);
			if (in_repeat(&a->in, IN_DOWN)) p->cursor = list_step_heard(a, IN_DOWN, p->n, p->cursor);
			for (k = 0; k < 2; k++) {
				const in_button b = k ? IN_R1 : IN_L1;
				int to;

				if (!in_repeat(&a->in, b)) continue;
				if (p->letter_of) to = letter_jump(p, k ? 1 : -1);
				else {
					to = p->cursor + (k ? p->rows : -p->rows);
					if (to < 0) to = 0;
					if (to >= p->n) to = p->n - 1;
					if (to == p->cursor) to = -1;
				}
				if (to < 0) { uisound_play(DS_SOUND_EDGE); continue; }
				p->cursor = to;
				moved_sound(a, b);
			}
		}
		if (mp4_keys_chord(a)) {
			mp4_locked(a);
			if (!a->running || g_mp4_gone) { how = MP4_CLOSE; break; }
			dirty = true;
			continue;
		}
		if (a->in.pressed[IN_BACK]) { uisound_play(DS_SOUND_BACK); break; }
		if (mp4_select()) {
			/* SELECT: Now Playing, while there is one */
			if (!loaded()) { uisound_play(DS_SOUND_DENY); continue; }
			uisound_play(DS_SOUND_ACCEPT);
			got = mp4_now_screen(a);
			if (after(a, got, &how)) break;
			mp4_input_reset();
			dirty = true;
			continue;
		}
		if (a->in.pressed[IN_MENU]) {
			got = mp4_menu(a);
			if (got == MP4_CLOSE) { how = MP4_CLOSE; break; }
			if (after(a, got, &how)) break;
			mp4_input_reset();
			dirty = true;
			continue;
		}
		if (a->in.pressed[IN_ACCEPT]) {
			if (p->n == 0 || !p->accept) { uisound_play(DS_SOUND_DENY); continue; }
			uisound_play(DS_SOUND_ACCEPT);
			if (p->accept(a, p, &how)) break;
			plat_input_flush();
			memset(&a->in, 0, sizeof a->in);
			mp4_input_reset();
			dirty = true;
			continue;
		}
		if (p->cursor != was || a->in.presses > 0) dirty = true;

		now = plat_now_ms();
		if (tick_theme(a)) dirty = true;
		if (dirty || now >= due) {
			uint32_t wait = UINT32_MAX;

			page_draw(a, p, now, &wait);
			plat_draw_osd(a->r);
			plat_present();
			due = now + (wait < 1000 ? wait : 1000);
			dirty = false;
		}
		ui_frame_rest(8);
	}
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	return how;
}

/* ---- what the pages share ----------------------------------------------------- */

/* A cover in `box`, or the box's own ground while the cover is not in */
static void cover_in(app *a, int al, int px, SDL_Rect box)
{
	SDL_Texture *t = mp4thumb(a, al, px);

	if (t) SDL_RenderCopy(a->r, t, NULL, &box);
	else   ui_round_rect(a->r, &box, DS_RELATED, ui_col(theme()->track, 255));
}

/* A row's picture: a cover DS_ROWS_THUMB square, in the row's middle */
static SDL_Rect thumb_box(SDL_Rect box)
{
	return (SDL_Rect){ box.x, box.y + (box.h - DS_ROWS_THUMB) / 2, DS_ROWS_THUMB, DS_ROWS_THUMB };
}

/* A row's mark in the same place: a tile of **raised** with the mark on it */
static void thumb_mark(SDL_Renderer *r, SDL_Rect box, ui_glyph g, bool focus)
{
	SDL_Rect t = thumb_box(box);

	ui_round_rect(r, &t, DS_RELATED, ui_col(theme()->raised, 255));
	ui_glyph_draw(r, g, t.x + t.w / 2, t.y + t.h / 2, DS_HINT_GLYPH,
	              focus ? UI_TEXT : UI_TEXT_SOFT);
}

/* A full-width list: from the page's margins, as many rows as the List
 * view's rows take */
static void layout_wide(mpage *p, const shelf_frame *sf, const gl_boxes *b)
{
	p->col = (SDL_Rect){ sf->sys.x, b->list.y, sf->sys.w, 0 };
	p->rows = b->media.h / p->row_h;
}

/* Play the songs of `m` listed in `songs` from `start`, unless that song
 * plays already; then Now Playing, and how the page goes on */
static bool play_songs(app *a, const ms_lib *m, const int *songs, int n, int start, const char *artist,
                       const char *album, mp4_exit *how)
{
	const char **paths;
	const char *want;
	mp4_exit got;
	int i;

	if (n <= 0 || start < 0 || start >= n) return false;
	want = g_mp4.tracks[m->songs[songs[start]].track].path;
	if (!loaded() || strcmp(mp4c_path(), want)) {
		if (!(paths = calloc((size_t)n, sizeof *paths))) return false;
		for (i = 0; i < n; i++) paths[i] = g_mp4.tracks[m->songs[songs[i]].track].path;
		mp4_play(paths, n, start, 0, false, 1.0, artist, album);
		free(paths);
	}
	got = mp4_now_screen(a);
	return after(a, got, how);
}

static int song_mark(const ms_lib *m, int song)
{
	return loaded() && !strcmp(mp4c_path(), g_mp4.tracks[m->songs[song].track].path) ? UI_GLYPH_PLAY : -1;
}

/* ---- an album, or any list of songs --------------------------------------------- */

typedef struct {
	int   album;            /* the album, or -1 for a list of songs (an artist's) */
	int   artist;           /* that list's artist */
	int  *songs;            /* the list's songs, the page's own */
	int   n;
	char  name[160], by[160], facts[160];
	char  end[24], no[16];
} album_ctx;

static const int *album_songs(album_ctx *c, int *n)
{
	const ms_lib *m = music();

	if (!m) { *n = 0; return NULL; }
	if (c->album < 0) { *n = c->n; return c->songs; }
	*n = m->albums[c->album].n;
	return &m->order[m->albums[c->album].first];
}

static int album_count(mpage *p)
{
	int n;

	album_songs(p->ctx, &n);
	return n;
}

static const char *album_name_of(void *ctx, int i)
{
	int n;
	const int *s = album_songs(ctx, &n);

	return s && i < n ? music()->songs[s[i]].title : "";
}

static const char *album_end_of(void *ctx, int i)
{
	album_ctx *c = ctx;
	int n;
	const int *s = album_songs(c, &n);

	c->end[0] = '\0';
	if (s && i < n && music()->songs[s[i]].ms > 0) mmss(c->end, sizeof c->end, music()->songs[s[i]].ms / 1000.0);
	return c->end;
}

static int album_mark_of(void *ctx, int i)
{
	int n;
	const int *s = album_songs(ctx, &n);

	return s && i < n ? song_mark(music(), s[i]) : -1;
}

/* A song's place in the list, at the end of its box */
static void album_lead(void *ctx, SDL_Renderer *r, int i, SDL_Rect box, bool focus, SDL_Color ink)
{
	album_ctx *c = ctx;
	TTF_Font *f = page_font(PAGE_CHROME);
	int n;
	const int *s = album_songs(c, &n);
	int no = s && i < n && c->album >= 0 && music()->songs[s[i]].no > 0 ? music()->songs[s[i]].no : i + 1;

	(void)focus;
	snprintf(c->no, sizeof c->no, "%d", no);
	ink.a = (Uint8)(ink.a * 2 / 3);
	ui_text_tabular(r, f, c->no, box.x + DS_LOOK_LIST_NUM, ui_cap_y(f, box.y + box.h / 2), 1, ink);
}

static void album_layout(mpage *p, const shelf_frame *sf, const gl_boxes *b)
{
	const int x = sf->sys.x + DS_MUSIC_COVER + DS_SECTION + DS_ROWS_PLATE_OUT;

	p->col = (SDL_Rect){ x, b->list.y, sf->sys.x + sf->sys.w - x, 0 };
	p->rows = b->media.h / p->row_h;
}

/* The cover and, under it, the album, who it is by, and its facts */
static void album_side(app *a, mpage *p, const shelf_frame *sf, const gl_boxes *b, uint32_t *wait)
{
	album_ctx *c = p->ctx;
	SDL_Renderer *r = a->r;
	TTF_Font *meta = page_font(PAGE_META), *chrome = page_font(PAGE_CHROME);
	SDL_Rect cov = { sf->sys.x, b->list.y, DS_MUSIC_COVER, DS_MUSIC_COVER };
	const ms_lib *m = music();
	char fit[LB_LINE];
	int y = cov.y + cov.h + DS_RELATED, al = c->album;

	if (al < 0 && m && c->n > 0) al = m->songs[c->songs[0]].album;
	ui_lift(r, &cov, ZYPEROS_ACCENT, UI_LIFT_FOCUS_SMALL);
	if (al >= 0) cover_in(a, al, COVER_PX, cov);
	if (ui_text_width(meta, c->name) > cov.w) {
		unsigned phase = mq_phase(MQ_HEAD, c->album, c->artist), next;

		ui_text_marquee(r, meta, c->name, cov.x, ui_cap_y(meta, y + DS_LINE_META / 2), cov.w, phase, UI_TEXT);
		next = ui_pingpong_wait(ui_text_width(meta, c->name) - cov.w, phase);
		if (next < *wait) *wait = next;
	} else {
		ui_text(r, meta, c->name, cov.x, ui_cap_y(meta, y + DS_LINE_META / 2), -1, UI_TEXT);
	}
	y += DS_LINE_META;
	if (c->by[0]) {
		ui_fit_text(chrome, c->by, fit, sizeof fit, cov.w);
		ui_text(r, chrome, fit, cov.x, ui_cap_y(chrome, y + DS_LINE_CHROME / 2), -1, UI_TEXT_SOFT);
		y += DS_LINE_CHROME;
	}
	ui_fit_text(chrome, c->facts, fit, sizeof fit, cov.w);
	ui_text(r, chrome, fit, cov.x, ui_cap_y(chrome, y + DS_LINE_CHROME / 2), -1, UI_TEXT_DIM);
}

static int album_hints(mpage *p, key_hint *h)
{
	(void)p;
	h[0] = (key_hint){ "A", T(S_MP4_HINT_PLAY) };
	h[1] = (key_hint){ "B", T(S_CONTROLS_BACK) };
	return 2;
}

static bool album_accept(app *a, mpage *p, mp4_exit *how)
{
	album_ctx *c = p->ctx;
	const ms_lib *m = music();
	int n;
	const int *s = album_songs(c, &n);

	if (!m || !s) return false;
	/* An album names itself once; a list of many albums' songs lets each
	 * song say its own (mp4c_names_by) */
	if (c->album >= 0)
		return play_songs(a, m, s, n, p->cursor, c->by, g_mp4.albums[c->album].name, how);
	return play_songs(a, m, s, n, p->cursor, NULL, NULL, how);
}

/* The words under the cover: "2021 · 9 songs · 36 min" */
static void album_facts(album_ctx *c, int year, int n, int ms)
{
	char len[48], songs[64];
	size_t k = 0;

	length_words(ms, len, sizeof len);
	snprintf(songs, sizeof songs, TN(S_MP4_N_SONGS, n), n);
	c->facts[0] = '\0';
	if (year > 0) k += (size_t)snprintf(c->facts + k, sizeof c->facts - k, "%d \xc2\xb7 ", year);
	k += (size_t)snprintf(c->facts + k, sizeof c->facts - k, "%s", songs);
	if (len[0] && k < sizeof c->facts) snprintf(c->facts + k, sizeof c->facts - k, " \xc2\xb7 %s", len);
}

static mp4_exit songs_page(app *a, album_ctx *c, const char *heading, int at)
{
	mpage p = {
		.ctx = c, .count = album_count, .name_of = album_name_of, .end_of = album_end_of,
		.lead = album_lead, .mark_of = album_mark_of, .layout = album_layout, .side = album_side,
		.hints = album_hints, .accept = album_accept,
		.row_h = DS_LOOK_LIST_ROW, .lead_w = DS_LOOK_LIST_NUM + DS_ROWS_LEAD_GAP, .cursor = at,
	};

	snprintf(p.heading, sizeof p.heading, "%s", heading);
	return page_run(a, &p);
}

mp4_exit music_album_page(app *a, int album)
{
	const ms_lib *m = music();
	album_ctx c = { .album = album, .artist = -1 };
	char heading[300];
	int i, at = 0, n;
	const int *s;

	if (!m || album < 0 || album >= m->nalbums || m->albums[album].n <= 0) return MP4_BACK;
	snprintf(c.name, sizeof c.name, "%s", g_mp4.albums[album].name);
	if (m->albums[album].artist >= 0) snprintf(c.by, sizeof c.by, "%s", m->artists[m->albums[album].artist].name);
	album_facts(&c, m->albums[album].year, m->albums[album].n, m->albums[album].ms);
	if (c.by[0] && strcmp(c.by, c.name)) snprintf(heading, sizeof heading, "%s / %s", c.by, c.name);
	else snprintf(heading, sizeof heading, "%s / %s", T(S_SYSMENU_MP4_ALBUMS), c.name);
	/* On the song that plays, when it is one of these */
	s = album_songs(&c, &n);
	for (i = 0; s && i < n; i++)
		if (song_mark(m, s[i]) >= 0) at = i;
	return songs_page(a, &c, heading, at);
}

/* ---- an artist ------------------------------------------------------------------ */

typedef struct { int artist; char end[80]; } artist_ctx;

static int artist_count(mpage *p)
{
	const ms_lib *m = music();
	artist_ctx *c = p->ctx;

	return m && c->artist < m->nartists ? m->artists[c->artist].n + 1 : 0;
}

static const char *artist_name_of(void *ctx, int i)
{
	const ms_lib *m = music();
	artist_ctx *c = ctx;

	if (i == 0) return T(S_MP4_ALL_SONGS);
	return g_mp4.albums[m->albums_of[m->artists[c->artist].first + i - 1]].name;
}

static const char *artist_end_of(void *ctx, int i)
{
	const ms_lib *m = music();
	artist_ctx *c = ctx;
	const ms_artist *ar = &m->artists[c->artist];
	char songs[64];

	if (i == 0) {
		snprintf(c->end, sizeof c->end, TN(S_MP4_N_SONGS, ar->nsongs), ar->nsongs);
	} else {
		const ms_album *al = &m->albums[m->albums_of[ar->first + i - 1]];

		snprintf(songs, sizeof songs, TN(S_MP4_N_SONGS, al->n), al->n);
		if (al->year > 0) snprintf(c->end, sizeof c->end, "%d \xc2\xb7 %s", al->year, songs);
		else snprintf(c->end, sizeof c->end, "%s", songs);
	}
	return c->end;
}

static void artist_lead(void *ctx, SDL_Renderer *r, int i, SDL_Rect box, bool focus, SDL_Color ink)
{
	const ms_lib *m = music();
	artist_ctx *c = ctx;

	(void)ink;
	if (i == 0) thumb_mark(r, box, UI_GLYPH_NOTE, focus);
	else cover_in(g_lead_app, m->albums_of[m->artists[c->artist].first + i - 1], THUMB_PX, thumb_box(box));
}

static int open_hints(mpage *p, key_hint *h)
{
	int n = 0;

	h[n++] = (key_hint){ "A", T(S_GAMES_OPEN) };
	h[n++] = (key_hint){ "B", T(S_CONTROLS_BACK) };
	if (p->letter_of) h[n++] = (key_hint){ "L1/R1", T(S_MP4_HINT_LETTER) };
	return n;
}

static bool artist_accept(app *a, mpage *p, mp4_exit *how)
{
	const ms_lib *m = music();
	artist_ctx *c = p->ctx;
	mp4_exit got;

	if (!m) return false;
	if (p->cursor == 0) {
		album_ctx s = { .album = -1, .artist = c->artist };
		char heading[300];
		int ms = 0, i;

		s.songs = calloc((size_t)m->nsongs + 1, sizeof *s.songs);
		if (!s.songs) return false;
		s.n = ms_songs_by(&g_mp4, m, c->artist, s.songs, m->nsongs);
		for (i = 0; i < s.n; i++) {
			if (m->songs[s.songs[i]].ms <= 0) { ms = 0; break; }
			ms += m->songs[s.songs[i]].ms;
		}
		snprintf(s.name, sizeof s.name, "%s", T(S_MP4_ALL_SONGS));
		snprintf(s.by, sizeof s.by, "%s", m->artists[c->artist].name);
		album_facts(&s, 0, s.n, ms);
		snprintf(heading, sizeof heading, "%s / %s", s.by, s.name);
		got = songs_page(a, &s, heading, 0);
		free(s.songs);
	} else {
		got = music_album_page(a, m->albums_of[m->artists[c->artist].first + p->cursor - 1]);
	}
	if (got == MP4_BACK) return false;
	*how = got;
	return true;
}

static mp4_exit artist_page(app *a, int artist)
{
	artist_ctx c = { .artist = artist };
	mpage p = {
		.ctx = &c, .count = artist_count, .name_of = artist_name_of, .end_of = artist_end_of,
		.lead = artist_lead, .layout = layout_wide, .hints = open_hints, .accept = artist_accept,
		.row_h = DS_LIST_ROW, .lead_w = DS_ROWS_THUMB + DS_ROWS_LEAD_GAP,
	};

	snprintf(p.heading, sizeof p.heading, "%s / %s", T(S_MP4_LIB_ARTISTS), music()->artists[artist].name);
	return page_run(a, &p);
}

/* ---- the artists ------------------------------------------------------------------ */

static char g_end[80];

static int artists_count(mpage *p) { (void)p; return music() ? music()->nartists : 0; }
static const char *artists_name_of(void *ctx, int i) { (void)ctx; return music()->artists[i].name; }

static const char *artists_end_of(void *ctx, int i)
{
	const ms_artist *ar = &music()->artists[i];

	(void)ctx;
	if (ar->n > 0) snprintf(g_end, sizeof g_end, TN(S_MP4_N_ALBUMS, ar->n), ar->n);
	else           snprintf(g_end, sizeof g_end, TN(S_MP4_N_SONGS, ar->nsongs), ar->nsongs);
	return g_end;
}

static void artists_lead(void *ctx, SDL_Renderer *r, int i, SDL_Rect box, bool focus, SDL_Color ink)
{
	const ms_lib *m = music();
	const ms_artist *ar = &m->artists[i];

	(void)ctx; (void)ink;
	/* The artist's latest album's cover; one with singles alone has no
	 * record, and gets the mark */
	if (ar->n > 0) cover_in(g_lead_app, m->albums_of[ar->first + ar->n - 1], THUMB_PX, thumb_box(box));
	else thumb_mark(r, box, UI_GLYPH_PERSON, focus);
}

static bool artists_accept(app *a, mpage *p, mp4_exit *how)
{
	mp4_exit got = artist_page(a, p->cursor);

	if (got == MP4_BACK) return false;
	*how = got;
	return true;
}

static mp4_exit artists_page(app *a)
{
	mpage p = {
		.count = artists_count, .name_of = artists_name_of, .end_of = artists_end_of, .lead = artists_lead,
		.layout = layout_wide, .hints = open_hints, .accept = artists_accept, .letter_of = artists_name_of,
		.row_h = DS_LIST_ROW, .lead_w = DS_ROWS_THUMB + DS_ROWS_LEAD_GAP,
	};

	snprintf(p.heading, sizeof p.heading, "%s / %s", T(S_SYSMENU_MP4_MUSIC), T(S_MP4_LIB_ARTISTS));
	return page_run(a, &p);
}

/* ---- the songs ---------------------------------------------------------------------- */

static int all_count(mpage *p) { (void)p; return music() ? music()->nsongs : 0; }
static const char *all_name_of(void *ctx, int i) { (void)ctx; return music()->songs[music()->az[i]].title; }
static const char *all_end_of(void *ctx, int i) { (void)ctx; return music()->songs[music()->az[i]].artist; }
static int all_mark_of(void *ctx, int i) { (void)ctx; return song_mark(music(), music()->az[i]); }

static int play_hints(mpage *p, key_hint *h)
{
	int n = 0;

	h[n++] = (key_hint){ "A", T(S_MP4_HINT_PLAY) };
	h[n++] = (key_hint){ "B", T(S_CONTROLS_BACK) };
	if (p->letter_of) h[n++] = (key_hint){ "L1/R1", T(S_MP4_HINT_LETTER) };
	return n;
}

static bool all_accept(app *a, mpage *p, mp4_exit *how)
{
	const ms_lib *m = music();

	return m ? play_songs(a, m, m->az, m->nsongs, p->cursor, NULL, NULL, how) : false;
}

static mp4_exit all_songs_page(app *a)
{
	mpage p = {
		.count = all_count, .name_of = all_name_of, .end_of = all_end_of, .mark_of = all_mark_of,
		.layout = layout_wide, .hints = play_hints, .accept = all_accept, .letter_of = all_name_of,
		.row_h = DS_LOOK_LIST_ROW,
	};

	snprintf(p.heading, sizeof p.heading, "%s / %s", T(S_SYSMENU_MP4_MUSIC), T(S_MP4_LIB_SONGS));
	return page_run(a, &p);
}

/* ---- the Library --------------------------------------------------------------------- */

typedef enum { LIB_NOW, LIB_ARTISTS, LIB_ALBUMS, LIB_SONGS, LIB_BOOKS, LIB_VIDEOS, LIB_SHUFFLE, LIB_ROWS } lib_row;

typedef struct {
	lib_row row[LIB_ROWS];
	int     n;
	char    end[24], fact[200];
} lib_ctx;

static int lib_count(mpage *p)
{
	lib_ctx *c = p->ctx;
	const ms_lib *m = music();
	lib_row at = c->n > 0 && p->cursor < c->n ? c->row[p->cursor] : LIB_ARTISTS;
	int i;

	c->n = 0;
	if (loaded()) c->row[c->n++] = LIB_NOW;
	if (m && m->nsongs > 0) {
		c->row[c->n++] = LIB_ARTISTS;
		c->row[c->n++] = LIB_ALBUMS;
		c->row[c->n++] = LIB_SONGS;
	}
	if (ml_count_kind(&g_mp4, ML_BOOKS) > 0) c->row[c->n++] = LIB_BOOKS;
	if (ml_count_kind(&g_mp4, ML_VIDEOS) > 0) c->row[c->n++] = LIB_VIDEOS;
	if (m && m->nsongs > 0) c->row[c->n++] = LIB_SHUFFLE;
	/* The row the cursor was on stays under it when Now Playing's comes
	 * or goes above it */
	for (i = 0; i < c->n; i++)
		if (c->row[i] == at) p->cursor = i;
	return c->n;
}

static const char *lib_name_of(void *ctx, int i)
{
	static const str_id NAME[LIB_ROWS] = {
		S_MP4_LIB_NOW, S_MP4_LIB_ARTISTS, S_SYSMENU_MP4_ALBUMS, S_MP4_LIB_SONGS, S_SYSMENU_MP4_AUDIOBOOKS,
		S_SYSMENU_MP4_VIDEOS, S_SYSMENU_MP4_SHUFFLE,
	};

	return T(NAME[((lib_ctx *)ctx)->row[i]]);
}

static const char *lib_end_of(void *ctx, int i)
{
	lib_ctx *c = ctx;
	const ms_lib *m = music();
	int n = -1;

	switch (c->row[i]) {
	case LIB_ARTISTS: n = m ? m->nartists : 0; break;
	case LIB_ALBUMS:  n = ml_count_kind(&g_mp4, ML_MUSIC); break;
	case LIB_SONGS:   n = m ? m->nsongs : 0; break;
	case LIB_BOOKS:   n = ml_count_kind(&g_mp4, ML_BOOKS); break;
	case LIB_VIDEOS:  n = ml_count_kind(&g_mp4, ML_VIDEOS); break;
	default: break;
	}
	c->end[0] = '\0';
	if (n >= 0) snprintf(c->end, sizeof c->end, "%d", n);
	return c->end;
}

static void lib_lead(void *ctx, SDL_Renderer *r, int i, SDL_Rect box, bool focus, SDL_Color ink)
{
	static const ui_glyph MARK[LIB_ROWS] = {
		UI_GLYPH_PLAY, UI_GLYPH_PERSON, UI_GLYPH_DISC, UI_GLYPH_NOTE, UI_GLYPH_BOOK, UI_GLYPH_FILM,
		UI_GLYPH_SHUFFLE,
	};

	(void)focus;
	ui_glyph_draw(r, MARK[((lib_ctx *)ctx)->row[i]], box.x + DS_HINT_GLYPH / 2, box.y + box.h / 2,
	              DS_HINT_GLYPH, ink);
}

static void lib_layout(mpage *p, const shelf_frame *sf, const gl_boxes *b)
{
	(void)sf;
	/* The List view's column: its plate ends where the List's does */
	p->col = (SDL_Rect){ b->list.x, b->list.y, b->list.w - DS_ROWS_PLATE_OUT, 0 };
	p->rows = b->rows;
}

/* Up to four albums of `kind` for a row's picture, spread over the shelf so
 * they are not one artist's; how many */
static int lib_pick(ml_kind kind, int out[4])
{
	int have = ml_count_kind(&g_mp4, kind), n = 0, i, seen = 0;

	for (i = 0; i < g_mp4.nalbums && n < 4 && have > 0; i++) {
		if (g_mp4.albums[i].kind != kind) continue;
		if (have <= 4 || seen % ((have + 3) / 4) == 0) out[n++] = i;
		seen++;
	}
	return n;
}

/* What the focused row holds, in the List view's media box: the cover that
 * plays, or four of the row's covers; over its foot the row's fact and A's
 * word, on the ground so they read over any cover */
static void lib_side(app *a, mpage *p, const shelf_frame *sf, const gl_boxes *b, uint32_t *wait)
{
	lib_ctx *c = p->ctx;
	SDL_Renderer *r = a->r;
	const ms_lib *m = music();
	TTF_Font *chrome = page_font(PAGE_CHROME);
	SDL_Rect box = b->media, band;
	lib_row row = p->n > 0 ? c->row[p->cursor] : LIB_ROWS;
	const char *word = T(S_GAMES_OPEN);
	char fit[LB_LINE], len[48];
	int al[4], n = 0, i, aw;

	(void)sf; (void)wait;
	if (row == LIB_ROWS) return;
	c->fact[0] = '\0';
	ui_lift(r, &box, ZYPEROS_ACCENT, UI_LIFT_FOCUS_SMALL);
	if (row == LIB_NOW) {
		const mu_now *mn = mp4c_now();
		int now_al = ml_album_of(&g_mp4, mp4c_track(mn->index));

		if (now_al >= 0) cover_in(a, now_al, COVER_PX, box);
		if (mn->artist[0]) snprintf(c->fact, sizeof c->fact, "%s \xc2\xb7 %s", mn->title, mn->artist);
		else snprintf(c->fact, sizeof c->fact, "%s", mn->title);
	} else {
		n = lib_pick(row == LIB_BOOKS ? ML_BOOKS : row == LIB_VIDEOS ? ML_VIDEOS : ML_MUSIC, al);
		if (n == 1) cover_in(a, al[0], COVER_PX, box);
		for (i = 0; i < 4 && n > 1; i++)
			cover_in(a, al[i % n], QUAD_PX,
			         (SDL_Rect){ box.x + (i % 2) * (box.w / 2), box.y + (i / 2) * (box.h / 2), box.w / 2, box.h / 2 });
		if (row == LIB_ARTISTS && m) snprintf(c->fact, sizeof c->fact, TN(S_MP4_N_ARTISTS, m->nartists), m->nartists);
		if (row == LIB_ALBUMS) {
			n = ml_count_kind(&g_mp4, ML_MUSIC);
			snprintf(c->fact, sizeof c->fact, TN(S_MP4_N_ALBUMS, n), n);
		}
		if ((row == LIB_SONGS || row == LIB_SHUFFLE) && m) {
			size_t k = (size_t)snprintf(c->fact, sizeof c->fact, TN(S_MP4_N_SONGS, m->nsongs), m->nsongs);

			length_words(m->total_ms, len, sizeof len);
			if (len[0] && k < sizeof c->fact) snprintf(c->fact + k, sizeof c->fact - k, " \xc2\xb7 %s", len);
		}
		if (row == LIB_SHUFFLE) word = T(S_MP4_HINT_PLAY);
	}
	/* A's word and the fact over the picture's foot */
	band = (SDL_Rect){ box.x, box.y + box.h - DS_LINE_LABEL, box.w, DS_LINE_LABEL };
	SDL_SetRenderDrawColor(r, UI_BG_R, UI_BG_G, UI_BG_B, 232);
	SDL_RenderFillRect(r, &band);
	aw = page_hint_width("A", word, true);
	page_hint_fade(r, "A", word, band.x + DS_SECTION, band.y + band.h / 2, true, false, 255);
	if (c->fact[0]) {
		ui_fit_text(chrome, c->fact, fit, sizeof fit, band.w - aw - 3 * DS_SECTION);
		ui_text(r, chrome, fit, band.x + band.w - DS_SECTION, ui_cap_y(chrome, band.y + band.h / 2), 1, UI_TEXT_SOFT);
	}
}

static int lib_hints(mpage *p, key_hint *h)
{
	(void)p;
	h[0] = (key_hint){ "B", T(S_CONTROLS_BACK) };
	h[1] = (key_hint){ "MENU", T(S_HOME_SETTINGS) };
	return 2;
}

static bool lib_accept(app *a, mpage *p, mp4_exit *how)
{
	lib_ctx *c = p->ctx;
	mp4_exit got = MP4_BACK;

	switch (c->row[p->cursor]) {
	case LIB_NOW:     got = mp4_now_screen(a); break;
	case LIB_ARTISTS: got = artists_page(a); break;
	case LIB_ALBUMS:  got = mp4_shelf_kind(a, ML_MUSIC); break;
	case LIB_SONGS:   got = all_songs_page(a); break;
	case LIB_BOOKS:   got = mp4_shelf_kind(a, ML_BOOKS); break;
	case LIB_VIDEOS:  got = mp4_shelf_kind(a, ML_VIDEOS); break;
	case LIB_SHUFFLE: if (mp4_shuffle_all()) got = mp4_now_screen(a); break;
	default: break;
	}
	/* A page under this one that was read again is only left: the Library
	 * builds its rows again each pass */
	if (got == MP4_REBUILT) return false;
	if (got == MP4_CLOSE && (g_mp4_gone || !a->running)) { *how = MP4_CLOSE; return true; }
	return false;
}

mp4_exit music_library(app *a, bool now)
{
	lib_ctx c = { .n = 0 };
	mpage p = {
		.ctx = &c, .count = lib_count, .name_of = lib_name_of, .end_of = lib_end_of, .lead = lib_lead,
		.layout = lib_layout, .side = lib_side, .hints = lib_hints, .accept = lib_accept,
		.row_h = GL_ROW_H, .lead_w = DS_HINT_GLYPH + DS_SECTION,
	};
	mp4_exit how;

	g_lead_app = a;
	mp4idx_open();
	snprintf(p.heading, sizeof p.heading, "MP4 / %s", T(S_SYSMENU_MP4_MUSIC));
	/* Opened on something playing: straight to it, and SELECT there closes
	 * MP4 as it opened it (one button in, the same button out) */
	if (now && loaded()) {
		how = mp4_now_screen(a);
		if (how == MP4_CLOSE) return MP4_CLOSE;
	}
	/* A library read again under the Library is only listed again */
	do { how = page_run(a, &p); } while (how == MP4_REBUILT && a->running && !want_quit);
	return how;
}

void music_shot(app *a, const char *page, int arg, int row)
{
	const ms_lib *m = music();

	g_shot_row = row;
	if (!strcmp(page, "library")) music_library(a, false);
	else if (!strcmp(page, "artists")) artists_page(a);
	else if (!strcmp(page, "songs")) all_songs_page(a);
	else if (!strcmp(page, "artist") && m && arg < m->nartists) artist_page(a, arg);
	else if (!strcmp(page, "album")) music_album_page(a, arg);
	g_shot_row = -1;
}
