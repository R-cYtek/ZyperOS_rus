/* SPDX-License-Identifier: GPL-3.0-only */
/* MP4 home (DESIGN.md 11.92). This is a page of the existing library.
 * It owns neither a player nor a scan. Only the destination of an explicit
 * press may start playback. */
#include "mp4home_screen.h"
#include "mp4browse.h"
#include "db.h"
#include "ds/layout.h"
#include "ds/pixel.h"
#include "home.h"
#include "hometoast.h"
#include "i18n.h"
#include "menu.h"
#include "mp4_screen.h"
#include "mp4c.h"
#include "mp4idx.h"
#include "mp4resume.h"
#include "mp4thumb.h"
#include "mpage.h"
#include "music_screen.h"
#include "nowplaying_screen.h"
#include "platform.h"
#include "shelfbuild.h"
#include "shots.h"
#include "theme.h"
#include "topbar.h"
#include "ui.h"
#include "uisound.h"
#include "video_screen.h"
#include "vidstate.h"
#include "xfer_screen.h"

#include <SDL_image.h>
#include <stdio.h>
#include <string.h>

typedef struct {
	int al, track;
	double at, len;
	mh_item kind;
	char title[160], by[300];
} feature;

typedef struct {
	mh_item item[MH_COUNT];
	int n, selected, nfeatures;
	feature f[ML_KINDS];
	int nclips, sample, playing, nshows, nfilms, watching;
	unsigned library, index, seen, queue;
	bool built, loaded, videos;
	mb_kind *target;
	tween selection, category;
	char path[LIB_PATH], changed[LIB_PATH];
	SDL_Texture *icon[MH_COUNT];
	bool tried[MH_COUNT];
} hub;

static const str_id LABEL[MH_COUNT] = {
	[MH_MUSIC] = S_SYSMENU_MP4_MUSIC, [MH_VIDEO] = S_SYSMENU_MP4_VIDEOS, [MH_BOOKS] = S_SYSMENU_MP4_AUDIOBOOKS,
	[MH_SEARCH] = S_MP4_SEARCH,       [MH_MIX] = S_MP4_SHUFFLE_CLIPS,    [MH_CONTINUE] = S_MP4_VID_CONTINUE,
	[MH_CLIPS] = S_MP4_CLIPS,         [MH_SHOWS] = S_MP4_VID_SHOWS,      [MH_FILMS] = S_MP4_VID_FILMS,
	[MH_FOLDERS] = S_MP4_FOLDERS,     [MH_ADDED] = S_MP4_VID_ADDED
};

static const char *name_of(void *ctx, int i)
{
	const hub *h = ctx;
	return h->item[i] == MH_FEATURE ? h->f[h->selected].title : T(LABEL[h->item[i]]);
}

static void read_feature(feature *f, int al, int track, double at, bool playing)
{
	const ml_album *b = &g_mp4.albums[al];
	const ml_track *t = &g_mp4.tracks[track];
	const mu_now *mn = mp4c_now();
	const char *title = t->name, *by = b->name;

	*f = (feature){ .al = al, .track = track, .at = at, .kind = MH_MUSIC };
	if (b->kind == ML_VIDEOS) {
		const mi_video *v = mp4idx_video(t->path);
		f->kind = MH_VIDEO;
		f->len = v ? v->ms / 1000.0 : 0;
		title = b->name;
		if (b->clip)
			ml_clip_artist(t, f->by, sizeof f->by);
		else if (b->show)
			video_title(t->path, f->by, sizeof f->by);
		else if (b->year)
			snprintf(f->by, sizeof f->by, "%d", b->year);
		by = "";
	} else if (b->book) {
		f->kind = MH_BOOKS;
		title = b->name;
		by = t->name;
		if (playing && mp4c_chapters() > 1 && mp4c_chapter_now() >= 0)
			chapter_label(mp4c_chapter_now(), f->by, sizeof f->by);
	} else {
		const mi_song *song = mp4idx_song(t->path);
		const char *artist = g_mp4.nartists ? g_mp4.artists[mp4_artist_of(al)].name : "";
		if (song) {
			if (song->title[0]) title = song->title;
			if (song->artist[0]) artist = song->artist;
			f->len = song->ms / 1000.0;
		}
		if (playing && mn->title[0]) title = mn->title;
		if (playing && mn->artist[0]) artist = mn->artist;
		if (artist[0]) snprintf(f->by, sizeof f->by, "%s · %s", artist, b->name);
	}
	if (!f->by[0]) snprintf(f->by, sizeof f->by, "%s", by);
	snprintf(f->title, sizeof f->title, "%s", title);
	if (playing) {
		f->at = mn->at;
		if (mn->len > 0) f->len = mn->len;
	}
	if (f->at < 0 || (f->len > 0 && f->at >= f->len)) f->at = 0;
}

/* Rebuild on a real change. The idle loop must not walk the card or ask the
 * database about a book once per input poll. Store no library pointers. */
