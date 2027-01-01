/* SPDX-License-Identifier: GPL-3.0-only */
/* Album's viewer. See src/album_view.h. */
#include "album_view.h"

#include "album_immich.h"
#include "farvid.h"
#include "immichvid.h"
#include "album_screen.h"
#include "album_show.h"
#include "albummend.h"
#include "aout_route.h"
#include "biosfile.h"
#include "clip_screen.h"
#include "corner.h"
#include "device/desk.h"
#include "ds/bottom_menu.h"
#include "ds/focus.h"
#include "ds/layout.h"
#include "ds/mark.h"
#include "hometoast.h"
#include "home.h"
#include "i18n.h"
#include "immichd.h"
#include "keyhints_draw.h"
#include "levels.h"
#include "mp4c.h"
#include "mp4video.h"
#include "nowplaying_screen.h"
#include "panel.h"
#include "private.h"
#include "shotname.h"
#include "texload.h"
#include "theme.h"
#include "ui.h"
#include "uisound.h"
#include "vidstill.h"
#include "zyperdraw.h"

#include <sys/stat.h>

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

/* A picture zoomed is read again at this side at most, so a photo shows
 * more as it grows: 2048 x 1536 is 12 MB, for the one on the screen */
#define ZOOM_SIDE 2048
/* How fast a held direction moves a zoomed picture, units a second */
#define PAN_SPEED 1100
/* How far a step's picture slides in */
#define SLIDE 110

enum { ROW_PLAY, ROW_COVER, ROW_FAV, ROW_SHOW, ROW_DELETE, ROW_RESTORE, ROW_FOREVER, ROW_SAVE, ROW_AGAIN, ROW_LOST };

typedef struct {
	album_state *st;
	int i;                        /* the place on the screen */
	bool bars_off;       /* A hid the card and the strip: until A again, or another look from the page */
	bool bars_said;      /* as the log last said it */
	bool sheet;
	bool more;                    /* X on the page: Details alone, and the page again after */
	int sel;
	unsigned sheet_at;
	SDL_Rect from;                /* the tile it grew out of, and goes back into */
	unsigned open_at, close_at;
	int slide;
	unsigned slide_at;
	/* The zoom: how many times the size it fits at (1 the whole of it),
	 * and how far its middle is from the screen's, in units. `z_*` are
	 * where the move to it began. */
	int step;
	float pan_x, pan_y;
	float z_step, z_x, z_y;
	unsigned z_at, pan_at;
	bool bars_were;               /* off before the zoom, which hides them */
	/* The picture's game, found once a picture (album_game_of) */
	int game_for, shelf, game;
	bool has_game;
	int rows[7], nrows;
	bool dead[7];
	char name[192], facts[224], bytes[24];   /* the last for one that cannot be shown, which is all there is to say of it */
	int words_for;
	/* A recording playing (src/mp4c.h, mp4c_aside): it has been asked for,
	 * it has been heard to play, it played to its end; and the last press,
	 * which the card and the band stay a moment after */
	bool video, begun, ended, cannot;
	unsigned shown;               /* last picture drawn for this item */
	/* One of the server's (src/immichvid.h): held for want of more of it, or
	 * let go again and not heard yet; held by the player's own press until it
	 * is heard to stand still, and whether it was told to; since when it is
	 * not here to play */
	bool far, held, go, still, told, away_shot;
	char requested[sizeof ((alb_item *)0)->path]; /* private copy, not the rotating item buffer */
	bool timeout, retry;         /* the old request is closed; Back is first */
	unsigned wait_at;
	unsigned press_at;
	float posed;                  /* a shot's: playing, this far through; 0 for none */
} viewer;

static float part(unsigned at, unsigned now, unsigned ms)
{
	if (!at || now - at >= ms) return 1;
	return ds_out((float)(now - at) / (float)ms);
}

/* ---- the picture -------------------------------------------------------- */

static void want(viewer *v)
{
	album_state *st = v->st;
	album_tex *x = &st->view;
	char path[1536];
	int side = (int)lroundf((float)(ZYPEROS_SCREEN_W > ZYPEROS_SCREEN_H ? ZYPEROS_SCREEN_W : ZYPEROS_SCREEN_H) * ds_focus_k());

	if (v->step > 1) side = side * v->step > ZOOM_SIDE ? ZOOM_SIDE : side * v->step;

	if (st->view_for != v->i) {
		if (x->t) SDL_DestroyTexture(x->t);
		memset(x, 0, sizeof *x);
		st->view_for = v->i;
		/* Those stepped past on a held key: the workers' ring drops its
		 * oldest when it is full, and that was a tile, never asked for
		 * again */
		texload_unwant(ALBUM_VIEW_SYS);
	}
	album_ask_again(st);
	if (album_at(st, v->i)->lost) return;
	if (x->asked || x->failed || (x->t && (x->side >= side || !album_tex_cut(x)))) return;
	/* The server's: its larger copy, once it is here; the tile's until then */
	if (st->list_imm && !album_imm_large(st, v->i, path, sizeof path)) return;
	if (!st->list_imm) album_path(album_at(st, v->i), path, sizeof path);
	st->view_side = side;
	if (!texload_running()) {
		if (x->t) SDL_DestroyTexture(x->t);
		x->t = album_load_now(st->a->r, path, side, &x->w, &x->h);
		x->side = side;
		x->failed = !x->t;
	} else if (texload_want_fit(ALBUM_VIEW_SYS, v->i, path, side)) {
		x->asked = true;
	}
}

/* A game's own frame, a pixel of it a whole number of the panel's */
static bool game_frame(const alb_item *it) { return it->kind == ALB_SHOT || it->kind == ALB_CLIP; }

/* The texture to draw now, and where the picture sits at rest, in units:
 * a screenshot at a whole number of the panel's pixels, the rest fitted */
static const album_tex *picture(viewer *v, SDL_FRect *at)
{
	album_state *st = v->st;
	const album_tex *x = st->view.t ? &st->view : v->i < st->ntex && st->tex[v->i].t ? &st->tex[v->i] : NULL;
	float k = ds_focus_k();
	int pw = (int)lroundf((float)ZYPEROS_SCREEN_W * k), ph = (int)lroundf((float)ZYPEROS_SCREEN_H * k), ow, oh;
	bool whole;

	if (!x) return NULL;
	whole = game_frame(album_at(st, v->i)) && (x == &st->view || !album_tex_cut(x));
	/* A recording at the shape its game was shown at, as it plays */
	if (album_at(st, v->i)->kind == ALB_VIDEO && album_at(st, v->i)->vw) alb_fit(album_at(st, v->i)->vw, album_at(st, v->i)->vh, pw, ph, false, &ow, &oh);
	else alb_fit(x->w, x->h, pw, ph, whole, &ow, &oh);
	at->w = (float)ow / k;
	at->h = (float)oh / k;
	at->x = ((float)ZYPEROS_SCREEN_W - at->w) / 2;
	at->y = ((float)ZYPEROS_SCREEN_H - at->h) / 2;
	return x;
}

/* ---- a recording -------------------------------------------------------- */

