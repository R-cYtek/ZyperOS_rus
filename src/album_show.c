/* SPDX-License-Identifier: GPL-3.0-only */
/* Album's slideshow. See src/album_show.h. */
#include "album_show.h"

#include "album_immich.h"
#include "album_screen.h"
#include "albumshow.h"
#include "aout_route.h"
#include "db.h"
#include "device/desk.h"
#include "ds/bottom_menu.h"
#include "ds/focus.h"
#include "ds/layout.h"
#include "footline.h"
#include "home.h"
#include "levels.h"
#include "mp4browse.h"
#include "mp4c.h"
#include "mpage.h"
#include "panel.h"
#include "private.h"
#include "randgame.h"
#include "saver.h"
#include "saver_card.h"
#include "shelf_draw.h"
#include "shotname.h"
#include "theme.h"
#include "ui.h"
#include "uisound.h"
#include "zyperdraw.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* How long the page's own holds Auto Off, as a video that plays does: a
 * slideshow is looked at with nothing pressed, and one that nobody looks at
 * any more must not run the battery flat */
#define AWAKE_MS (30u * 60u * 1000u)
/* The server's photos one can go through: more than half an hour of them,
 * which is when Auto Off ends it */
#define SHOW_MOST 600
/* How long its controls stay after a press */
#define KEYS_MS 3000u
/* The bands its controls are on: under the top bar's row, and over the foot
 * with a line of its own */
#define BAND_TOP (DS_HEADER + DS_SECTION)
#define BAND_FOOT 136

/* What its Details set, kept on the handheld */
#define KEY_MUSIC "album.show_music"
#define KEY_EACH  "album.show_each"
#define KEY_ORDER "album.show_shuffled"
#define KEY_NAMES "album.show_names"
static const unsigned EACH_MS[] = { 3000, DS_MS_HOLD_SHOW, 10000 };
#define EACH_N ((int)(sizeof EACH_MS / sizeof *EACH_MS))

/* One picture of it: its texture, and its words */
typedef struct {
	album_tex x;
	int i;                /* its place in the list, -1 none */
	unsigned gen;         /* texload_gen when it was asked for */
	char name[192], sys[128], when[224];
	bool fitted;          /* its texture was looked at for the screen (slide_fit) */
} slide;

typedef struct {
	album_state *st;      /* for its words and its renderer */
	const alb_item **it;
	const int *place;     /* where each is in the page's list; NULL for the screensaver's */
	const char *from;     /* the folder their paths are of; NULL for the card */
	int n;
	ashow s;
	slide on, next;
	saver_card card;      /* its words, as Game Videos has a game's */
	bool shut;            /* Zyper's eyes over them */
	time_t sec;           /* the second the time was drawn in */
	bool still;           /* a host shot, never the frame in thirty with them shut */
	bool came;            /* a picture came since the last frame, or he blinked */
	bool whole;           /* the first one is on the screen */
	saver_tell tell;      /* the words and the time over them */
	/* The page's own, never the screensaver's: its controls, and its music */
	bool page, play;
	unsigned keys_until;  /* the controls go then */
	float keys;           /* how much of them is there: 0 none, 1 all */
	int each;
	bool shuffled, names;
	bool was_on;          /* MP4 was playing before it: Now Playing is a choice */
	bool held;            /* what played before was paused with the pictures */
	bool beside;          /* its music is beside MP4's queue (mp4c_aside_songs) */
	char music[SHOW_MUSIC];
	saver_tell song;      /* the song's name, as it begins */
	pixelbox song_box;
	char song_said[256], song_name[256], song_by[256];
} show;

/* The one that runs, for a picture that comes back */
static show *g_show;

static void slide_drop(slide *d)
{
	if (d->x.t) SDL_DestroyTexture(d->x.t);
	memset(d, 0, sizeof *d);
	d->i = -1;
}

static int panel_side(void)
{
	return (int)lroundf((float)(ZYPEROS_SCREEN_W > ZYPEROS_SCREEN_H ? ZYPEROS_SCREEN_W : ZYPEROS_SCREEN_H) * ds_focus_k());
}

/* A picture's words as the page says them, system, dot, day, under its
 * name: the system apart, which the card has a console for. The
 * server's photos have none. */
static void slide_words(show *w, slide *d)
{
	static const char DOT[] = " \xc2\xb7 ";
	const char *at;

	album_words(w->st, w->it[d->i], d->name, sizeof d->name, d->when, sizeof d->when);
	d->sys[0] = 0;
	if (w->st->list_imm || !(at = strstr(d->when, DOT)) || (size_t)(at - d->when) >= sizeof d->sys) return;
	memcpy(d->sys, d->when, (size_t)(at - d->when));
	d->sys[at - d->when] = 0;
	at += sizeof DOT - 1;
	memmove(d->when, at, strlen(at) + 1);
	/* A stand-in's system, on a card with no game of it, is no shelf here:
	 * not ZyperOS's own picture for that */
	if (w->from && w->it[d->i]->owner < 0) d->sys[0] = 0;
}