static int build(mpage *p)
{
	hub *h = p->ctx;
	const bool loaded = mpage_loaded();
	const char *playing = loaded ? mp4c_track(mp4c_now()->index) : NULL;
	const unsigned seen = vidstate_gen();
	const mh_item was = p->cursor < h->n ? h->item[p->cursor] : MH_FEATURE;
	const mh_item wanted = h->nfeatures ? h->f[h->selected].kind : MH_FEATURE;
	int al[ML_KINDS] = { -1, -1, -1 }, track[ML_KINDS] = { 0 };
	double at[ML_KINDS] = { 0 };
	bool shows = false, films = false, continued = false;
	unsigned latest = 0;
	int i, k, active = -1;

	/* Never turn an empty library into a shuffle shortcut. */
	if (!g_mp4.ntracks) {
		h->n = h->nfeatures = h->nclips = 0;
		h->built = false;
		return 0;
	}
	if (!playing) playing = "";
	if (h->built && h->library == g_mp4_gen && h->index == mp4idx_gen() && h->seen == seen && h->loaded == loaded &&
	    h->queue == mp4c_queue_left() && !strcmp(h->path, playing))
		return h->n;
	h->library = g_mp4_gen;
	h->index = mp4idx_gen();
	h->seen = seen;
	h->loaded = loaded;
	h->queue = mp4c_queue_left();
	snprintf(h->path, sizeof h->path, "%s", playing);
	h->n = h->nfeatures = h->selected = h->nclips = 0;
	h->playing = h->sample = -1;
	h->nshows = h->nfilms = h->watching = 0;
	for (i = 0; i < g_mp4.nalbums; ++i) {
		const ml_album *b = &g_mp4.albums[i];
		const int kind = b->kind;
		if (b->n <= 0) continue;
		if (b->clip) {
			if (!h->nclips++) h->sample = b->first;
			continue;
		}
		if (kind == ML_VIDEOS) {
			const vw_state *state = vidstate_of(i);
			vw_row row;
			h->nshows += b->show;
			h->nfilms += b->solo;
			shows |= b->show;
			films |= b->solo;
			if (state && vw_continue(state, b->n, b->show, i, &row)) {
				h->watching++;
				if (continued && row.turn <= latest) continue;
				continued = true;
				latest = row.turn;
				al[kind] = i;
				track[kind] = b->first + row.episode;
				at[kind] = state[row.episode].at;
			} else if (!continued && (al[kind] < 0 || (b->show && !g_mp4.albums[al[kind]].show))) {
				int ep = b->show && state ? vw_next(state, b->n) : 0;
				al[kind] = i;
				track[kind] = b->first + (ep < 0 ? 0 : ep);
			}
		} else if (kind == ML_BOOKS && !h->videos && !at[kind]) {
			double pos;
			int t = book_place(i, &pos);
			if (al[kind] < 0 || pos > 0) {
				al[kind] = i;
				track[kind] = b->first + t;
				at[kind] = pos;
			}
		} else if (kind == ML_MUSIC && al[kind] < 0) {
			al[kind] = i;
			track[kind] = b->first;
		}
	}
	/* A song paused at power-off has no live queue. Keep its saved
	 * position for A, without reopening the file while browsing. */
	if (!h->videos) {
		mp4resume saved = { 0 };
		char value[MP4RESUME_PATH + 64];
		const char *path = playing;
		if (!loaded && db_get_str(db_dev(), MP4RESUME_KEY, value, sizeof value, NULL) &&
		    mp4resume_parse(value, &saved))
			path = saved.track;
		const int a = ml_album_of(&g_mp4, path);
		if (a >= 0 && (loaded || g_mp4.albums[a].kind == ML_MUSIC)) {
			const ml_album *b = &g_mp4.albums[a];
			for (k = 0; k < b->n; k++) {
				if (strcmp(path, g_mp4.tracks[b->first + k].path)) continue;
				active = b->kind;
				al[active] = a;
				track[active] = b->first + k;
				if (loaded)
					h->playing = track[active];
				else
					at[active] = saved.at;
				break;
			}
		}
	}
	if (h->videos) {
		if (h->nclips) h->item[h->n++] = MH_MIX;
		if (shows || films) {
			h->item[h->n++] = MH_CONTINUE;
			if (continued) {
				read_feature(h->f, al[ML_VIDEOS], track[ML_VIDEOS], at[ML_VIDEOS], false);
				h->nfeatures = 1;
			}
		}
		if (h->nclips) h->item[h->n++] = MH_CLIPS;
		if (shows) h->item[h->n++] = MH_SHOWS;
		if (films) h->item[h->n++] = MH_FILMS;
		h->item[h->n++] = MH_FOLDERS;
		h->item[h->n++] = MH_ADDED;
		h->item[h->n++] = MH_SEARCH;
	} else {
		const int first = active >= 0 ? active : continued ? ML_VIDEOS : at[ML_BOOKS] > 0 ? ML_BOOKS : ML_MUSIC;
		for (k = -1; k < ML_KINDS; ++k) {
			i = k < 0 ? first : k;
			if (al[i] < 0 || (k >= 0 && k == first)) continue;
			read_feature(&h->f[h->nfeatures], al[i], track[i], at[i], track[i] == h->playing);
			if (wanted == h->f[h->nfeatures].kind) h->selected = h->nfeatures;
			h->nfeatures++;
		}
		h->item[h->n++] = h->nfeatures ? MH_FEATURE : MH_MIX;
		if (al[ML_MUSIC] >= 0) h->item[h->n++] = MH_MUSIC;
		if (films || shows || h->nclips) h->item[h->n++] = MH_VIDEO;
		if (al[ML_BOOKS] >= 0) h->item[h->n++] = MH_BOOKS;
		if (al[ML_MUSIC] < 0 && al[ML_BOOKS] < 0) {
			if (shows) h->item[h->n++] = MH_SHOWS;
			if (films) h->item[h->n++] = MH_FILMS;
		}
		if (al[ML_MUSIC] >= 0 || films || shows || h->nclips) h->item[h->n++] = MH_SEARCH;
	}
	if (h->built) {
		p->cursor = 0;
		for (i = 0; i < h->n; ++i)
			if (was == h->item[i]) p->cursor = i;
	}
	tween_snap(&h->selection, h->selected);
	tween_snap(&h->category, p->cursor);
	h->built = true;
	return h->n;
}