/* A clip that A plays on the clips' player: on the card, not among the deleted. A
 * recording of the server's or a deleted one plays in its place here (is_video). */
static bool is_clip(const viewer *v)
{
	const alb_item *it = album_at(v->st, v->i);

	return (it->kind == ALB_CLIP || (it->kind == ALB_VIDEO && !it->lost)) && !v->st->list_del && !v->st->list_imm;
}

static bool is_video(const viewer *v)
{
	return album_at(v->st, v->i)->kind == ALB_VIDEO && !is_clip(v);
}

/* Playing now, or asked to */
static bool video_moves(const viewer *v)
{
	return v->posed > 0 || (v->video && !v->ended && !v->cannot && !v->still && (v->held || v->go || mp4c_playing() || mp4c_waiting()));
}

/* A refresh follows the focused ID to its new place, or chooses a
 * neighbour if the item vanished. Never play that neighbour on Retry. */
static bool same_video(const viewer *v)
{
	const album_state *st = v->st;
	const alb_item *it;

	if (!st->list_imm || v->i < 0 || v->i >= st->nlist) return false;
	it = album_at(st, v->i);
	return it->kind == ALB_VIDEO && !strcmp(it->path, v->requested);
}

static void video_play(viewer *v)
{
	const alb_item *it = album_at(v->st, v->i);
	char path[320];

	v->timeout = v->retry = false;
	v->far = v->st->list_imm;
	v->held = v->go = v->still = v->told = false;
	v->wait_at = 0;
	if (v->far) {
		snprintf(v->requested, sizeof v->requested, "%s", it->path);
		if (!immvid_open(it->path + strlen(ALB_IMMICH_PATH), path, sizeof path)) {
			v->video = v->cannot = true;
			return;
		}
	} else if (it->days > 0) snprintf(path, sizeof path, "%s/%s", ALB_DELETED_DIR, it->path);
	else snprintf(path, sizeof path, "%s", it->path);
	/* The place MP4 is at is written before its queue makes way */
	if (!v->video) book_keep(true);
	v->video = true;
	v->begun = v->ended = v->cannot = false;
	/* Before it plays: its sound waits for a picture that is looked at */
	mp4c_video_show(true);
	mp4c_aside(path);
	fprintf(stderr, "album: plays [%s]\n", path);
}

/* The recording stops, and what MP4 played before it is back as it was */
static void video_stop(viewer *v)
{
	if (!v->video) return;
	v->video = false;
	v->shown = 0;
	mp4c_video_show(false);
	mp4c_aside_end();
	/* After the player has its next word: its reads of this one end by that */
	if (v->far) farvid_close();
	v->far = v->held = v->go = v->still = v->told = false;
	v->wait_at = 0;
	fprintf(stderr, "album: video off\n");
}

/* It moves, and is to stand still. One of the server's that is not open yet
 * has nothing to hold: it is off again. Any other is told once, as soon as
 * it has answered what it was asked before, and nothing else is asked of it
 * until it stands still. */
static void video_hold(viewer *v)
{
	if (!v->far) mp4c_toggle();
	else if (mp4c_waiting() && !v->begun) video_stop(v);
	else {
		/* Held for want of more, it was told already */
		farvid_playback(true, false);
		v->still = true;
		v->told = v->held || v->go;
		v->held = v->go = false;
	}
}

/* A, on a recording: plays it, holds it, goes on; from the start once it
 * played through */
static void video_press(viewer *v)
{
	if (!v->video || v->ended || v->cannot) video_play(v);
	else if (v->still) {
		/* On again: after the PAUSE, if that is on its way */
		farvid_playback(false, false);
		v->go = v->told;
		v->still = v->told = false;
	}
	else if (video_moves(v)) video_hold(v);
	else {
		if (v->far) farvid_playback(false, false);
		mp4c_toggle();
	}
}

/* One of the server's: held before what is here ends, since the sound and the
 * picture would each stop where its own is out, and on again by itself */
static void far_tick(viewer *v)
{
	const mu_now *n = mp4c_now();
	bool lack;

	if (v->still) {
		v->wait_at = 0;
		if (mp4c_waiting()) return;
		if (n->state != MU_PLAYING) v->still = v->told = false;
		else if (!v->told) {
			mp4c_toggle();
			v->told = true;
		}
		return;
	}
	lack = farvid_short(n->len > 0 ? n->len : (double)album_at(v->st, v->i)->ms / 1000, v->held);

	if (v->held && !lack) {
		/* A pending automatic resume can still report PAUSED. Only
		 * video_hold suspends the deadline for a manual pause. */
		farvid_playback(false, false);
		v->held = false;
		v->go = true;
	} else if (!v->held && !v->go && lack && n->state == MU_PLAYING && !mp4c_waiting()) {
		mp4c_toggle();
		v->held = true;
		farvid_playback(false, true);
		fprintf(stderr, "album: video waits for the server\n");
	}
	if (v->go && n->state == MU_PAUSED && !mp4c_waiting()) {
		mp4c_toggle();
		v->go = false;
	}
	if (!v->held && !mp4c_waiting()) v->wait_at = 0;
	else if (!v->wait_at) v->wait_at = anim_now() ? anim_now() : 1;
}

/* Once a pass: its end, and a file the player could not open */
static void video_tick(viewer *v)
{
	const mu_now *n = mp4c_now();

	if (!v->video) return;
	if (v->far && farvid_now() == FARVID_TIMEOUT) {
		v->timeout = true;
		v->retry = v->sheet = false;
		video_stop(v);
		return;
	}
	if (v->ended || v->cannot) return;
	if (v->far) far_tick(v);
	if (n->state == MU_PLAYING) v->begun = true;
	if (mp4c_waiting() || n->state != MU_STOPPED) return;
	/* What was here played, and the server gives no more of it */
	if (v->begun && !(v->far && farvid_now() == FARVID_NO)) v->ended = true;
	else v->cannot = true;
	v->press_at = anim_now();
	fprintf(stderr, "album: video %s\n", v->ended ? "ended" : "cannot be played");
}

/* How far it is, 0 to 1 */
static float video_part(const viewer *v)
{
	const mu_now *n = mp4c_now();
	const double len = n->len > 0 ? n->len : (double)album_at(v->st, v->i)->ms / 1000;
	double at = mp4c_at_live();

	if (v->posed > 0) return v->posed;
	if (v->ended) return 1;
	if (!v->video || len <= 0) return 0;
	return (float)(at < 0 ? 0 : at > len ? 1 : at / len);
}

static float mix(float a, float b, float t)
{
	return a + (b - a) * t;
}

/* ---- the zoom ----------------------------------------------------------- */

/* The middle's way from the screen's, kept where the picture covers the
 * screen on each side it is larger on */
static void pan_keep(viewer *v)
{
	SDL_FRect at;
	float mx, my;

	if (!picture(v, &at)) return;
	mx = (float)alb_pan_most((int)lroundf(at.w * (float)v->step), ZYPEROS_SCREEN_W);
	my = (float)alb_pan_most((int)lroundf(at.h * (float)v->step), ZYPEROS_SCREEN_H);
	v->pan_x = v->pan_x > mx ? mx : v->pan_x < -mx ? -mx : v->pan_x;
	v->pan_y = v->pan_y > my ? my : v->pan_y < -my ? -my : v->pan_y;
}