/* Picture `i` of the list in `d`, asked for once */
static void slide_want(show *w, slide *d, int i)
{
	char path[1536];

	if (d->i != i) {
		slide_drop(d);
		d->i = i;
		slide_words(w, d);
	}
	if (d->x.asked && d->gen != texload_gen()) d->x.asked = false;
	if (d->x.t || d->x.asked || d->x.failed) return;
	if (w->from) snprintf(path, sizeof path, "%s/%s", w->from, w->it[i]->path);
	else if (w->st->list_imm) {
		/* On its way from the server: asked again the next pass */
		if (!album_imm_show(w->st, w->place[i], path, sizeof path, &d->x.failed)) return;
	} else {
		album_path(w->it[i], path, sizeof path);
	}
	if (!texload_running()) {
		d->x.t = album_load_now(w->st->a->r, path, panel_side(), &d->x.w, &d->x.h);
		d->x.failed = !d->x.t;
	} else {
		d->gen = texload_gen();
		d->x.asked = texload_want_fit(ALBUM_SHOW_SYS, i, path, panel_side());
	}
	d->x.side = panel_side();
}

void album_show_got(texload_got *g)
{
	slide *d = !g_show ? NULL : g_show->on.i == g->idx && !g_show->on.x.t ? &g_show->on : g_show->next.i == g->idx ? &g_show->next : NULL;

	if (d && !d->x.t) {
		d->x.asked = false;
		if (g->surf && (d->x.t = SDL_CreateTextureFromSurface(g_show->st->a->r, g->surf))) {
			d->x.w = g->surf->w;
			d->x.h = g->surf->h;
			SDL_SetTextureBlendMode(d->x.t, SDL_BLENDMODE_BLEND);
		}
		d->x.failed = !d->x.t;
		g_show->came = true;
	}
	if (g->surf) {
		if (g->card) ui_card_free(g->surf);
		else SDL_FreeSurface(g->surf);
	}
}

/* How large it is on the panel: all of it, in its own shape, as a game and a
 * game's video have the screen. The viewer is where a screenshot is only ever
 * a whole number of times its size. */
static void slide_size(const slide *d, int *w, int *h)
{
	const float k = ds_focus_k();

	alb_fit(d->x.w, d->x.h, (int)lroundf((float)ZYPEROS_SCREEN_W * k), (int)lroundf((float)ZYPEROS_SCREEN_H * k), false, w, h);
}

/* A screenshot that does not come out at a whole number of the panel's pixels
 * is made larger by the next whole number once, pixel by pixel, and that is
 * fitted: each of its pixels keeps its edges, one of the panel's mixed between
 * two, which is what Sharp is in a game. Fitted as it is it would be a blur. */
static void slide_fit(show *w, slide *d)
{
	SDL_Renderer *r = w->st->a->r;
	SDL_Texture *t, *was;
	SDL_Rect view, clip;
	SDL_bool clipped;
	float sx, sy;
	int ow, oh, k;

	if (!d->x.t || d->fitted) return;
	d->fitted = true;
	SDL_SetTextureScaleMode(d->x.t, SDL_ScaleModeLinear);
	if (w->it[d->i]->kind != ALB_SHOT) return;
	slide_size(d, &ow, &oh);
	if (ow <= d->x.w || oh <= d->x.h) return;
	if (ow % d->x.w == 0 && oh % d->x.h == 0) {
		SDL_SetTextureScaleMode(d->x.t, SDL_ScaleModeNearest);
		return;
	}
	k = SDL_max(ow / d->x.w, oh / d->x.h) + 1;
	t = SDL_CreateTexture(r, PLAT_TARGET_FORMAT, SDL_TEXTUREACCESS_TARGET, d->x.w * k, d->x.h * k);
	if (!t) return;
	was = SDL_GetRenderTarget(r);
	SDL_RenderGetViewport(r, &view);
	SDL_RenderGetScale(r, &sx, &sy);
	clipped = SDL_RenderIsClipEnabled(r);
	SDL_RenderGetClipRect(r, &clip);
	if (SDL_SetRenderTarget(r, t) != 0) {
		SDL_DestroyTexture(t);
		return;
	}
	SDL_SetTextureScaleMode(d->x.t, SDL_ScaleModeNearest);
	SDL_SetTextureBlendMode(d->x.t, SDL_BLENDMODE_NONE);
	SDL_RenderCopy(r, d->x.t, NULL, NULL);
	SDL_SetRenderTarget(r, was);
	SDL_RenderSetScale(r, sx, sy);
	SDL_RenderSetViewport(r, &view);
	SDL_RenderSetClipRect(r, clipped ? &clip : NULL);
	SDL_DestroyTexture(d->x.t);
	SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
	SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
	d->x.t = t;
}

/* The pictures follow the times: what is on, and what is read for after it */
static void follow(show *w)
{
	if (w->on.i != w->s.at && w->next.i == w->s.at) {
		slide_drop(&w->on);
		w->on = w->next;
		memset(&w->next, 0, sizeof w->next);
		w->next.i = -1;
	}
	slide_want(w, &w->on, w->s.at);
	if (w->s.next != w->s.at) slide_want(w, &w->next, w->s.next);
	slide_fit(w, &w->on);
	slide_fit(w, &w->next);
}

/* The first one that cannot be read has nothing to fade from */
static void step(show *w, unsigned now)
{
	const bool fading = w->s.fading;

	if (saver_tell_step(&w->tell, now)) w->came = true;
	/* His eyes and the clock's second, while they are there */
	if (w->tell.at > 0 && (saver_card_blinks(now) != w->shut || time(NULL) != w->sec)) {
		w->shut = saver_card_blinks(now);
		w->sec = time(NULL);
		w->came = true;
	}
	follow(w);
	/* Its time is from when it is seen, not from when it was asked for */
	if (!w->whole && w->on.x.t) {
		w->whole = true;
		w->s.since = now;
		saver_tell_next(&w->tell, now + DS_MS_TELL);
	}
	if (w->on.x.failed && w->s.next != w->s.at) {
		int at = w->s.next, passed = w->s.passed + 1;

		if (passed >= w->n) return;
		ashow_begin(&w->s, w->n, at, now);
		w->s.passed = passed;
		follow(w);
		return;
	}
	if (ashow_step(&w->s, now, w->next.x.t != NULL && w->on.x.t != NULL, w->next.x.failed)) follow(w);
	/* The next one's words are in as it is whole */
	if (w->s.fading && !fading) saver_tell_next(&w->tell, w->s.fade_at + DS_MS_SHOW_FADE);
}