static bool navigate(app *a, mpage *p)
{
	hub *h = p->ctx;
	if (!p->n) return false;
	const in_button key[] = { IN_LEFT, IN_RIGHT, IN_UP, IN_DOWN };
	for (int i = 0; i < 4; i++) {
		const int dir = i % 2 ? 1 : -1;
		const in_button b = key[i];
		if (!in_repeat(&a->in, b)) continue;
		if (i < 2 && h->item[p->cursor] == MH_FEATURE) {
			const int to = menu_step_index(h->nfeatures, h->selected, dir, a->in.pressed[b]);
			step_sound(a, b, h->selected, to);
			mh_slide(&h->selection, h->selected, to, in_glide_ms(&a->in, DS_MS_QUICK), plat_now_ms());
			h->selected = to;
		} else {
			const mh_item kind = h->nfeatures ? h->f[h->selected].kind : MH_VIDEO;
			const int next = mh_step(h->item, p->n, p->cursor, i < 2 ? dir : 0, i >= 2 ? dir : 0,
			                         !a->in.pressed[b], kind);
			step_sound(a, b, p->cursor, next);
			if (i < 2 && p->cursor >= mh_first_row(h->item, p->n))
				mh_slide(&h->category, p->cursor, next, in_glide_ms(&a->in, DS_MS_QUICK), plat_now_ms());
			else tween_snap(&h->category, next);
			p->cursor = next;
		}
		return true;
	}
	return false;
}

static void line(SDL_Renderer *r, TTF_Font *font, const char *text, SDL_Rect box, SDL_Color ink, unsigned phase,
                 uint32_t *wait, bool center)
{
	const int over = ui_text_width(font, text) - box.w;
	const int y = ui_cap_y(font, box.y + box.h / 2);
	if (over > 0) {
		const unsigned next = ui_pingpong_wait(over, phase);
		ui_text_marquee(r, font, text, box.x, y, box.w, phase, ink);
		if (next < *wait) *wait = next;
	} else
		ui_text(r, font, text, box.x + (center ? box.w / 2 : 0), y, center ? 0 : -1, ink);
}

static void contained(SDL_Renderer *r, SDL_Texture *tex, SDL_Rect box)
{
	int w, h;
	if (SDL_QueryTexture(tex, NULL, NULL, &w, &h) || !w || !h) return;
	const double fit = SDL_min((double)box.w / w, (double)box.h / h);
	const int width = SDL_max(1, (int)(w * fit + .5)), height = SDL_max(1, (int)(h * fit + .5));
	const SDL_Rect dest = { box.x + (box.w - width) / 2, box.y + (box.h - height) / 2, width, height };
	SDL_RenderCopy(r, tex, NULL, &dest);
}

static void icon(SDL_Renderer *r, hub *h, mh_item item, int cx, int cy, int side)
{
	static const char *const key[MH_COUNT] = { [MH_MUSIC] = "MUSIC",    [MH_VIDEO] = "VIDEOS",
	                                           [MH_BOOKS] = "BOOKS",    [MH_CLIPS] = "MP4",
	                                           [MH_FOLDERS] = "FOLDER", [MH_ADDED] = "RECENTS",
	                                           [MH_FEATURE] = "MP4" };
	ds_pixel glyph = DS_PIXEL_NONE;
	if (item == MH_SEARCH) glyph = DS_PIXEL_MP4_SEARCH;
	if (item == MH_FILMS) glyph = DS_PIXEL_MP4_FILMS;
	if (item == MH_MIX) glyph = DS_PIXEL_MP4_SHUFFLE;
	if (item == MH_SHOWS) glyph = DS_PIXEL_MP4_TV;
	if (glyph != DS_PIXEL_NONE) {
		/* The sprite uses whole panel pixels per cell, so its actual
		 * width can differ from the requested box. */
		mb_glyph(r, glyph, cx, cy, side);
		return;
	}
	if (!key[item]) return;
	if (!h->tried[item]) {
		h->tried[item] = true;
		char path[CFG_STR * 2];
		snprintf(path, sizeof path, "%s/system-icons/%s-still.png", P_ROOT, key[item]);
		h->icon[item] = IMG_LoadTexture(r, path);
		if (h->icon[item])
			SDL_SetTextureScaleMode(h->icon[item], SDL_ScaleModeNearest);
		else
			fprintf(stderr, "mp4: cannot load %s: %s\n", path, IMG_GetError());
	}
	if (h->icon[item])
		contained(r, h->icon[item], (SDL_Rect){ cx - side / 2, cy - side / 2, side, side });
	else
		ds_pixel_draw(r,
		              item == MH_BOOKS     ? DS_PIXEL_MP4_CHAPTERS
		              : item == MH_VIDEO   ? DS_PIXEL_MP4_TV
		              : item == MH_FOLDERS ? DS_PIXEL_FOLDER
		                                   : DS_PIXEL_MP4_SONGS,
		              cx - side / 2, cy, side, 255);
}