static void zoom_step(viewer *v, int to)
{
	unsigned now = anim_now();
	float t = part(v->z_at, now, DS_MS_MOVE);

	v->z_step = mix(v->z_step, (float)v->step, t);
	v->z_x = mix(v->z_x, v->pan_x, t);
	v->z_y = mix(v->z_y, v->pan_y, t);
	v->z_at = now ? now : 1;
	/* The bars are out of the way of a picture looked at closely, and back
	 * with the whole of it, if they were there */
	if (v->step == 1) {
		v->bars_were = v->bars_off;
		v->bars_off = true;
	} else if (to == 1) {
		v->bars_off = v->bars_were;
	}
	v->pan_x = v->pan_x * (float)to / (float)v->step;
	v->pan_y = v->pan_y * (float)to / (float)v->step;
	v->step = to;
	pan_keep(v);
	fprintf(stderr, "album: picture at %dx\n", to);
}

/* The whole picture again, at once: another one came */
static void zoom_rest(viewer *v)
{
	if (v->step > 1) v->bars_off = v->bars_were;
	v->step = 1;
	v->z_step = 1;
	v->pan_x = v->pan_y = v->z_x = v->z_y = 0;
	v->z_at = 0;
}

/* A held direction moves a zoomed picture under the screen, on both axes at
 * once; one that cannot move is heard on its press */
static void pan(viewer *v)
{
	const in_state *in = &v->st->a->in;
	unsigned now = anim_now();
	float d = (float)(now - v->pan_at > 50 ? 50 : now - v->pan_at) * PAN_SPEED / 1000, x = v->pan_x, y = v->pan_y;
	int dx = (in->down[IN_LEFT] != 0) - (in->down[IN_RIGHT] != 0), dy = (in->down[IN_UP] != 0) - (in->down[IN_DOWN] != 0);

	v->pan_at = now;
	if (!dx && !dy) return;
	v->pan_x += (float)dx * d;
	v->pan_y += (float)dy * d;
	pan_keep(v);
	if (d > 0 && v->pan_x == x && v->pan_y == y &&
	    (in->pressed[IN_LEFT] || in->pressed[IN_RIGHT] || in->pressed[IN_UP] || in->pressed[IN_DOWN]))
		uisound_play(DS_SOUND_EDGE);
}

/* ---- the sheet's rows --------------------------------------------------- */

static void rows_for(viewer *v)
{
	album_state *st = v->st;
	const alb_item *it = album_at(st, v->i);

	if (v->game_for != v->i) {
		v->has_game = !st->list_del && album_game_of(st, it, &v->shelf, &v->game);
		v->game_for = v->i;
	}
	v->nrows = 0;
	memset(v->dead, 0, sizeof v->dead);
	if (st->list_imm) {
		v->rows[v->nrows++] = ROW_SAVE;
		v->rows[v->nrows++] = ROW_SHOW;
		return;
	}
	if (st->list_del) {
		v->rows[v->nrows++] = ROW_RESTORE;
		v->rows[v->nrows++] = ROW_FOREVER;
		return;
	}
	if (it->lost == ALB_MENDING) return;      /* nothing until it is one thing or the other */
	if (it->lost) {
		v->rows[v->nrows++] = ROW_AGAIN;
		v->rows[v->nrows++] = ROW_LOST;
		return;
	}
	if (alb_of_game(it) && it->owner >= 0) {
		/* A game of a system turned off the home has no shelf to start
		 * from: its screenshots are here, and its cover can be set */
		v->dead[v->nrows] = !v->has_game || v->shelf >= st->a->sys.count;
		v->rows[v->nrows++] = ROW_PLAY;
		if (it->kind == ALB_SHOT) {
			v->dead[v->nrows] = !v->has_game;
			v->rows[v->nrows++] = ROW_COVER;
		}
	} else if (it->kind == ALB_PIC && v->has_game) {
		v->rows[v->nrows++] = ROW_COVER;       /* a cover of its game's, given back */
	}
	v->rows[v->nrows++] = ROW_FAV;
	v->rows[v->nrows++] = ROW_SHOW;
	v->rows[v->nrows++] = ROW_DELETE;
}

static const char *row_word(const viewer *v, int row)
{
	switch (row) {
	case ROW_PLAY: return T(S_ALBUM_PLAY);
	case ROW_COVER: return T(S_MEDIA_USE);
	case ROW_FAV: return T(album_at(v->st, v->i)->fav ? S_ALBUM_FAV_REMOVE : S_ALBUM_FAV_ADD);
	case ROW_SHOW: return T(S_ALBUM_SHOW);
	case ROW_AGAIN: return T(S_UPDATE_TRY_AGAIN);
	case ROW_LOST:
	case ROW_DELETE: return T(S_GAMEMENU_DELETE_YES);
	case ROW_RESTORE: return T(S_ALBUM_RESTORE);
	case ROW_SAVE: return T(S_IMMICH_SAVE);
	default: return T(S_ALBUM_FOREVER);
	}
}

/* ---- the frame ---------------------------------------------------------- */

static void words(viewer *v)
{
	if (v->words_for == v->i) return;
	album_words(v->st, album_at(v->st, v->i), v->name, sizeof v->name, v->facts, sizeof v->facts);
	v->bytes[0] = '\0';
	if (album_at(v->st, v->i)->lost) {
		char p[1536];
		struct stat is;

		album_path(album_at(v->st, v->i), p, sizeof p);
		if (stat(p, &is) == 0) bios_size_text((unsigned long long)is.st_size, v->bytes, sizeof v->bytes);
	}
	v->words_for = v->i;
}

/* The strip's pictures either side of the one on the screen: as far as the
 * band goes, eight on a 4:3 canvas and thirteen on the Smart Pro's */
#define STRIP_NEAR (DS_ALBUM_STRIP_ON / 2 + 6 + DS_ALBUM_STRIP / 2)   /* the first's middle from its middle */
#define STRIP_STEP (DS_ALBUM_STRIP + 6)
#define STRIP_HALF 8
static int strip_half(void) { return canvas_row_half(STRIP_NEAR, STRIP_STEP, DS_ALBUM_STRIP, STRIP_HALF); }