static void draw_slide(show *w, const slide *d, float part)
{
	SDL_Renderer *r = w->st->a->r;
	const alb_item *it;
	const float k = ds_focus_k();
	int ow, oh;
	SDL_FRect q;

	if (!d->x.t || part <= 0) return;
	it = w->it[d->i];
	if (alb_from_immich(it)) private_mark();
	slide_size(d, &ow, &oh);
	q.w = (float)ow / k;
	q.h = (float)oh / k;
	/* From a whole pixel of the panel */
	q.x = floorf(((float)ZYPEROS_SCREEN_W * k - (float)ow) / 2 + .01f) / k;
	q.y = floorf(((float)ZYPEROS_SCREEN_H * k - (float)oh) / 2 + .01f) / k;
	SDL_SetTextureAlphaMod(d->x.t, (Uint8)lroundf(255 * part));
	SDL_RenderCopyF(r, d->x.t, NULL, &q);
	SDL_SetTextureAlphaMod(d->x.t, 255);
}

static void draw_words(show *w, const slide *d, unsigned now)
{
	const app *a = w->st->a;
	const system_cfg *sys = NULL;
	saver_card_words words = { .name = d->name, .sys = d->sys, .when = d->when, .one_line = true };
	int of;

	if (d->i < 0) return;
	/* The picture's, its words there or not */
	if (alb_from_immich(w->it[d->i])) private_mark();
	of = w->it[d->i]->owner;
	if (d->sys[0] && of >= 0 && of < sys_kept(a)) sys = &a->sys.systems[of];
	if (sys) {
		words.tag = sys->tag;
		words.accent = sys->accent;
	}
	saver_card_draw(a->r, &w->card, &words, w->tell.at * (1 - w->keys), w->still ? 1000 : now);
}

/* ---- its controls, and its music ------------------------------------------- */

/* The song that is on, "Name · Artist"; false with none */
static bool song_line(const show *w, char *out, size_t n)
{
	const mu_now *mn = mp4c_now();

	if (!strcmp(w->music, "off") || !mp4c_named() || (mn->state != MU_PLAYING && mn->state != MU_PAUSED)) return false;
	snprintf(out, n, mn->artist[0] ? "%s \xc2\xb7 %s" : "%s", mn->title, mn->artist);
	return mn->title[0] != 0;
}

static void song_parts(show *w)
{
	snprintf(w->song_name, sizeof w->song_name, "%s", mp4c_now()->title);
	snprintf(w->song_by, sizeof w->song_by, "%s", mp4c_now()->artist);
}

/* The song's name over its artist as it begins, in a box as the clock's and
 * across from it, clear of it whether it is there or away. The foot is the
 * picture's own. */
static void draw_song(show *w)
{
	SDL_Renderer *r = w->st->a->r;
	const float in = w->song.at * (1 - w->keys), u = pixelbox_cell();
	const int edge = pixelbox_cells(48), pad = pixelbox_cells(26), high = saver_top_cells(), note = DS_HINT_GLYPH + DS_HINTS_GAP / 2;
	const SDL_Rect clock = saver_time_place();
	TTF_Font *f = ui_font(UI_F_META), *fb = page_font(PAGE_CHROME);
	const int most = ZYPEROS_SCREEN_W - clock.x - clock.w - DS_HINTS_GAP - (int)((float)(edge + 2 * pad) * u) - note;
	char name[256], by[256];
	float x, y;
	int wide, cx, mid;
	SDL_Rect was;

	if (in <= 0 || !w->song_name[0]) return;
	ui_fit_text(f, w->song_name, name, sizeof name, most);
	ui_fit_text(fb, w->song_by, by, sizeof by, most);
	wide = pixelbox_cells((float)(note + SDL_max(ui_text_width(f, name), ui_text_width(fb, by)))) + 2 * pad;
	x = floorf((float)ZYPEROS_SCREEN_W / u - (float)(edge + wide)) * u;
	y = (float)edge * u;
	cx = (int)(x + (float)pad * u);
	mid = (int)lroundf(y + (float)high * u / 2);
	was = saver_top_slide(r, in);
	pixelbox_draw(r, &w->song_box, x, y, wide, high, 0, 0, 255);
	ui_glyph_draw(r, UI_GLYPH_NOTE, cx + DS_HINT_GLYPH / 2, mid, DS_HINT_GLYPH, ui_col(theme()->accent_ink, 255));
	ui_text(r, f, name, cx + note, ui_cap_y(f, by[0] ? mid - DS_LINE_META / 2 : mid), -1, UI_TEXT);
	if (by[0]) ui_text(r, fb, by, cx + note, ui_cap_y(fb, mid + DS_LINE_META / 2), -1, UI_TEXT_DIM);
	saver_slide_end(r, &was);
}

/* A press brings them: the picture's name between Left and Right over the
 * top bar's row, and at the foot the song with its buttons, which picture of
 * how many this is, and the other buttons */