static void cover(app *a, hub *h, const feature *f, SDL_Rect box)
{
	SDL_Texture *t = mp4thumb_whole(a, f->al, MPAGE_COVER_PX);
	if (!t && f->kind == MH_VIDEO) t = mp4thumb_video(a, f->track, MPAGE_QUAD_PX);
	if (!t) t = mp4thumb(a, f->al, MPAGE_QUAD_PX);
	if (t)
		mb_image_in(a->r, t, box, DS_RADIUS_CARD, false);
	else
		icon(a->r, h, f->kind, box.x + box.w / 2, box.y + box.h / 2, SDL_min(box.w, box.h) * 3 / 4);
}

static void position(SDL_Renderer *r, const feature *f, SDL_Rect box)
{
	TTF_Font *font = page_font(PAGE_CHROME);
	char from[24], to[24];
	int w, y = ui_cap_y(font, box.y + box.h / 2);
	if (f->len <= 0 && f->at <= 0) return;
	mmss(from, sizeof from, f->at);
	mmss(to, sizeof to, f->len);
	if (f->at <= 0 || f->len <= 0) {
		ui_text_tabular(r, font, f->at > 0 ? from : to, box.x, y, -1, UI_TEXT_SOFT);
		return;
	}
	ui_text_tabular(r, font, from, box.x, y, -1, UI_TEXT_SOFT);
	ui_text_tabular(r, font, to, box.x + box.w, y, 1, UI_TEXT_SOFT);
	w = ui_text_tabular_width(font, from) + DS_RELATED;
	box.x += w;
	box.w -= w + ui_text_tabular_width(font, to) + DS_RELATED;
	box.y += (box.h - DS_BAR) / 2;
	box.h = DS_BAR;
	if (box.w < DS_BAR) return;
	ui_round_rect(r, &box, DS_RADIUS_BAR, ui_col(theme()->track, 255));
	box.w = SDL_min(box.w, (int)(box.w * f->at / f->len));
	if (box.w >= DS_BAR) ui_round_rect(r, &box, DS_RADIUS_BAR, ui_col(theme()->accent_ink, 255));
}

static const char *action(const hub *h)
{
	const feature *f = &h->f[h->selected];
	if (f->track == h->playing && mp4c_now()->state == MU_PLAYING) return T(S_MP4_LIB_NOW);
	return T(f->at > 0 ? S_GAMES_RESUME : S_MP4_HINT_PLAY);
}

static float motion_at(const tween *motion, int target, uint32_t *wait)
{
	const unsigned now = plat_now_ms();
	if (g_mpage_shot >= 0 || motion->to != target || !tween_moving(motion, now)) return target;
	*wait = 0;
	return tween_at(motion, now);
}

static void panel(app *a, mpage *p, SDL_Rect box, unsigned phase, uint32_t *wait)
{
	hub *h = p->ctx;
	const feature *f = &h->f[h->selected];
	const ml_album *album = &g_mp4.albums[f->al];
	SDL_Renderer *r = a->r;
	const bool focus = p->cursor == 0;
	const mh_item label = album->clip ? MH_CLIPS : f->kind;
	const char *word = action(h);
	const int x = box.x, cy = box.y + box.h / 2;
	const int art = SDL_min(box.h - DS_SECTION, box.w * 38 / 100);
	const int w = box.w - art - 2 * DS_SECTION;
	const int edge = box.x + box.w;
	TTF_Font *meta = page_font(PAGE_META);
	TTF_Font *title = ui_face_at(DS_TYPE_TITLE, true);
	if (!title || ui_text_width(title, f->title) > w) title = ui_font(UI_F_LABEL);

	/* Use only the selected record's own artwork. A plain folder still
	 * gets a complete layout, with a locally generated sleeve or poster. */
	const int side = f->kind == MH_VIDEO && !album->clip ? art * 2 / 3 : art;
	const SDL_Rect sleeve = {edge - side, cy - art / 2, side, art};
	cover(a, h, f, sleeve);
	const int step = DS_SECTION, mid = cy - 2 * DS_LINE_TITLE;
	const int badge = DS_HINT_GLYPH_FOCUS;
	icon(r, h, label, x + badge / 2, mid, badge);
	mb_text_line(r, meta, T(LABEL[label]), x + badge + DS_HINT_GAP, mid,
	             w - badge - DS_HINT_GAP - step * h->nfeatures, UI_TEXT_SOFT, phase, wait);
	if (h->nfeatures > 1) {
		const float at = motion_at(&h->selection, h->selected, wait);
		const int first = x + w - h->nfeatures * step;
		for (int i = 0; i < h->nfeatures; ++i) {
			SDL_Rect dot = {first + i * step, mid - DS_HINT_GAP / 2, DS_HINT_GAP, DS_HINT_GAP};
			ui_round_rect(r, &dot, dot.h / 2, ui_col(theme()->track, 255));
		}
		SDL_Rect dot = {first + (int)SDL_roundf(at * step), mid - DS_HINT_GAP / 2, DS_HINT_GAP, DS_HINT_GAP};
		ui_round_rect(r, &dot, dot.h / 2, ui_col(theme()->accent_ink, 255));
	}
	mb_text_line(r, title, f->title, x, cy - DS_LINE_TITLE, w, UI_TEXT, phase, wait);
	mb_text_line(r, meta, f->by, x, cy - DS_RELATED, w, UI_TEXT_SOFT, phase, wait);
	position(r, f, (SDL_Rect){x, cy + DS_SECTION, w, DS_LINE_META});
	const int bw = SDL_min(w, ui_text_width(meta, word) + DS_LINE_MENU + 2 * DS_SECTION);
	const SDL_Rect button = {x, cy + DS_LINE_TITLE + DS_RELATED, bw, DS_LIST_ROW};
	ui_round_rect(r, &button, DS_RADIUS_ROW, ui_col(focus ? theme()->accent : theme()->raised, 255));
	ui_button(r, "A", x + DS_SECTION + badge / 2, button.y + button.h / 2, badge,
	          focus ? UI_BUTTON_ON_ACCENT : UI_BUTTON_PLAIN);
	mb_text_line(r, meta, word, x + DS_SECTION + DS_LINE_MENU, button.y + button.h / 2,
	             bw - DS_LINE_MENU - 2 * DS_SECTION, focus ? ui_col(theme()->on_accent, 255) : UI_TEXT, phase, wait);
	if (h->nfeatures > 1 && w - bw > DS_LINE_TITLE)
		ui_button(r, KEYHINT_LEFT_RIGHT, x + w - DS_SECTION, button.y + button.h / 2, DS_HINTS_ROW, UI_BUTTON_PLAIN);
}