static void draw_bars(viewer *v)
{
	album_state *st = v->st;
	SDL_Renderer *r = st->a->r;
	TTF_Font *title = ui_face_at(32, true), *meta = page_font(PAGE_META);
	/* Its own: the strip asks for more of the server's than are kept at once
	 * (album_imm_item) */
	const alb_item one = *album_at(st, v->i), *it = &one;
	int W = ZYPEROS_SCREEN_W, H = ZYPEROS_SCREEN_H, band = H - DS_ALBUM_BAND_H, nf = 0, nw, fw, cw, x;
	const int in = DS_ALBUM_BAR_IN;
	SDL_Color plate = ui_col(theme()->surface, 237);
	char name[192], place[48], zoom[24];
	key_hint hints[4];
	ui_glyph cloud = album_backup_mark(it);

	/* The card: the name, and under it the system and when */
	ui_fit_text(title, v->name, name, sizeof name, W - 340);
	nw = ui_text_width(title, name) + (it->fav && !st->list_del ? 38 : 0);
	fw = ui_text_width(meta, v->facts) + (cloud != UI_GLYPH_COUNT ? 40 : 0);
	cw = (nw > fw ? nw : fw) + 2 * DS_ALBUM_NAME_PAD;
	ui_round_rect(r, &(SDL_Rect){ in, in, cw, DS_ALBUM_NAME_H }, 18, plate);
	x = in + DS_ALBUM_NAME_PAD;
	if (it->fav && !st->list_del) {
		draw_heart(r, (float)x + 12, (float)(in + DS_ALBUM_NAME_AT), 12, ui_col(theme()->favorite, 255));
		x += 38;
	}
	ui_text(r, title, name, x, ui_cap_y(title, in + DS_ALBUM_NAME_AT), -1, UI_TEXT);
	ui_text(r, meta, v->facts, in + DS_ALBUM_NAME_PAD, ui_cap_y(meta, in + DS_ALBUM_FACTS_AT), -1, UI_TEXT_DIM);
	if (cloud != UI_GLYPH_COUNT) ui_glyph_draw(r, cloud, in + DS_ALBUM_NAME_PAD + fw - 14, in + DS_ALBUM_FACTS_AT, 28, UI_TEXT_DIM);
	/* Its place among those in sight */
	if (st->list_imm) album_imm_place(st, v->i, place, sizeof place);
	else snprintf(place, sizeof place, "%d / %d", v->i + 1, st->nlist);
	fw = ui_text_width(meta, place);
	corner_taken(W - in - fw - 40);
	ui_round_rect(r, &(SDL_Rect){ W - in - fw - 40, in, fw + 40, DS_ALBUM_COUNT_H }, 18, plate);
	ui_text(r, meta, place, W - in - 20, ui_cap_y(meta, in + DS_ALBUM_COUNT_H / 2), 1, UI_TEXT_DIM);

	/* The band: the strip of pictures either side, the one on screen larger */
	ui_round_rect(r, &(SDL_Rect){ 0, band, W, DS_ALBUM_BAND_H }, 0, plate);
	/* Where a recording is, along the band's top, a track from side to side
	 * filled to there; and its times at the strip's two ends, which end
	 * short of them */
	if (it->kind == ALB_VIDEO && !it->lost) {
		const int bx = DS_ALBUM_SIDE, bw = W - 2 * DS_ALBUM_SIDE, by = band - DS_BAR / 2, my = band + 12 + DS_ALBUM_STRIP_ON / 2;
		const float at = video_part(v);
		const int fill = (int)lroundf((float)bw * at);
		char t[24];
		int l = bx, e = bx + bw;

		ui_round_rect(r, &(SDL_Rect){ bx, by, bw, DS_BAR }, DS_BAR / 2, ui_col(theme()->track, 255));
		if (fill >= DS_BAR) ui_round_rect(r, &(SDL_Rect){ bx, by, fill, DS_BAR }, DS_BAR / 2, ui_col(theme()->accent_ink, 255));
		if (it->ms) {
			vidstill_time(it->ms, t, sizeof t);
			ui_text(r, meta, t, e, ui_cap_y(meta, my), 1, UI_TEXT_DIM);
			/* As wide as the length is, so the strip holds still */
			l += ui_text_width(meta, t) + 20;
			e -= ui_text_width(meta, t) + 20;
			vidstill_time((long)((float)it->ms * at), t, sizeof t);
			ui_text(r, meta, t, bx, ui_cap_y(meta, my), -1, UI_TEXT_DIM);
		}
		SDL_RenderSetClipRect(r, &(SDL_Rect){ l, band, e - l, DS_ALBUM_BAND_H });
	}
	for (int d = -strip_half(); d <= strip_half(); d++) {
		int j = v->i + d, s = d ? DS_ALBUM_STRIP : DS_ALBUM_STRIP_ON, cy = band + 12 + DS_ALBUM_STRIP_ON / 2;
		int cx = W / 2 + (d ? (d > 0 ? 1 : -1) * (STRIP_NEAR + (abs(d) - 1) * STRIP_STEP) : 0);
		SDL_Rect q = { cx - s / 2, cy - s / 2, s, s };

		if (j < 0 || j >= st->nlist || q.x + s < 0 || q.x > W) continue;
		if (!d) ui_round_rect(r, &(SDL_Rect){ q.x - 4, q.y - 4, s + 8, s + 8 }, 6, ui_col(theme()->accent_ink, 255));
		album_tile_draw(st, j, &q);
	}
	SDL_RenderSetClipRect(r, NULL);
	hints[nf++] = (key_hint){ "B", T(S_GAMES_BACK) };
	snprintf(zoom, sizeof zoom, "%s/%s", abk_name(st->keys.key[ABK_OUT]), abk_name(st->keys.key[ABK_IN]));
	if (it->kind != ALB_VIDEO) hints[nf++] = (key_hint){ zoom, T(S_ALBUM_ZOOM) };
	if (it->lost != ALB_MENDING) hints[nf++] = (key_hint){ "X", T(S_GAMES_DETAILS) };
	if (it->lost != ALB_MENDING)
		hints[nf++] = (key_hint){ "A", T(it->lost ? S_UPDATE_TRY_AGAIN : is_clip(v) ? S_MP4_HINT_PLAY : it->kind != ALB_VIDEO ? S_ALBUM_HIDE_BARS : video_moves(v) ? S_MP4_HINT_PAUSE : S_MP4_HINT_PLAY) };
	keyhints_draw(r, hints, nf, DS_ALBUM_SIDE, W - DS_ALBUM_SIDE, H - (768 - DS_FOOT_Y), KEYHINTS_SPREAD, true, 255);
}

static void draw_sheet(viewer *v, unsigned now)
{
	album_state *st = v->st;
	const alb_item *it = album_at(st, v->i);
	ds_bottom_row row[sizeof v->rows / sizeof *v->rows];
	ds_bottom_menu m = { .title = v->name, .nlines = 2, .row = row, .nrows = v->nrows, .sel = v->sel, .at = v->sheet_at };
	char size[320], where[320];

	if (game_frame(it) && st->view.t && st->view_for == v->i)
		snprintf(size, sizeof size, "%s \xc2\xb7 %d \xc3\x97 %d", v->facts, st->view.w, st->view.h);
	else
		snprintf(size, sizeof size, "%s%s%s", v->facts, v->bytes[0] ? " \xc2\xb7 " : "", v->bytes);
	if (st->list_del) snprintf(where, sizeof where, TN(S_ALBUM_IN_DELETED, it->days), it->days);
	else snprintf(where, sizeof where, "%s", st->list_imm ? T(S_IMMICH_IN_IMMICH) : album_backup_where(it));
	m.line[0] = size;
	m.line[1] = where;
	for (int k = 0; k < v->nrows; k++) row[k] = (ds_bottom_row){ row_word(v, v->rows[k]), v->dead[k], NULL };
	ds_bottom_menu_draw(st->a->r, &m, now);
}