static void draw_keys(show *w)
{
	SDL_Renderer *r = w->st->a->r;
	const slide *d = w->s.fading ? &w->next : &w->on;
	const int W = ZYPEROS_SCREEN_W, H = ZYPEROS_SCREEN_H, foot = H - (768 - DS_FOOT_Y), line = H - BAND_FOOT + 38;
	TTF_Font *f = ui_font(UI_F_META), *head = page_font(PAGE_ACTION);
	const SDL_Rect up = { 0, -(int)lroundf((1 - w->keys) * BAND_TOP), W, H }, down = { 0, (int)lroundf((1 - w->keys) * BAND_FOOT), W, H };
	char fit[256], song[256], at[64], when[300];
	key_hint hint[3];
	int n = 0, room, x, tw;

	if (w->keys <= 0) return;
	if (d->i >= 0 && alb_from_immich(w->it[d->i])) private_mark();
	SDL_RenderSetViewport(r, &up);
	ui_round_rect(r, &(SDL_Rect){ 0, 0, W, BAND_TOP }, 0, ui_col(theme()->surface, 235));
	draw_topbar(r, theme_index(), UI_TEXT_SOFT, true);
	room = 2 * header_half() - page_hint_width(KEYHINT_LEFT_RIGHT, "", false);
	ui_fit_text(head, d->i >= 0 ? d->name : "", fit, sizeof fit, room);
	x = (W - page_hint_width(KEYHINT_LEFT_RIGHT, "", false) - ui_text_width(head, fit)) / 2;
	page_hint(r, KEYHINT_LEFT_RIGHT, "", x, TOPBAR_MID, false, false);
	ui_text(r, head, fit, x + page_hint_width(KEYHINT_LEFT_RIGHT, "", false), ui_cap_y(head, TOPBAR_MID), -1, UI_TEXT);
	SDL_RenderSetViewport(r, &down);
	ui_round_rect(r, &(SDL_Rect){ 0, H - BAND_FOOT, W, BAND_FOOT }, 0, ui_col(theme()->surface, 235));
	/* Its day and which one it is, at the right; the song in what is left */
	snprintf(at, sizeof at, "%d / %d", w->s.fading ? w->s.next + 1 : w->s.at + 1, w->n);
	if (d->i >= 0 && d->when[0]) snprintf(when, sizeof when, "%s \xc2\xb7 %s", d->when, at);
	else snprintf(when, sizeof when, "%s", at);
	ui_fit_text(f, when, fit, sizeof fit, W - 2 * DS_MARGIN - DS_HINTS_GAP - ui_text_width(f, T(S_ALBUM_SHOW_SILENT)));
	tw = ui_text_width(f, fit);
	ui_text(r, f, fit, W - DS_MARGIN - tw, ui_cap_y(f, line), -1, UI_TEXT_SOFT);
	if (song_line(w, song, sizeof song)) {
		TTF_Font *chrome = page_font(PAGE_CHROME);

		/* The song alone where its artist has no room beside the day */
		room = W - 2 * DS_MARGIN - tw - DS_HINTS_GAP - page_hint_width("L1/R1", "", false);
		if (ui_text_width(chrome, song) > room) snprintf(song, sizeof song, "%s", mp4c_now()->title);
		ui_fit_text(chrome, song, fit, sizeof fit, room);
		page_hint(r, "L1/R1", fit, DS_MARGIN, line, false, false);
	} else {
		ui_text(r, f, T(S_ALBUM_SHOW_SILENT), DS_MARGIN, ui_cap_y(f, line), -1, UI_TEXT_DIM);
	}
	hint[n++] = (key_hint){ "B", T(S_KEYHINT_STOP) };
	hint[n++] = (key_hint){ "A", T(w->play ? S_MP4_HINT_PAUSE : S_MP4_HINT_PLAY) };
	hint[n++] = (key_hint){ "X", T(S_GAMES_DETAILS) };
	footline_draw(r, hint, n, foot, 255);
	SDL_RenderSetViewport(r, NULL);
}

/* The controls come and go, and a song's name as it begins */
static void keys_step(show *w, unsigned now, unsigned ms)
{
	const float to = !w->play || (int)(w->keys_until - now) > 0 ? 1 : 0, by = (float)ms / DS_MS_MOVE;
	const float was = w->keys;
	char song[256];

	/* MP4 was opened over it, and plays something else: that is what plays */
	if (w->beside && !mp4c_aside_on()) {
		w->beside = false;
		w->was_on = true;
		snprintf(w->music, sizeof w->music, "now");
	}
	w->keys = w->keys < to ? fminf(to, w->keys + by) : fmaxf(to, w->keys - by);
	if (w->keys != was) w->came = true;
	if (!song_line(w, song, sizeof song)) song[0] = 0;
	if (strcmp(song, w->song_said)) {
		snprintf(w->song_said, sizeof w->song_said, "%s", song);
		song_parts(w);
		w->came = true;
		if (song[0] && w->names) saver_tell_next(&w->song, now + DS_MS_TELL);
	}
	if (w->names && saver_tell_step(&w->song, now)) w->came = true;
}

/* Its music is `src` from now on. One with no songs (a playlist deleted since,
 * no favorites yet) is Favorites, then every song; with no music, none. */