static void shortcuts(app *a, mpage *p, SDL_Rect box, unsigned phase, uint32_t *wait)
{
	hub *h = p->ctx;
	SDL_Renderer *r = a->r;
	const int n = mh_first_row(h->item, h->n);
	const int width = (box.w - (n - 1) * DS_SECTION) / n;
	for (int i = 0; i < n; i++) {
		const mh_item item = h->item[i];
		const bool focus = p->cursor == i;
		SDL_Rect tile = { box.x + i * (width + DS_SECTION), box.y, width, box.h };
		SDL_Rect inner = { tile.x + 6, tile.y + 6, width - 12, box.h - 12 };
		const int x = inner.x + 18, w = inner.w - 36;
		ui_round_rect(r, &tile, DS_RADIUS_CARD, ui_col(focus ? theme()->accent : theme()->edge, 255));
		ui_round_rect(r, &inner, DS_RADIUS_CARD - 6, ui_col(theme()->surface, 255));
		if (item == MH_MIX) {
			SDL_Texture *pic = mp4thumb_video(a, h->sample, MPAGE_COVER_PX);
			if (pic)
				mb_image_in(r, pic, (SDL_Rect){ x, inner.y + 12, w, inner.h - 94 }, DS_RADIUS_CELL, true);
			else
				icon(r, h, MH_CLIPS, inner.x + inner.w / 2, inner.y + (inner.h - 70) / 2, 180);
			ds_pixel_draw(r, DS_PIXEL_MP4_SHUFFLE, x, inner.y + inner.h - 42, 54, 255);
			line(r, page_font(PAGE_META), T(S_MP4_SHUFFLE_CLIPS),
			     (SDL_Rect){ x + 64, inner.y + inner.h - 76, w - 64, 66 }, UI_TEXT, phase, wait, false);
		} else {
			line(r, page_font(PAGE_META), T(S_MP4_VID_CONTINUE), (SDL_Rect){ x, inner.y + 12, w, 56 },
			     UI_TEXT, phase, wait, false);
			if (h->nfeatures) {
				const feature *f = h->f;
				const int pic = SDL_min(165, w / 3);
				cover(a, h, f, (SDL_Rect){ x, inner.y + 78, pic, inner.h - 96 });
				int tx = x + pic + 18, tw = w - pic - 18;
				const char *sep = strstr(f->by, " · ");
				line(r, page_font(PAGE_META), f->title, (SDL_Rect){ tx, inner.y + 78, tw, 50 }, UI_TEXT,
				     phase, wait, false);
				if (sep) {
					char tag[64];
					snprintf(tag, sizeof tag, "%.*s", (int)(sep - f->by), f->by);
					line(r, page_font(PAGE_CHROME), tag, (SDL_Rect){ tx, inner.y + 128, tw, 32 },
					     UI_TEXT_DIM, phase, wait, false);
				}
				line(r, page_font(PAGE_CHROME), sep ? sep + strlen(" · ") : f->by,
				     (SDL_Rect){ tx, inner.y + 160, tw, 32 }, UI_TEXT_SOFT, phase, wait, false);
				if (h->watching > 1) {
					char others[96];
					snprintf(others, sizeof others, TN(S_MP4_AND_MORE, h->watching - 1),
					         h->watching - 1);
					line(r, page_font(PAGE_CHROME), others, (SDL_Rect){ tx, inner.y + 245, tw, 42 },
					     UI_TEXT_DIM, phase, wait, false);
				}
				position(r, f, (SDL_Rect){ tx, inner.y + 195, tw, 46 });
			} else {
				line(r, page_font(PAGE_META), T(S_MP4_VID_NONE), (SDL_Rect){ x, inner.y + 115, w, 60 },
				     UI_TEXT_SOFT, phase, wait, true);
				line(r, page_font(PAGE_CHROME), T(S_MP4_VID_NONE_WHY),
				     (SDL_Rect){ x, inner.y + 185, w, 42 }, UI_TEXT_DIM, phase, wait, true);
			}
		}
	}
}

/* Literal system-card directories, even in translated instructions. */
static void empty_line(SDL_Renderer *r, char *s, int x, int cy)
{
	static const char *const names[] = { "Music", "Videos", "Audiobooks" };
	TTF_Font *plain = ui_font(UI_F_META), *bold = page_font(PAGE_GAME_TITLE);

	while (*s) {
		char *next = NULL;
		size_t len = 0;
		for (int i = 0; i < 3; i++) {
			char *at = strstr(s, names[i]);
			if (at && (!next || at < next)) { next = at; len = strlen(names[i]); }
		}
		const bool folder = next == s;
		TTF_Font *font = folder ? bold : plain;
		char *end = folder ? s + len : next ? next : s + strlen(s);
		const char saved = *end;
		*end = 0;
		ui_text(r, font, s, x, ui_cap_y(font, cy), -1, folder ? UI_TEXT : UI_TEXT_SOFT);
		x += ui_text_width(font, s);
		*end = saved;
		s = end;
	}
}