/* What A asked for is on its way: the play mark's disc, with a ring that turns
 * (ds_wait_ring). Shown after a moment, so a server at home shows none of it. With no answer
 * it says whose. */
#define WAIT_SHOW_MS 400
static void draw_wait(viewer *v, unsigned now)
{
	SDL_Renderer *r = v->st->a->r;
	const int cy = ZYPEROS_SCREEN_H / 2;

	ds_wait_ring(r, ZYPEROS_SCREEN_W / 2, cy, now);
	if (farvid_now() == FARVID_AWAY || v->away_shot) {
		TTF_Font *f = ui_font(UI_F_META);
		char why[96];
		int w;

		snprintf(why, sizeof why, T(S_SHARE_WAITING_FOR), "Immich");
		w = ui_text_width(f, why) + 56;

		ui_round_rect(r, &(SDL_Rect){ (ZYPEROS_SCREEN_W - w) / 2, cy + 52 + 20, w, 68 }, 18, ui_col(theme()->surface, 237));
		ui_text(r, f, why, ZYPEROS_SCREEN_W / 2, ui_cap_y(f, cy + 52 + 20 + 34), 0, UI_TEXT);
	}
}

static void play_mark(SDL_Renderer *r)
{
	const int cx = ZYPEROS_SCREEN_W / 2, cy = ZYPEROS_SCREEN_H / 2;

	ui_round_rect(r, &(SDL_Rect){ cx - 52, cy - 52, 104, 104 }, 52, (SDL_Color){ 0, 0, 0, 150 });
	album_play_mark(r, (float)cx - 16, (float)cy, 44, (SDL_Color){ 255, 255, 255, 255 });
}

static void view_draw(viewer *v)
{
	album_state *st = v->st;
	SDL_Renderer *r = st->a->r;
	unsigned now = anim_now();
	int W = ZYPEROS_SCREEN_W, H = ZYPEROS_SCREEN_H;
	float t = v->close_at ? 1 - part(v->close_at, now, DS_MS_MOVE) : part(v->open_at, now, DS_MS_MOVE);
	float st_ = part(v->slide_at, now, DS_MS_MOVE);
	const album_tex *x;
	SDL_FRect at;
	unsigned shown = v->shown;
	SDL_Texture *vt = NULL;
	SDL_Rect vs;
	/* A recording's card and band go a moment after the last press while it
	 * plays, and stay while it is held or done */
	const bool away = video_moves(v) && now - v->press_at >= DS_MS_HOLD_CONTROLS;

	if (alb_from_immich(album_at(st, v->i))) private_mark();
	want(v);
	words(v);
	if (v->video) {
		vt = mp4v_album_texture(r, &vs, v->begun || v->ended, mp4c_aside_play(), &shown);
	} else if (v->posed > 0) {
		if (!mp4v_texture(NULL)) mp4v_test_picture(r, 256, 224);
		vt = mp4v_texture(&vs);
	}
	/* The page under it while it grows out of its tile, or goes back */
	if (t < 1) album_draw_page(st);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	SDL_SetRenderDrawColor(r, theme()->ink.r, theme()->ink.g, theme()->ink.b, (Uint8)lroundf(255 * t));
	SDL_RenderFillRect(r, &(SDL_Rect){ 0, 0, W, H });
	if (t >= 1) {                  /* the ink covers what was drawn */
		ui_fit_frame();
		corner_none();
	}

	x = picture(v, &at);
	/* The still owns the tile transition. A decoded frame has its own
	 * dimensions, sample aspect ratio and turn, even when a preview
	 * with a different shape is cached. */
	if (vt && t >= 1) {
		const SDL_Rect fit = mp4v_fit((SDL_Rect){ 0, 0, W, H });
		const SDL_FRect dst = { (float)fit.x, (float)fit.y, (float)fit.w, (float)fit.h };

		SDL_SetTextureScaleMode(vt, SDL_ScaleModeLinear);
		if (plat_copy_turned(r, vt, &vs, dst, 0) == 0) v->shown = shown;
	} else if (x) {
		SDL_Rect src = { 0, 0, x->w, x->h };
		SDL_FRect dst = at;
		bool larger;

		if (t < 1) {
			/* From its tile, the middle square of it, to the whole of it */
			int sq = x->w < x->h ? x->w : x->h;

			src.x = (int)lroundf(mix((float)(x->w - sq) / 2, 0, t));
			src.y = (int)lroundf(mix((float)(x->h - sq) / 2, 0, t));
			src.w = (int)lroundf(mix((float)sq, (float)x->w, t));
			src.h = (int)lroundf(mix((float)sq, (float)x->h, t));
			dst.x = mix((float)v->from.x, at.x, t);
			dst.y = mix((float)v->from.y, at.y, t);
			dst.w = mix((float)v->from.w, at.w, t);
			dst.h = mix((float)v->from.h, at.h, t);
		}
		if (v->step > 1 || v->z_at) {
			float z = part(v->z_at, now, DS_MS_MOVE), s = mix(v->z_step, (float)v->step, z);

			dst.x = (float)W / 2 + mix(v->z_x, v->pan_x, z) - dst.w * s / 2;
			dst.y = (float)H / 2 + mix(v->z_y, v->pan_y, z) - dst.h * s / 2;
			dst.w *= s;
			dst.h *= s;
			if (z >= 1 && v->step == 1) v->z_at = 0;
		}
		dst.x += (float)(v->slide * SLIDE) * (1 - st_);
		larger = dst.w * ds_focus_k() >= (float)src.w;
		SDL_SetTextureScaleMode(x->t, larger && game_frame(album_at(st, v->i)) ? SDL_ScaleModeNearest : SDL_ScaleModeLinear);
		SDL_SetTextureAlphaMod(x->t, (Uint8)lroundf(64 + 191 * st_));
		SDL_RenderCopyF(r, x->t, &src, &dst);
		SDL_SetTextureAlphaMod(x->t, 255);
	} else if (st->view.failed && st->view_for == v->i && !is_video(v)) {
		TTF_Font *f = ui_font(UI_F_META);

		ui_text(r, f, T(S_ALBUM_CANNOT_SHOW), W / 2, ui_cap_y(f, H / 2), 0, (SDL_Color){ 228, 226, 216, 255 });
	}
	/* Nothing of it here yet: its color, in a photo's shape */
	if (!x && !vt && st->list_imm) ui_round_rect(r, &(SDL_Rect){ (W - H * 4 / 3) / 2, 0, H * 4 / 3, H }, 0, album_imm_color(st, v->i));
	if (t >= 1 && v->timeout) {
		const menu_row choices[] = { { T(S_GAMES_BACK), NULL, true }, { T(S_UPDATE_TRY_AGAIN), NULL, true } };
		char heading[320];

		snprintf(heading, sizeof heading, "%s\n%s", immichd_network() ? "Immich" : album_imm_reason(),
		         T(S_IMMICH_VIDEO_STALLED));
		ui_scrim(r, 0);
		menu_draw(st->a, heading, choices, 2, v->retry, menu_std_width(st->a), ZYPEROS_ACCENT);
		return;
	}
	if (t >= 1 && st->list_imm && !v->sheet && !away) {
		/* A cached preview is no evidence of a working connection. */
		const char *why = album_imm_pill(st);

		if (why) {
			TTF_Font *f = ui_face_at(26, false);
			const int y = DS_ALBUM_BAR_IN + DS_ALBUM_NAME_H + DS_GRID;
			const int w = ui_text_width(f, why) + 32;
			ui_round_rect(r, &(SDL_Rect){ W - DS_ALBUM_BAR_IN - w, y, w, 42 }, 21, ui_col(theme()->surface, 237));
			ui_text(r, f, why, W - DS_ALBUM_BAR_IN - 16, ui_cap_y(f, y + 21), 1, UI_TEXT_SOFT);
		}
	}
	if (t >= 1 && is_video(v) && !v->sheet) {
		if (v->cannot || album_at(st, v->i)->lost) {
			TTF_Font *f = ui_font(UI_F_META);
			const alb_item *it = album_at(st, v->i);
			const char *why = T(it->lost != ALB_MENDING ? v->cannot ? S_ALBUM_VIDEO_CANNOT : S_ALBUM_BROKEN :
			                    albmend_waits(it->path) ? S_ALBUM_MEND_WAIT : S_ALBUM_MENDING);
			const int w = ui_text_width(f, why) + 56;

			ui_round_rect(r, &(SDL_Rect){ (W - w) / 2, H / 2 - 34, w, 68 }, 18, ui_col(theme()->surface, 237));
			ui_text(r, f, why, W / 2, ui_cap_y(f, H / 2), 0, UI_TEXT);
		} else if (v->wait_at && now - v->wait_at >= WAIT_SHOW_MS) {
			draw_wait(v, now);
		} else if (!video_moves(v)) {
			/* Not moving: the mark in the middle that A plays it */
			play_mark(r);
		}
	}
	/* A clip as a recording that stands: A plays it */
	if (t >= 1 && is_clip(v) && !v->sheet && v->step == 1) play_mark(r);
	if (t >= 1 && !away && !v->more && (!v->bars_off || v->sheet)) draw_bars(v);
	/* As over a video of MP4's: too big for this handheld, or no picture of it */
	if (vt && v->far && !v->sheet)
		np_video_notice(r, &(SDL_Rect){ 0, away || v->bars_off ? H : H - (768 - DS_FOOT_Y) - DS_ALBUM_BAND_H, W, 0 }, mp4c_now(), away ? 0 : 255);
	if (v->sheet) {
		rows_for(v);
		draw_sheet(v, now);
	}
}