static void music_from(show *w, const char *src)
{
	char want[SHOW_MUSIC];

	snprintf(want, sizeof want, "%s", src);
	w->held = false;
	if (!strcmp(want, "now")) {
		mp4c_aside_end();
	} else if (!strcmp(want, "off")) {
		/* The place of what plays, before it makes way */
		if (!mp4c_aside_on()) book_keep(true);
		mp4c_aside_quiet();
	} else if (!music_show_play(want)) {
		if (music_show_play("fav")) snprintf(want, sizeof want, "fav");
		else if (music_show_play("all")) snprintf(want, sizeof want, "all");
		else snprintf(want, sizeof want, "off");
	}
	snprintf(w->music, sizeof w->music, "%s", want);
	w->beside = mp4c_aside_on();
}

static void music_begin(show *w)
{
	char last[SHOW_MUSIC];

	/* A song or a book that plays goes on; else what a slideshow had last */
	w->was_on = mp4c_heard() && !mp4c_is_videos();
	if (w->was_on) { snprintf(w->music, sizeof w->music, "now"); return; }
	db_get_str(db_dev(), KEY_MUSIC, last, sizeof last, "fav");
	if (strcmp(last, "off") && music_show_any()) music_from(w, last);
	else snprintf(w->music, sizeof w->music, "off");
}

/* What played before it goes on as it was; what it started stops */
static void music_end(show *w)
{
	if (w->beside) mp4c_aside_end();
	else if (w->held && mp4c_now()->state == MU_PAUSED) mp4c_toggle();
}

/* A: the pictures and the music wait, or go on */
static void pause_turn(show *w)
{
	const mu_state is = mp4c_now()->state;

	w->play = !w->play;
	if (!strcmp(w->music, "off")) return;
	if (w->play ? is == MU_PAUSED : is == MU_PLAYING) {
		w->held = !w->play;
		mp4c_toggle();
	}
}

/* A picture of it with its place in the page's list */
typedef struct { const alb_item *it; int place; } placed;

static int by_place(const void *x, const void *y) { return ((const placed *)x)->place - ((const placed *)y)->place; }

/* The pictures in another order, from the one that is on */
static void order_set(show *w, bool shuffled)
{
	const unsigned hold = w->s.hold;
	int *place = (int *)w->place, at = 0;
	const int on = place[w->s.fading ? w->s.next : w->s.at];
	placed *p = malloc((size_t)w->n * sizeof *p);

	if (!p) return;
	for (int i = 0; i < w->n; i++) p[i] = (placed){ w->it[i], place[i] };
	qsort(p, (size_t)w->n, sizeof *p, by_place);
	for (int i = shuffled ? w->n - 1 : 0; i > 0; i--) {
		const int j = (int)(rg_random() % (unsigned)(i + 1));
		const placed x = p[i];

		p[i] = p[j];
		p[j] = x;
	}
	for (int i = 0; i < w->n; i++) {
		w->it[i] = p[i].it;
		place[i] = p[i].place;
		if (place[i] == on) at = i;
	}
	free(p);
	if (w->s.fading) {
		slide_drop(&w->on);
		w->on = w->next;
		memset(&w->next, 0, sizeof w->next);
	}
	slide_drop(&w->next);
	/* Asked for again under its new number, where it was not in yet */
	if (w->on.x.t) w->on.i = at;
	else slide_drop(&w->on);
	ashow_begin(&w->s, w->n, at, anim_now());
	w->s.hold = hold;
	w->shuffled = shuffled;
}

/* ---- its Details ---- */

enum { SR_MUSIC, SR_EACH, SR_ORDER, SR_NAMES, SR_N };
typedef struct { show *w; ds_bottom_row row[SR_N]; char music[128], each[32]; } show_rows;

static void rows_now(bottom_run *b)
{
	show_rows *c = b->ctx;
	const show *w = c->w;

	music_show_name(w->music, c->music, sizeof c->music);
	snprintf(c->each, sizeof c->each, T(S_SPEED_SECONDS), (int)(EACH_MS[w->each] / 1000));
	c->row[SR_MUSIC] = (ds_bottom_row){ .word = T(S_SYSMENU_MP4_MUSIC), .value = c->music, .dead = !w->was_on && !music_show_any() };
	c->row[SR_EACH] = (ds_bottom_row){ .word = T(S_ALBUM_SHOW_EACH), .value = c->each };
	c->row[SR_ORDER] = (ds_bottom_row){ .word = T(S_ALBUM_SHOW_ORDER), .value = T(w->shuffled ? S_ALBUM_SHOW_SHUFFLED : S_ALBUM_SHOW_AS_SHOWN) };
	c->row[SR_NAMES] = (ds_bottom_row){ .word = T(S_ALBUM_SHOW_NAMES), .value = T(w->names ? S_MENU_ON_TITLE : S_MENU_OFF_TITLE) };
	b->m.row = c->row;
	b->m.nrows = SR_N;
}

static bool rows_turn(bottom_run *b, int row, int d)
{
	show *w = ((show_rows *)b->ctx)->w;

	if (row == SR_EACH) {
		w->each = (w->each + d + EACH_N) % EACH_N;
		w->s.hold = EACH_MS[w->each];
		db_set_int(db_dev(), KEY_EACH, w->each);
	} else if (row == SR_ORDER) {
		order_set(w, !w->shuffled);
		db_set_int(db_dev(), KEY_ORDER, w->shuffled);
	} else if (row == SR_NAMES) {
		w->names = !w->names;
		memset(&w->song, 0, sizeof w->song);
		db_set_int(db_dev(), KEY_NAMES, w->names);
	} else {
		return false;
	}
	return true;
}

static void base(app *a, void *ctx);