/* The same MP4 heading and Back as the library. The artwork labels no
 * buttons. The count stays zero, even with a saved queue on the card. */
static void empty_library(SDL_Renderer *r, hub *h)
{
	const bool scanning = lib_read_pending() || (shot_music && !strcmp(shot_music, "home-scanning"));
	const int cx = ZYPEROS_SCREEN_W / 2, cy = ZYPEROS_SCREEN_H / 2;
	const int x = cx - 448, art = x + 546;
	char text[LB_LINE], lines[6][LB_LINE];
	TTF_Font *title = ui_font(UI_F_TITLE);
	const char *heading = T(scanning ? S_LIBRARY_SCANNING : S_MP4_EMPTY);

	snprintf(text, sizeof text, T(S_MP4_EMPTY_FOLDERS), "Music", "Videos", "Audiobooks");
	const int count = scanning ? 0 : ui_fill_lines(page_font(PAGE_GAME_TITLE), text, 514, 6, lines);
	const int top = cy - (72 + (count ? 20 + count * 50 : 0)) / 2;
	if (ui_text_width(title, heading) > 514) title = ui_font(UI_F_LABEL);
	ui_text(r, title, heading, x, ui_cap_y(title, top + 36), -1, UI_TEXT);
	for (int i = 0; i < count; ++i) empty_line(r, lines[i], x, top + 117 + 50 * i);
	if (count) ui_fit_drawn(text);
	icon(r, h, MH_BOOKS, art + 106, cy - 62, 192);
	icon(r, h, MH_MUSIC, art + 238, cy + 7, 224);
	icon(r, h, MH_VIDEO, art + 128, cy + 53, 224);
}

static void body(app *a, mpage *p, const shelf_frame *sf, uint32_t *wait)
{
	hub *h = p->ctx;
	const int n = mh_first_row(h->item, p->n);
	const int count = p->n - n;
	const int y = sf->keys.y - (h->videos ? 266 : 194);
	const unsigned phase = mq_phase(MQ_HEAD, p->cursor, h->selected);
	SDL_Renderer *r = a->r;
	/* Extend the panel half a shelf line above the heading. Leave the
	 * same space between the panel and the category row. */
	const int panel_gap = sf->sys.h / 2;
	const SDL_Rect box = { sf->sys.x, sf->sys.y - panel_gap, sf->sys.w, y - sf->sys.y };
	const int center = ZYPEROS_SCREEN_W / 2;
	if (h->nfeatures && h->f[h->selected].track == h->playing) {
		h->f[h->selected].at = mp4c_at_live();
		if (mp4c_now()->len > 0) h->f[h->selected].len = mp4c_now()->len;
	}
	if (p->n && h->item[0] == MH_FEATURE) {
		SDL_Texture *pic = mp4thumb_feature(a, h->f[h->selected].al, false, MP4THUMB_FEATURE_PX, NULL, 0);
		if (pic) mb_backdrop(r, pic, y, .38f);
	}
	/* The player's From / Start Over pill can still own the middle of
	 * the top bar on a quick B. Never put the page title under its key. */
	if (!hometoast_on()) {
		if (!h->videos) {
			TTF_Font *font = page_font(p->n ? PAGE_META : PAGE_GAME_TITLE);
			int mark = p->n ? center - 70 : center - (ui_text_width(font, "MP4") + 12) / 2;

			icon(r, h, MH_FEATURE, mark, TOPBAR_MID, 62);
			ui_text(r, font, "MP4", center + (p->n ? 12 : 37), ui_cap_y(font, TOPBAR_MID), 0, UI_TEXT);
		} else
			line(r, page_font(PAGE_ACTION), T(S_SYSMENU_MP4_VIDEOS), (SDL_Rect){ center - 220, TOPBAR_MID - 24, 440, 48 }, UI_TEXT,
			     phase, wait, true);
	}
	if (!p->n) { empty_library(r, h); return; }
	if (h->item[0] == MH_FEATURE)
		panel(a, p, box, phase, wait);
	else
		shortcuts(a, p, box, phase, wait);
	if (count <= 0) return;
	/* Divide the entire row, including the last few units, so both
	 * edges match the panels above it. Long labels wrap inside a tile. */
	const int gap = DS_RELATED, available = sf->sys.w - (count - 1) * gap;
	TTF_Font *font = page_font(count > 4 ? PAGE_CHROME : PAGE_ACTION);
	for (int i = 0; i < count && count <= 4; i++)
		if (ui_text_width(font, T(LABEL[h->item[n + i]])) > available / count - gap)
			font = page_font(PAGE_CHROME);
	int need[MH_COUNT], widths[MH_COUNT], x = sf->sys.x;
	for (int i = 0; i < count; i++) {
		const char *label = T(LABEL[h->item[n + i]]);
		int w = ui_text_width(font, label);
		for (const char *s = strchr(label, ' '); s; s = strchr(s + 1, ' ')) {
			char first[LB_LINE];
			snprintf(first, sizeof first, "%.*s", (int)(s - label), label);
			w = SDL_min(w, SDL_max(ui_text_width(font, first), ui_text_width(font, s + 1)));
		}
		need[i] = SDL_max(w + gap, 88);
	}
	mh_widths(widths, need, count, available);
	if (h->videos && p->cursor >= n) {
		char note[160] = "";
		switch (h->item[p->cursor]) {
		case MH_SHOWS:
			snprintf(note, sizeof note, TN(S_MP4_N_SHOWS, h->nshows), h->nshows);
			break;
		case MH_FILMS:
			snprintf(note, sizeof note, TN(S_MP4_N_FILMS, h->nfilms), h->nfilms);
			break;
		case MH_SEARCH:
			snprintf(note, sizeof note, "%s", T(S_MP4_VID_SEARCH));
			break;
		default:
			break;
		}
		if (note[0]) {
			const int note_y = sf->keys.y - DS_PAGE_FOOT_GAP_TIGHT - DS_LINE_META;
			const SDL_Rect text = { sf->sys.x, note_y, sf->sys.w, DS_LINE_META };
			line(r, page_font(PAGE_CHROME), note, text, UI_TEXT_DIM, phase, wait, true);
		}
	}
	const int height = sf->keys.y - y - (h->videos ? 66 : 36);
	const float at = motion_at(&h->category, p->cursor, wait) - n;
	/* Transfer the highlight between fixed tiles. A moving rectangle
	 * across a label would leave half of the letters without contrast. */
	for (int i = 0; i < count; i++) {
		const mh_item item = h->item[n + i];
		const float amount = SDL_max(0.0f, 1.0f - SDL_fabsf(at - i));
		const bool on = amount >= .48f;
		const int width = widths[i];
		if (amount > 0) {
			SDL_Rect tile = { x, y, width, height };
			ui_round_rect(r, &tile, DS_RADIUS_ROW, ui_col(theme()->accent, (Uint8)SDL_roundf(255 * amount)));
		}
		icon(r, h, item, x + width / 2, y + height / 2 - 34, SDL_min(106, width - 20));
		const char *label = T(LABEL[item]);
		const SDL_Color ink = on ? ui_col(theme()->on_accent, 255) : UI_TEXT_SOFT;
		const int space = width - gap;
		const int lines_y = y + height / 2 + 26;
		char lines[2][LB_LINE];
		const int many = need[i] <= width && ui_text_width(font, label) > space ? ui_balance_lines(font, label, space, 2, lines) : 0;
		for (int k = 0; k < (many ? many : 1); k++)
			line(r, font, many ? lines[k] : label,
			     (SDL_Rect){ x + gap / 2, lines_y + k * 32, space, 32 }, ink, phase, wait, true);
		x += width + gap;
	}
}