static void view_base(app *a, void *ctx)
{
	(void)a;
	view_draw(ctx);
}

/* ---- the keys ----------------------------------------------------------- */

static long key_of(const album_state *st, int j)
{
	alb_head h;

	/* A day each, whatever its age and the grid's zoom */
	alb_head_of(album_at(st, j)->when, album_now(), ALB_G_DAYS, &h);
	return h.key;
}

static void step_to(viewer *v, int to, in_button b)
{
	step_sound(v->st->a, b, v->i, to);
	v->slide = to > v->i ? 1 : -1;
	v->slide_at = anim_now();
	video_stop(v);
	v->i = to;
	zoom_rest(v);
	album_focus(v->st, to);
}

/* After something left the list: the place kept, or the last one. False
 * when nothing is left to show. */
static bool settle(viewer *v)
{
	album_state *st = v->st;

	if (!st->nlist || !pictures_in_sight(st)) return false;
	if (v->i >= st->nlist) v->i = st->nlist - 1;
	zoom_rest(v);
	album_focus(st, v->i);
	v->words_for = v->game_for = -1;
	v->slide = 1;
	v->slide_at = anim_now();
	return true;
}

/* A row of the sheet, or START's on the picture. 1: done and still here;
 * 0: nothing is left to show; ALBUM_VIEW_PLAY: the game starts. */
static int act(viewer *v, int row)
{
	album_state *st = v->st;
	app *a = st->a;
	int n = st->nlist;

	switch (row) {
	case ROW_SAVE:
		if (album_imm_save(st, v->i)) v->sheet = false;
		return 1;
	case ROW_PLAY:
		if (!v->has_game || v->shelf >= a->sys.count) { uisound_play(DS_SOUND_DENY); return 1; }
		uisound_play(DS_SOUND_ACCEPT);
		video_stop(v);
		st->play_shelf = v->shelf;
		st->play_game = v->game;
		return ALBUM_VIEW_PLAY;
	case ROW_COVER:
		if (!v->has_game || !album_do_cover(st, v->i, v->shelf, v->game)) { uisound_play(DS_SOUND_DENY); return 1; }
		uisound_play(DS_SOUND_ACCEPT);
		v->sheet = false;
		return 1;
	case ROW_FAV:
		if (!album_do_fav(st, v->i)) return 1;
		v->sheet = false;
		/* The picture stays, but for in Favorites, which it left */
		if (st->nlist == n) return 1;
		return settle(v) ? 1 : 0;
	case ROW_SHOW: {
		int to;

		/* In Recently Deleted there is nothing to show */
		if (st->list_del) { uisound_play(DS_SOUND_DENY); return 1; }
		uisound_play(DS_SOUND_ACCEPT);
		v->sheet = false;
		/* The slideshow is of pictures: a recording stops for it */
		video_stop(v);
		to = album_show(st, v->i);
		zoom_rest(v);
		v->i = to;
		album_focus(st, to);
		v->words_for = v->game_for = -1;
		return 1;
	}
	case ROW_DELETE:
		video_stop(v);
		if (!album_do_delete(st, v->i)) return 1;
		v->sheet = false;
		return settle(v) ? 1 : 0;
	case ROW_AGAIN:
		if (!album_do_again(st, v->i)) return 1;
		v->sheet = false;
		v->words_for = -1;
		return 1;
	case ROW_LOST:
		if (!album_do_delete_lost(st, v->i) || !a->running) return 1;
		v->sheet = false;
		return settle(v) ? 1 : 0;
	case ROW_RESTORE:
		video_stop(v);
		if (!album_do_restore(st, v->i)) return 1;
		v->sheet = false;
		return settle(v) ? 1 : 0;
	default:
		video_stop(v);
		if (!album_do_forever(st, v->i) || !a->running) return 1;
		v->sheet = false;
		return settle(v) ? 1 : 0;
	}
}

static void sheet_open(viewer *v)
{
	v->sheet = true;
	v->sel = 0;
	v->sheet_at = anim_now();
	/* Deleting it may be next, and its question says whether Immich has it */
	if (!v->st->list_imm) {
		const alb_item *it = album_at(v->st, v->i);
		char file[1536];

		album_path(it, file, sizeof file);
		immichd_seek(it->path, file);
	}
}