/* False when the slideshow is to end */
static bool details(show *w)
{
	app *a = w->st->a;
	show_rows c = { .w = w };
	bottom_run b = { .under = base, .under_ctx = w, .rows = rows_now, .turn = rows_turn, .ctx = &c };
	char src[SHOW_MUSIC];
	bool rise = true;

	b.m.title = T(S_ALBUM_SLIDESHOW);
	for (;;) {
		const int k = bottom_menu_run(a, &b, rise);

		if (k == BOTTOM_GONE || !a->running || want_quit) return false;
		if (k != SR_MUSIC) return true;
		snprintf(src, sizeof src, "%s", w->music);
		if (music_show_pick(a, base, w, w->was_on, src) && strcmp(src, w->music)) {
			music_from(w, src);
			w->play = true;
			if (strcmp(w->music, "now")) db_set_str(db_dev(), KEY_MUSIC, w->music);
		}
		if (!a->running || want_quit) return false;
		rise = false;
	}
}

static void draw(show *w, unsigned now)
{
	SDL_Renderer *r = w->st->a->r;
	const ds_rgb ink = DS_THEME[DS_DARK].ink;
	float part = ashow_part(&w->s, now);

	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	SDL_SetRenderDrawColor(r, ink.r, ink.g, ink.b, 255);
	SDL_RenderFillRect(r, NULL);
	draw_slide(w, &w->on, 1 - part);
	draw_slide(w, &w->next, part);
	/* The one before has said its own long since */
	draw_words(w, w->s.fading ? &w->next : &w->on, now);
	if (w->page) {
		draw_song(w);
		draw_keys(w);
	}
	w->came = false;
}

static void begin(show *w, album_state *st, const alb_item **it, const int *place, int n, int at)
{
	memset(w, 0, sizeof *w);
	w->st = st;
	w->place = place;
	w->it = it;
	w->n = n;
	w->on.i = w->next.i = -1;
	ashow_begin(&w->s, n, at, anim_now());
	w->play = true;
	g_show = w;
}

static void end(show *w)
{
	slide_drop(&w->on);
	slide_drop(&w->next);
	saver_card_free(&w->card);
	pixelbox_free(&w->song_box);
	if (g_show == w) g_show = NULL;
}

/* Whether a picture has its turn: a video plays in the viewer */
static bool shown(const alb_item *it)
{
	return it->kind == ALB_SHOT || it->kind == ALB_PIC;
}

/* The list in sight as the show has it, and the place each is of. How many.
 * The page's own list stays as it is while the show runs, since nothing of
 * the page's turns then; the server's photos, whose items are made as they
 * are asked for, are copied into `own`, SHOW_MOST of them from `at` on. */
static int gather(const album_state *st, const alb_item **it, int *place, alb_item *own, int at)
{
	int n = 0, from = 0, to = st->nlist;

	if (st->list_imm && to > SHOW_MOST) {
		from = at > to - SHOW_MOST ? to - SHOW_MOST : at;
		to = from + SHOW_MOST;
	}
	for (int i = from; i < to; i++) {
		if (!shown(album_at(st, i)) || (st->list_imm && album_imm_ms(st, i))) continue;
		if (st->list_imm) own[n] = *album_at(st, i);
		it[n] = st->list_imm ? &own[n] : album_at(st, i);
		place[n++] = i;
	}
	return n;
}

static alb_item *own_make(const album_state *st)
{
	return st->list_imm ? malloc((size_t)(st->nlist < SHOW_MOST ? st->nlist + 1 : SHOW_MOST) * sizeof(alb_item)) : NULL;
}

static void got(void *ctx, texload_got *g)
{
	(void)ctx;
	if (album_put(g)) return;
	if (g->surf) {
		if (g->card) ui_card_free(g->surf);
		else SDL_FreeSurface(g->surf);
	}
}

static void base(app *a, void *ctx)
{
	(void)a;
	draw(ctx, anim_now());
}

/* Something was over it since `from`: that time is none of the picture's */
static void covered(show *w, unsigned from, unsigned *pass, unsigned *started)
{
	*pass = anim_now();
	ashow_wait(&w->s, *pass - from);
	*started = plat_now_ms();
	w->keys_until = *pass + KEYS_MS;
	w->came = true;
}