static bool can_open_more(const mpage *p)
{
	const hub *h = p->ctx;
	const feature *f = &h->f[h->selected];
	if (h->item[p->cursor] == MH_CONTINUE) return h->nfeatures != 0;
	if (h->item[p->cursor] != MH_FEATURE) return false;
	return f->kind == MH_BOOKS || (f->kind == MH_MUSIC && f->track == h->playing) ||
	       (f->kind == MH_VIDEO && g_mp4.albums[f->al].show);
}

static int hints(mpage *p, key_hint *out)
{
	const hub *h = p->ctx;
	if (!p->n) {
		out[0] = (key_hint){ "B", T(S_CONTROLS_BACK) };
		return 1;
	}
	const mh_item k = h->item[p->cursor];
	int n = 0;

	out[n++] = (key_hint){ "A", k == MH_MIX                                             ? T(S_MP4_SHUFFLE_CLIPS)
	                            : k == MH_FEATURE || (k == MH_CONTINUE && h->nfeatures) ? action(h)
		                                                                            : T(S_GAMES_OPEN) };
	if (can_open_more(p)) {
		const mh_item kind = h->f[h->selected].kind;
		out[n++] = (key_hint){ "X", T(k == MH_CONTINUE   ? S_MP4_VID_CONTINUE
		                              : kind == MH_VIDEO ? S_MP4_EPISODES
			                      : kind == MH_BOOKS ? S_MP4_CHAPTERS
			                                         : S_MP4_UP_NEXT) };
	}
	if (h->nclips && k != MH_MIX) out[n++] = (key_hint){ "Y", T(S_MP4_SHUFFLE_CLIPS) };
	out[n++] = (key_hint){ "B", T(S_CONTROLS_BACK) };
	return n;
}

static bool more(app *a, mpage *p, mp4_exit *how)
{
	hub *h = p->ctx;
	const feature *f = &h->f[h->selected];
	mp4_exit got;

	if (h->item[p->cursor] == MH_CONTINUE)
		got = video_destination(a, MH_CONTINUE);
	else if (f->kind == MH_BOOKS)
		got = mp4_home_book(a, f->al, true);
	else if (f->kind == MH_MUSIC)
		got = music_up_next(a, false);
	else
		got = video_show_page(a, f->al, false);
	return mpage_after(a, got, how);
}

static bool mix(app *a, mpage *p, mp4_exit *how)
{
	const hub *h = p->ctx;
	if (!h->nclips) {
		uisound_play(DS_SOUND_DENY);
		return false;
	}
	uisound_play(DS_SOUND_ACCEPT);
	return mpage_after(a, video_clips(a, -1), how);
}