/* This pass's keys: 1 to go on, 0 when the list emptied, ALBUM_VIEW_PLAY,
 * 2 for B, or 3 for the page at once: Details were opened from it, and are done */
static int view_keys(viewer *v)
{
	album_state *st = v->st;
	app *a = st->a;
	in_state *in = &a->in;
	const abk_keys *k = &st->keys;
	int n = st->nlist;

	if (v->timeout) {
		if (!same_video(v)) return 2;
		if (in->pressed[IN_BACK] || (in->pressed[IN_ACCEPT] && !v->retry)) {
			uisound_play(DS_SOUND_BACK);
			return 2;
		}
		if (in->pressed[IN_ACCEPT]) {
			uisound_play(DS_SOUND_ACCEPT);
			v->press_at = anim_now();
			video_play(v);
		} else if (in->pressed[IN_UP] || in->pressed[IN_DOWN]) {
			uisound_play(DS_SOUND_MOVE);
			v->retry = !v->retry;
		}
		return 1;
	}
	if (v->sheet) {
		rows_for(v);
		const int ud = in_repeat_axis(in, IN_UP, IN_DOWN);

		if (ud) {
			int to = (v->sel + ud + v->nrows) % v->nrows;

			step_sound(a, in->pressed[IN_UP] || in->held[IN_UP] ? IN_UP : IN_DOWN, v->sel, to);
			v->sel = to;
		} else if (in->pressed[IN_ACCEPT]) {
			int k = act(v, v->rows[v->sel]);

			return k == 1 && v->more && !v->sheet ? 3 : k;
		} else if (in->pressed[IN_BACK] || in->pressed[IN_X] || in->pressed[IN_MENU]) {
			uisound_play(DS_SOUND_BACK);
			v->sheet = false;
			return v->more ? 2 : 1;
		}
		return 1;
	}
	if (is_video(v)) {
		/* Bars that went by themselves, as it plays, are back at a press,
		 * which does what it does. Bars that A hid are not. */
		for (int b = 0; b < IN_COUNT; b++)
			if (in->pressed[b]) v->press_at = anim_now();
		if (in->pressed[IN_ACCEPT] && album_at(st, v->i)->lost == ALB_MENDING) { uisound_play(DS_SOUND_DENY); return 1; }
		if (in->pressed[IN_ACCEPT] && album_at(st, v->i)->lost) return act(v, ROW_AGAIN);
		if (in->pressed[IN_ACCEPT]) {
			/* No sound of ours over the recording's own */
			if (!video_moves(v)) uisound_play(DS_SOUND_ACCEPT);
			v->bars_off = false;
			video_press(v);
			return 1;
		}
		if (in->pressed[k->key[ABK_IN]] || in->pressed[k->key[ABK_OUT]]) {
			uisound_play(DS_SOUND_EDGE);
			return 1;
		}
	}
	if (in->pressed[IN_ACCEPT] && is_clip(v)) {
		uisound_play(DS_SOUND_ACCEPT);
		v->i = clip_open(st, v->i);
		zoom_rest(v);
		v->words_for = v->game_for = -1;
		st->view_for = -1;
		return 1;
	}
	if (in->pressed[IN_ACCEPT]) {
		uisound_play(DS_SOUND_ACCEPT);
		v->bars_off = !v->bars_off;
		/* In a picture looked at closely too: as it is left now, the whole
		 * of it has them */
		v->bars_were = v->bars_off;
		return 1;
	}
	if (in->pressed[k->key[ABK_IN]]) {
		if (v->step >= ALB_STEPS || !st->view.t) {
			uisound_play(DS_SOUND_EDGE);
		} else {
			step_sound(a, IN_R1, 0, 1);
			zoom_step(v, v->step + 1);
		}
		return 1;
	}
	/* Farther than the whole of it is the page, as B */
	if (in->pressed[k->key[ABK_OUT]]) {
		if (v->step == 1) {
			uisound_play(DS_SOUND_BACK);
			return 2;
		}
		step_sound(a, IN_L1, 0, 1);
		zoom_step(v, v->step - 1);
		return 1;
	}
	if (v->step > 1) {
		if (in->pressed[IN_BACK]) {
			uisound_play(DS_SOUND_BACK);
			zoom_step(v, 1);
			return 1;
		}
		pan(v);
		if (in->pressed[IN_LEFT] || in->pressed[IN_RIGHT] || in->pressed[IN_UP] || in->pressed[IN_DOWN] ||
		    in->down[IN_LEFT] || in->down[IN_RIGHT] || in->down[IN_UP] || in->down[IN_DOWN]) return 1;
	}
	if (in->pressed[IN_BACK]) {
		uisound_play(DS_SOUND_BACK);
		return 2;
	}
	if (in->pressed[IN_Y] || ((in->pressed[IN_X] || in->pressed[IN_MENU]) && album_at(st, v->i)->lost == ALB_MENDING)) {
		uisound_play(DS_SOUND_DENY);
		return 1;
	}
	if (in->pressed[IN_X] || in->pressed[IN_MENU]) {
		uisound_play(DS_SOUND_ACCEPT);
		/* The sheet is over a recording that waits */
		if (video_moves(v)) video_hold(v);
		sheet_open(v);
		return 1;
	}
	const int side = in_repeat_axis(in, IN_LEFT, IN_RIGHT);

	if (side) {
		in_button b = side < 0 ? IN_LEFT : IN_RIGHT;
		int to = v->i + side;

		if (to < 0 || to >= n) { if (in->pressed[b]) uisound_play(DS_SOUND_EDGE); }
		else step_to(v, to, b);
		return 1;
	}
	if (in->pressed[k->key[ABK_PREV]] || in->pressed[k->key[ABK_NEXT]]) {
		/* The first picture of the day before, or of the day after */
		long key = key_of(st, v->i);
		int j = v->i;

		bool after = in->pressed[k->key[ABK_NEXT]];

		if (after) {
			while (j < n && key_of(st, j) == key) j++;
		} else {
			while (j > 0 && key_of(st, j - 1) == key) j--;
			if (j > 0) {
				long kp = key_of(st, --j);

				while (j > 0 && key_of(st, j - 1) == kp) j--;
			} else {
				j = v->i ? 0 : -1;
			}
		}
		if (j < 0 || j >= n || j == v->i) uisound_play(DS_SOUND_EDGE);
		else step_to(v, j, after ? IN_R1 : IN_L1);
		return 1;
	}
	if (in->pressed[IN_START] && abk_of(k, IN_START) < 0 && !album_at(st, v->i)->lost) return act(v, ROW_SHOW);
	return 1;
}

static void view_open(viewer *v, album_state *st, int at, SDL_Rect from)
{
	memset(v, 0, sizeof *v);
	v->st = st;
	v->i = at;
	v->from = from;
	v->words_for = v->game_for = -1;
	v->step = 1;
	v->z_step = 1;
	v->press_at = anim_now();
	st->strip = strip_half() > STRIP_HALF ? strip_half() : 0;
}