int album_show(album_state *st, int at)
{
	app *a = st->a;
	const alb_item **it = malloc((size_t)(st->nlist > 0 ? st->nlist : 1) * sizeof *it);
	int *place = malloc((size_t)(st->nlist > 0 ? st->nlist : 1) * sizeof *place);
	alb_item *own = own_make(st);
	int n = it && place && (own || !st->list_imm) ? gather(st, it, place, own, at) : 0, from = 0, out = at;
	unsigned started = plat_now_ms(), last = 0, pass;
	void (*was_page)(app *, void *) = g_base_page;
	void *was_ctx = g_base_ctx;
	show w;

	if (!n) {
		uisound_play(DS_SOUND_DENY);
		free(own);
		free(it);
		free(place);
		return at;
	}
	while (from < n - 1 && place[from] < at) from++;
	fprintf(stderr, "album: slideshow, %d pictures\n", n);
	begin(&w, st, it, place, n, from);
	w.page = true;
	w.each = db_get_int(db_dev(), KEY_EACH, 1);
	if (w.each < 0 || w.each >= EACH_N) w.each = 1;
	w.names = db_get_int(db_dev(), KEY_NAMES, 1) != 0;
	w.s.hold = EACH_MS[w.each];
	if (db_get_int(db_dev(), KEY_ORDER, 0)) order_set(&w, true);
	music_begin(&w);
	pass = anim_now();
	w.keys_until = pass + KEYS_MS;
	g_base_page = base;
	g_base_ctx = &w;
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	while (!want_quit && a->running) {
		unsigned now;
		bool press = false;
		int side;

		plat_input_poll(&a->in);
		mp4_poll();
		aout_apply(false);
		if (a->in.quit_requested) { a->running = false; break; }
		if (plat_display_changed()) { display_handoff(a); break; }
		if (plat_now_ms() - started < AWAKE_MS) a->idle.started = false;
		if (a->in.pressed[IN_POWER] || idle_due(a)) { power_off(a); break; }
		levels_keys(&a->in, BOOST_HIDE);
		for (int b = 0; b < IN_COUNT; b++)
			if (a->in.pressed[b] && b != IN_VOLUP && b != IN_VOLDN && b != IN_BRIGHTUP && b != IN_BRIGHTDN) press = true;
		if (a->in.pressed[IN_BACK]) {
			uisound_play(DS_SOUND_BACK);
			break;
		}
		now = anim_now();
		if (page_select(a, NULL) != SELECT_NOT) {
			if (g_menu_closing) break;
			covered(&w, now, &pass, &started);
			continue;
		}
		if (press) {
			started = plat_now_ms();
			w.keys_until = anim_now() + KEYS_MS;
		}
		if (a->in.pressed[IN_ACCEPT]) {
			uisound_play(DS_SOUND_ACCEPT);
			pause_turn(&w);
		} else if (a->in.pressed[IN_X] || a->in.pressed[IN_MENU]) {
			uisound_play(DS_SOUND_ACCEPT);
			w.keys = 0;
			if (!details(&w)) break;
			covered(&w, now, &pass, &started);
			continue;
		} else if (a->in.pressed[IN_L1] || a->in.pressed[IN_R1]) {
			char song[256];

			if (!song_line(&w, song, sizeof song)) {
				uisound_play(DS_SOUND_DENY);
			} else {
				/* A song asked for is heard: the pictures go on with it */
				w.play = true;
				w.held = false;
				if (a->in.pressed[IN_R1]) mp4c_next();
				else mp4c_prev();
			}
		} else if ((side = in_repeat_axis(&a->in, IN_LEFT, IN_RIGHT)) != 0) {
			if (w.n < 2) {
				uisound_play(DS_SOUND_EDGE);
			} else {
				uisound_play(DS_SOUND_MOVE);
				ashow_go(&w.s, ((w.s.fading ? w.s.next : w.s.at) + side + w.n) % w.n, anim_now());
			}
		}
		texload_deliver(theme_index(), got, NULL);
		tick_tint(a);
		tick_theme(a);
		now = anim_now();
		/* Paused, the picture stays; one asked for by hand still comes */
		if (!w.play && !w.s.fading && !w.s.asked) ashow_wait(&w.s, now - pass);
		keys_step(&w, now, now - pass);
		pass = now;
		step(&w, now);
#ifdef ZYPEROS_DESK
		desk_note_focus("Album Slideshow", w.s.at, w.it[w.s.at]->path);
#endif
		/* A still picture is one drawn frame: drawn again as it changes, and
		 * once a second for the bar of a level */
		if (w.s.fading || w.came || !last || now - last >= 1000 || plat_osd_until() != UINT32_MAX) {
			draw(&w, now);
			last = now ? now : 1;
			panel_leave_draw(a, 0);
			plat_draw_osd(a->r);
			plat_present();
			if (w.s.fading || w.tell.moved || w.song.moved || (w.keys > 0 && w.keys < 1)) ui_frame_rest(16);
		} else {
			plat_input_wait(16);
		}
	}
	out = place[w.s.fading ? w.s.next : w.s.at];
	music_end(&w);
	end(&w);
	g_base_page = was_page;
	g_base_ctx = was_ctx;
	free(own);
	free(it);
	free(place);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	return out;
}

/* ---- the screensaver's ---------------------------------------------------- */

static struct {
	album_reader *rd;
	album_state *st;      /* the pictures it owns, and the app for their words */
	const alb_item **it;
	show w;
	bool on;
} g_sv;

void album_saver_end(void)
{
	if (g_sv.rd) album_read_drop(g_sv.rd);
	if (g_sv.on) end(&g_sv.w);
	if (g_sv.st) {
		free(g_sv.st->it);
		free(g_sv.st->del);
		free(g_sv.st);
	}
	free(g_sv.it);
	memset(&g_sv, 0, sizeof g_sv);
}

album_saver_is album_saver_begin(app *a)
{
	int n = 0, favs = 0;
	album_state *st;

	if (!g_sv.rd && !(g_sv.rd = album_read_start(a, false))) return ALBUM_SAVER_NONE;
	if (!album_read_done(g_sv.rd, 0)) return ALBUM_SAVER_WAIT;
	if (!(st = g_sv.st = calloc(1, sizeof *st))) { album_saver_end(); return ALBUM_SAVER_NONE; }
	st->a = a;
	album_read_take(g_sv.rd, &st->it, &st->n, &st->del, &st->ndel);
	g_sv.rd = NULL;
	alb_fav_load(db_lib(), P_CARD, st->it, st->n);
	for (int i = 0; i < st->n; i++) favs += st->it[i].fav && shown(&st->it[i]);
	g_sv.it = st->n > 0 ? malloc((size_t)st->n * sizeof *g_sv.it) : NULL;
	for (int i = 0; g_sv.it && i < st->n; i++)
		if (shown(&st->it[i]) && (!favs || st->it[i].fav)) g_sv.it[n++] = &st->it[i];
	if (!n) { album_saver_end(); return ALBUM_SAVER_NONE; }
	/* Another order each time: a screensaver that starts on the same
	 * picture every minute is that picture */
	for (int i = n - 1; i > 0; i--) {
		int j = (int)(rg_random() % (unsigned)(i + 1));
		const alb_item *x = g_sv.it[i];

		g_sv.it[i] = g_sv.it[j];
		g_sv.it[j] = x;
	}
	begin(&g_sv.w, st, g_sv.it, NULL, n, 0);
	g_sv.on = true;
	fprintf(stderr, "saver: starts, Album, %d %s\n", n, favs ? "favorites" : "pictures");
	return ALBUM_SAVER_READY;
}