static mp4_exit play(app *a, const feature *f)
{
	const char *path = g_mp4.tracks[f->track].path;
	if (mpage_loaded() && !strcmp(mp4c_path(), path)) {
		if (mp4c_now()->state == MU_PAUSED) mp4c_toggle();
		return mp4_now_screen(a);
	}
	if (f->kind == MH_MUSIC) {
		if (mp4_resume_queue(path)) return mp4_now_screen(a);
		return music_play_track(a, f->track);
	}
	if (f->kind == MH_BOOKS) return mp4_home_book(a, f->al, false);
	video_play(f->track);
	return mp4_now_screen(a);
}

static bool accept(app *a, mpage *p, mp4_exit *how)
{
	hub *h = p->ctx;
	const mh_item k = h->item[p->cursor];
	mp4_exit got;

	switch (k) {
	case MH_MUSIC:
		got = mp4_browser(a, MBR_ALBUMS);
		break;
	case MH_VIDEO:
		/* One press opens the artwork. Only expose tabs which exist. */
		got = mp4_browser(a, h->nshows && h->nfilms ? MBR_ALL : h->nshows ? MBR_SHOWS
		                     : h->nfilms ? MBR_FILMS : MBR_CLIPS);
		break;
	case MH_BOOKS:
		got = mp4_books(a);
		break;
	case MH_SEARCH:
		got = h->videos ? video_destination(a, k) : music_search(a);
		break;
	case MH_MIX:
		got = video_clips(a, -1);
		break;
	case MH_SHOWS:
	case MH_FILMS:
	case MH_CLIPS: {
		const mb_kind type = k == MH_SHOWS ? MBR_SHOWS : k == MH_FILMS ? MBR_FILMS : MBR_CLIPS;
		if (h->target) {
			*h->target = type;
			*how = MP4_BACK;
			return true;
		}
		got = mp4_browser(a, type);
		break;
	}
	case MH_FOLDERS:
		got = video_folders(a, h->changed, false);
		break;
	case MH_FEATURE:
	case MH_CONTINUE:
		got = h->nfeatures ? play(a, &h->f[h->selected]) : video_destination(a, MH_CONTINUE);
		break;
	default:
		got = video_destination(a, k);
		break;
	}
	return mpage_after(a, got, how);
}

/* A child can turn its parent into a show even when the child had no
 * files in the old queue. Check every film or clip, and a show's whole
 * episode order, against the rebuilt library. */
static bool queue_matches(ml_folder_type before)
{
	const char *first = mp4c_track(0);

	if (!first || before == ML_FOLDER_AUTO || !vidstate_all()) return false;
	if (before == ML_FOLDER_SHOW) {
		const int al = ml_album_of(&g_mp4, first);
		if (al < 0 || !g_mp4.albums[al].show) return false;
		const ml_album *show = &g_mp4.albums[al];
		for (int i = 0; i < show->n; i++) {
			const char *path = mp4c_track(i);
			if (!path || strcmp(path, g_mp4.tracks[show->first + i].path)) return false;
		}
		return !mp4c_track(show->n);
	}
	for (int i = 0; mp4c_track(i); i++)
		if (vidstate_type(mp4c_track(i)) != before) return false;
	return true;
}

static void discard_video_queue(void)
{
	mp4_places_forget();
	resume_clear();
	mp4c_discard_videos();
}

static void rebuild_folders(app *a, const char *changed)
{
	const bool video = mp4c_is_videos() && mp4c_track(0);
	const bool direct = video && mp4c_uses_video_folder(changed);
	const ml_folder_type before = video ? vidstate_type(mp4c_track(0)) : ML_FOLDER_AUTO;

	/* Flush under the old rules. No library pointer survives the scan. */
	if (video) book_keep(true);
	if (direct) discard_video_queue();
	shelves_card2_rebuild(a);
	if (video && !direct && !queue_matches(before)) discard_video_queue();
}

static mp4_exit home_page(app *a, bool videos, mb_kind *target)
{
	hub h = { .videos = videos, .target = target };
	mpage p = {
		.ctx = &h,
		.library_home = !videos,
		.videos = videos,
		.count = build,
		.name_of = name_of,
		.body = body,
		.navigate = navigate,
		.hints = hints,
		.accept = accept,
		.x_key = more,
		.keys_on = can_open_more,
		.y_open = mix,
	};
	const bool paged = g_mp4_paged;
	const unsigned gen = g_mp4_gen;
	mp4_exit how;

	snprintf(p.heading, sizeof p.heading, "MP4 / %s", T(videos ? S_SYSMENU_MP4_VIDEOS : S_MP4_LIB_TITLE));
	g_mp4_paged = g_mpage_shot < 0;
	do {
		if (g_mp4.ntracks) mp4idx_open();
		how = mpage_run(a, &p);
		while (how == MP4_REBUILT && h.changed[0] && a->running && !want_quit) {
			rebuild_folders(a, h.changed);
			if (!g_mp4.ntracks || !ml_count_kind(&g_mp4, ML_VIDEOS)) break;
			how = video_folders(a, h.changed, false);
			if (how == MP4_BACK) how = MP4_REBUILT;
		}
	} while (how == MP4_REBUILT && a->running && !want_quit &&
	         (!videos || ml_count_kind(&g_mp4, ML_VIDEOS)));
	g_mp4_paged = paged;
	for (int i = 0; i < MH_COUNT; i++)
		if (h.icon[i]) SDL_DestroyTexture(h.icon[i]);
	return how == MP4_BACK && gen != g_mp4_gen && target ? MP4_REBUILT : how;
}

mp4_exit mp4_home(app *a)
{
	return home_page(a, false, NULL);
}

mp4_exit mp4_video_library(app *a, mb_kind *target)
{
	return home_page(a, true, target);
}