int album_view(album_state *st, int at, SDL_Rect from, bool more)
{
	app *a = st->a;
	viewer v;
	unsigned no;
	int out = at;
	void (*was_page)(app *, void *) = g_base_page;
	void *was_ctx = g_base_ctx;

	view_open(&v, st, at, from);
	v.open_at = anim_now();
	if ((v.more = more)) {
		v.bars_off = true;
		sheet_open(&v);
	}
	g_base_page = view_base;
	g_base_ctx = &v;
	while (!want_quit && a->running) {
		int k;

		plat_input_poll(&a->in);
		mp4_poll();
		video_tick(&v);
		aout_apply(false);
		if (a->in.quit_requested) { a->running = false; break; }
		if (plat_display_changed()) { display_handoff(a); break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { power_off(a); break; }
		/* A recording plays on MP4's own player, which MP4 would take from it */
		if (!v.close_at) page_select(a, &(select_page){ .stay = is_video(&v) });
		levels_keys(&a->in, BOOST_HIDE);
		if (v.close_at) {
			if (anim_now() - v.close_at >= DS_MS_MOVE) break;
		} else if ((k = view_keys(&v)) != 1) {
			if (k == 0) { out = ALBUM_VIEW_EMPTY; break; }
			if (k == ALBUM_VIEW_PLAY) { out = ALBUM_VIEW_PLAY; break; }
			if (k == 3) { out = v.i; break; }
			/* B: back into its tile, where the page now has it */
			out = v.i;
			v.from = album_cell_on_screen(st, v.i);
			video_stop(&v);
			v.close_at = anim_now();
			v.z_at = 0;
			v.bars_off = true;
		}
		if (!v.close_at && !v.more && v.bars_off != v.bars_said) {
			v.bars_said = v.bars_off;
			fprintf(stderr, "album: bars %s\n", v.bars_off ? "hidden" : "back");
		}
		if (g_menu_closing) break;

		no = st->list_no;
		album_tick(st);
		if (st->list_no != no) {
			/* The list is another: the page kept its focus on this photo, or
			 * near it, and nothing here is of the old one any more */
			if (!st->nlist) { out = ALBUM_VIEW_EMPTY; break; }
			v.i = st->cur;
			if ((v.timeout || v.far) && !same_video(&v)) { out = v.i; break; }
			v.sheet = false;
			v.words_for = v.game_for = -1;
			zoom_rest(&v);
			if (v.close_at) out = v.i;
		}
		/* A recording that got whole, or was given up, while it is looked at */
		if (!v.close_at && v.i < st->nlist && album_mended_here(st, v.i)) {
			v.sheet = false;
			v.words_for = v.game_for = -1;
			st->view_for = -1;
			redraw_now();
			/* Details from the page: the page again, as they close */
			if (v.more) { out = v.i; break; }
		}
		tick_tint(a);
		tick_theme(a);
		view_draw(&v);
#ifdef ZYPEROS_DESK
		/* tools/desk's `state`: the viewer or its sheet, the place, and the
		 * picture's path or the sheet's row (tools/album-walk-check.py) */
		if (st->nlist && v.i < st->nlist && !v.close_at)
			desk_note_focus(v.sheet ? "Album Sheet" : "Album Viewer", v.sheet ? v.sel : v.i,
			                v.sheet ? row_word(&v, v.rows[v.sel]) : album_at(st, v.i)->path);
#endif
		panel_leave_draw(a, 0);
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(16);
	}
	video_stop(&v);
	st->strip = 0;
	g_base_page = was_page;
	g_base_ctx = was_ctx;
	if (st->view.t) SDL_DestroyTexture(st->view.t);
	memset(&st->view, 0, sizeof st->view);
	st->view_for = -1;
	return out;
}

void album_view_shot(album_state *st, const char *name)
{
	static viewer v;
	static bool made;

	if (!made) {
		int at = 0;

		made = true;
		/* A file of the player's own, or the one that is no picture */
		if (!strcmp(name, "viewer-photo") || !strcmp(name, "viewer-broken"))
			for (int i = 0; i < st->nlist; i++) {
				const alb_item *it = album_at(st, i);

				if (it->kind != ALB_PIC) continue;
				if (!strcmp(name, "viewer-broken") == !!strstr(it->path, "Broken")) { at = i; break; }
			}
		/* The newest recording */
		if (strstr(name, "video"))
			for (int i = 0; i < st->nlist; i++)
				if (album_at(st, i)->kind == ALB_VIDEO) { at = i; break; }
		if (strstr(name, "clip"))
			for (int i = 0; i < st->nlist; i++)
				if (album_at(st, i)->kind == ALB_CLIP) { at = i; break; }
		/* A screenshot of a system turned off the home */
		if (!strcmp(name, "sheet-off"))
			for (int i = 0; i < st->nlist; i++) {
				const alb_item *it = album_at(st, i);

				if (it->kind == ALB_SHOT && it->owner >= st->a->sys.count) { at = i; break; }
			}
		view_open(&v, st, at, (SDL_Rect){ 0, 0, 0, 0 });
		album_focus(st, at);
		v.bars_off = !strcmp(name, "viewer-bars-off");
		if (!strcmp(name, "viewer-video-playing")) v.posed = .35f;
		v.cannot = !strcmp(name, "viewer-video-broken");
		v.timeout = !strcmp(name, "viewer-video-timeout");
		/* The server's, which is slow, or gives no answer */
		if (!strncmp(name, "viewer-video-wait", 17)) {
			v.wait_at = anim_now() - WAIT_SHOW_MS;
			v.video = v.held = true;
			v.away_shot = !strcmp(name, "viewer-video-waits-away");
		}
		/* Twice in, moved toward its corner */
		if (!strcmp(name, "viewer-zoom")) {
			want(&v);
			zoom_step(&v, 3);
			v.pan_x = v.pan_y = 9999;
			pan_keep(&v);
			v.z_at = 0;
		}
		if (!strncmp(name, "sheet", 5)) {
			v.sheet = true;
			v.more = !strcmp(name, "sheet-page");   /* as X on the page opens it */
			/* What its rows offer, for the checks that run a shot of it */
			rows_for(&v);
			fprintf(stderr, "album: sheet of [%s]:", album_at(st, at)->path);
			for (int k = 0; k < v.nrows; k++)
				fprintf(stderr, " %s%s", v.rows[k] == ROW_PLAY ? "play" : v.rows[k] == ROW_COVER ? "cover" : "row",
				        v.dead[k] ? " (dead)" : "");
			fprintf(stderr, "\n");
		}
	}
	view_draw(&v);
	/* Its menu, over the frame it is paused at: its own picture stands in */
	if (!strncmp(name, "viewer-clip-menu", 16) || !strcmp(name, "viewer-clip-played"))
		clip_menu_shot(st, v.i, !strcmp(name, "viewer-clip-played"), !strcmp(name, "viewer-clip-menu-part") ? 2 : 1);
	if (!strncmp(name, "viewer-clip-said-", 17)) clip_said_shot(st, v.i, atoi(name + 17));
}