bool album_saver_step(app *a, unsigned now)
{
	(void)a;
	if (!g_sv.on) return false;
	texload_deliver(theme_index(), got, NULL);
	step(&g_sv.w, now);
	return g_sv.w.s.fading || g_sv.w.came;
}

void album_saver_frame(unsigned now)
{
	if (g_sv.on) draw(&g_sv.w, now);
}

void album_saver_seen(unsigned now, unsigned whole)
{
	if (!g_sv.on || !g_sv.w.whole || g_sv.w.s.fading) return;
	g_sv.w.s.since = now;
	saver_tell_next(&g_sv.w.tell, whole);
}

void album_saver_pose(float told)
{
	g_sv.w.tell.at = told;
}

bool album_saver_own_screens(void)
{
	static const char DIR[] = SHOT_DIR "/" SHOT_LAUNCHER_DIR "/";

	if (!g_sv.on) return false;
	for (int i = 0; i < g_sv.w.n; i++)
		if (g_sv.it[i]->fav || strncmp(g_sv.it[i]->path, DIR, sizeof DIR - 1)) return false;
	return true;
}

/* The tutorial's pictures: a moment of three of the games a card comes with,
 * each named as its game and by the folder of its system */
static const struct { const char *folder, *name; } STAND_IN[] = {
	{ "Genesis", "Dragon's Castle" }, { "Game Boy", "Libbet and the Magic Floor" }, { "Genesis", "Miniplanets" },
};
#define STAND_INS ((int)(sizeof STAND_IN / sizeof STAND_IN[0]))

bool album_saver_stand_in(app *a, const char *from)
{
	static char dir[1024];
	album_state *st;
	int n = 0;

	album_saver_end();
	st = g_sv.st = calloc(1, sizeof *st);
	g_sv.it = malloc(sizeof *g_sv.it * (size_t)STAND_INS);
	if (st) st->it = calloc((size_t)STAND_INS, sizeof *st->it);
	if (!st || !g_sv.it || !st->it) { album_saver_end(); return false; }
	st->a = a;
	snprintf(dir, sizeof dir, "%s", from);
	for (int i = 0; i < STAND_INS; i++) {
		alb_item *x = &st->it[n];
		char path[1536];
		time_t t = time(NULL);
		struct tm tm;

		snprintf(x->path, sizeof x->path, "%s.png", STAND_IN[i].name);
		snprintf(path, sizeof path, "%s/%s", dir, x->path);
		if (access(path, R_OK)) continue;
		localtime_r(&t, &tm);
		x->when = shot_secs(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
		x->kind = ALB_SHOT;
		x->glen = (unsigned short)strlen(STAND_IN[i].name);
		x->owner = -1;
		for (int k = 0; k < sys_kept(a); k++)
			if (!a->view[k].owner && !strcmp(a->sys.systems[k].folder, STAND_IN[i].folder)) x->owner = (short)k;
		g_sv.it[n++] = x;
	}
	st->n = n;
	if (!n) { album_saver_end(); return false; }
	begin(&g_sv.w, st, g_sv.it, NULL, n, 0);
	g_sv.w.from = dir;
	g_sv.on = true;
	fprintf(stderr, "saver: starts, Album, %d of ZyperOS's own\n", n);
	return true;
}

/* ---- a shot --------------------------------------------------------------- */

void album_show_shot(album_state *st, const char *what)
{
	const bool fade = !strcmp(what, "-fade"), keys = !strcmp(what, "-keys"), menu = !strcmp(what, "-details"), music = !strcmp(what, "-music"), song = !strcmp(what, "-song");
	static show w;
	static const alb_item **it;
	static int *place;
	static alb_item *own;

	if (!it) {
		it = calloc((size_t)st->nlist + 1, sizeof *it);
		place = calloc((size_t)st->nlist + 1, sizeof *place);
		own = own_make(st);
		if (!it || !place || (st->list_imm && !own)) return;
		begin(&w, st, it, place, gather(st, it, place, own, 0), 0);
		follow(&w);
	}
	if (fade) {
		w.s.fading = true;
		w.s.fade_at = anim_now() - DS_MS_SHOW_FADE / 2;
	}
	w.still = true;
	w.tell.at = fade ? 0 : 1;
	if (keys || menu || music || song) {
		w.page = w.was_on = w.names = true;
		w.each = 1;
		snprintf(w.music, sizeof w.music, "fav");
		w.keys = keys;
		if (menu) details(&w);
		if (music) music_show_pick(st->a, base, &w, true, w.music);
		/* A song that begins with the picture: its name, the card and the clock */
		if (song && song_line(&w, w.song_said, sizeof w.song_said)) { song_parts(&w); w.song.at = 1; }
		if (menu || music) return;
	}
	ui_fit_frame();
	draw(&w, anim_now());
}
