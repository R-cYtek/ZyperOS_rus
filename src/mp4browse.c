/* SPDX-License-Identifier: GPL-3.0-only */
/* MP4's poster, record and clip browsers. The rows contain library
 * indices, never copies of the queue or persistent playback state. */
#include "mp4browse.h"
#include "ds/layout.h"
#include "ds/pixel.h"
#include "home.h"
#include "hometoast.h"
#include "i18n.h"
#include "menu.h"
#include "mp4_screen.h"
#include "mp4c.h"
#include "mp4home_screen.h"
#include "mp4idx.h"
#include "mp4thumb.h"
#include "music_screen.h"
#include "nowplaying_screen.h"
#include "panel.h"
#include "platform.h"
#include "theme.h"
#include "topbar.h"
#include "ui.h"
#include "uisound.h"
#include "video_screen.h"
#include "vidstate.h"
#include "vidsubs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const str_id names[] = {S_SYSMENU_MP4_ALBUMS, S_MP4_LIB_ARTISTS, S_MP4_CLIPS,
                               S_SYSMENU_MP4_ALL,    S_MP4_VID_SHOWS,   S_MP4_VID_FILMS};

typedef struct {
	mb_kind kind, reopen;
	int *ids; /* artist numbers on Artists, album numbers otherwise */
	int n, saved[MBR_COUNT];
	bool has[MBR_COUNT], ready;
	unsigned idx, moved;
	int warm_first, warm_slots;
	int dir;
	const ms_lib *music;
	char artist[256]; /* stable across index reloads and artist reordering */
} browser;

static bool cinema(mb_kind k)
{
	return k >= MBR_ALL;
}

static void title_of(mpage *p)
{
	browser *b = p->ctx;
	p->videos = cinema(b->kind) || b->kind == MBR_CLIPS;
	snprintf(p->heading, sizeof p->heading, "MP4 / %s / %s",
	         T(p->videos ? S_SYSMENU_MP4_VIDEOS : S_SYSMENU_MP4_MUSIC), T(names[b->kind]));
}

static int count(mpage *p)
{
	browser *b = p->ctx;
	if (b->ready && b->idx == mp4idx_gen()) return b->n;
	/* Opening a clip folder must not build the artist index for every
	 * record on the card. Resolve artists only on the music tabs. */
	b->music = b->kind == MBR_ALBUMS || b->kind == MBR_ARTISTS ? music_model() : NULL;
	const ms_lib *m = b->music;
	b->idx = mp4idx_gen();
	b->ready = true;
	b->n = 0;
	memset(b->has, 0, sizeof b->has);
	for (int i = 0; i < g_mp4.nalbums; i++) {
		const ml_album *al = &g_mp4.albums[i];
		if (!al->n || al->book) continue;
		mb_kind type;
		if (al->kind == ML_MUSIC) {
			if (b->kind == MBR_CLIPS) {
				b->has[MBR_ALBUMS] = true;
				if (!al->singles)
					b->has[MBR_ARTISTS] = true;
				else if (!b->has[MBR_ARTISTS]) {
					for (int t = al->first; t < al->first + al->n; t++) {
						const mi_song *song = mp4idx_song(g_mp4.tracks[t].path);
						if (song && song->artist[0]) {
							b->has[MBR_ARTISTS] = true;
							break;
						}
					}
				}
				continue;
			}
			if (!m || i >= m->nalbums || !m->albums[i].n) continue;
			type = MBR_ALBUMS;
		} else
			type = al->clip ? MBR_CLIPS : al->show ? MBR_SHOWS : MBR_FILMS;
		b->has[type] = true;
		if (type == b->kind || (b->kind == MBR_ALL && cinema(type))) b->ids[b->n++] = i;
	}
	b->has[MBR_ALL] = b->has[MBR_SHOWS] && b->has[MBR_FILMS];
	/* With just one category the All list is already that category. */
	if (b->kind == MBR_ALL && !b->has[MBR_ALL] && b->n) {
		b->kind = b->has[MBR_SHOWS] ? MBR_SHOWS : MBR_FILMS;
		title_of(p);
	}
	if (m) b->has[MBR_ARTISTS] = m->nartists > 0;
	if (b->kind == MBR_ARTISTS && m) {
		for (int i = 0; i < m->nartists; i++) {
			b->ids[b->n++] = i;
			if (b->artist[0] && !strcmp(b->artist, m->artists[i].name)) p->cursor = i;
		}
	}
	return b->n;
}

static int album_at(const browser *b, int i)
{
	int id = b->ids[i];
	if (b->kind != MBR_ARTISTS) return id;
	const ms_artist *ar = &b->music->artists[id];
	return ar->n ? b->music->albums_of[ar->first + ar->n - 1] : -1;
}

static const char *item_name(void *ctx, int i)
{
	const browser *b = ctx;
	int id = b->ids[i];
	return b->kind == MBR_ARTISTS ? b->music->artists[id].name : g_mp4.albums[id].name;
}

static void select_tab(mpage *p, mb_kind to)
{
	browser *b = p->ctx;
	b->saved[b->kind] = p->cursor;
	b->kind = to;
	b->warm_slots = 0;
	p->cursor = b->saved[to];
	b->ready = false;
	p->n = count(p);
	p->cursor = SDL_min(p->cursor, SDL_max(0, p->n - 1));
	title_of(p);
}

static bool navigate(app *a, mpage *p)
{
	browser *b = p->ctx;
	const in_button keys[] = {IN_LEFT, IN_RIGHT, IN_L1, IN_R1};
	for (int i = 0; i < (int)SDL_arraysize(keys); i++) {
		in_button key = keys[i];
		if (!in_repeat(&a->in, key)) continue;
		const int d = i % 2 ? 1 : -1;
		if (i < 2) {
			if (!p->n) return false;
			int to = menu_step_index(p->n, p->cursor, d, a->in.pressed[key]);
			if (to == p->cursor) {
				uisound_play(DS_SOUND_EDGE);
				return true;
			}
			p->cursor = to;
		} else {
			int base = cinema(b->kind) ? MBR_ALL : MBR_ALBUMS;
			int to = b->kind;
			do {
				to = base + (to - base + d + 3) % 3;
			} while (to != (int)b->kind && !b->has[to]);
			if (to == (int)b->kind) {
				uisound_play(DS_SOUND_EDGE);
				return true;
			}
			select_tab(p, (mb_kind)to);
		}
		if (b->kind == MBR_ARTISTS && p->n) SDL_strlcpy(b->artist, item_name(b, p->cursor), sizeof b->artist);
		b->moved = plat_now_ms();
		b->dir = d;
		moved_sound(a, key);
		return true;
	}
	return false;
}

/* A selected title always has a way to show the whole string. */
void mb_text_line(SDL_Renderer *r, TTF_Font *font, const char *s, int x, int cy, int width, SDL_Color ink,
                  unsigned phase, uint32_t *wait)
{
	if (!s || !s[0] || width < 1) return;
	const int over = ui_text_width(font, s) - width;
	const int y = ui_cap_y(font, cy);
	if (over <= 0)
		ui_text(r, font, s, x, y, -1, ink);
	else {
		uint32_t next = ui_pingpong_wait(over, phase);
		ui_text_marquee(r, font, s, x, y, width, phase, ink);
		if (next < *wait) *wait = next;
	}
}

void mb_glyph(SDL_Renderer *r, ds_pixel p, int cx, int cy, int size)
{
	float scale;
	SDL_RenderGetScale(r, &scale, NULL);
	int px = ds_pixel_grid(p) * ds_pixel_cell_of(p, size, scale);
	ds_pixel_draw(r, p, cx - (int)SDL_roundf(px / (2 * scale)), cy, size, 255);
}

/* Use normalized coordinates for rounded covers and circular artist photos.
 * The source textures stay in the thumbnail worker's bounded cache. */
void mb_image_in(SDL_Renderer *r, SDL_Texture *tex, SDL_Rect box, int radius, bool crop)
{
	int w, h;
	if (!tex || box.w <= 0 || box.h <= 0 || SDL_QueryTexture(tex, NULL, NULL, &w, &h) || !w || !h) return;
	float u = 1, v = 1;
	if (crop) {
		u = SDL_min(1.f, (float)h * box.w / (box.h * w));
		v = SDL_min(1.f, (float)w * box.h / (box.w * h));
	} else {
		float fit = SDL_min((float)box.w / w, (float)box.h / h);
		int dw = SDL_max(1, (int)SDL_roundf(w * fit)), dh = SDL_max(1, (int)SDL_roundf(h * fit));
		box.x += (box.w - dw) / 2;
		box.y += (box.h - dh) / 2;
		box.w = dw;
		box.h = dh;
	}
	SDL_Rect src = {0, 0, SDL_max(1, (int)SDL_roundf(w * u)), SDL_max(1, (int)SDL_roundf(h * v))};
	src.x = (w - src.w) / 2;
	src.y = (h - src.h) / 2;
	radius = SDL_min(radius, SDL_min(box.w, box.h) / 2);
	if (radius < 2) {
		SDL_RenderCopy(r, tex, &src, &box);
		return;
	}
	const SDL_Color white = {255, 255, 255, 255};
	SDL_Vertex verts[45];
	int indices[132], n = 0;
	const int steps = radius > 20 ? 10 : 4;
	verts[0] = (SDL_Vertex){{box.x + box.w * .5f, box.y + box.h * .5f}, white, {.5f, .5f}};
	for (int q = 0; q < 4; q++) {
		float cx = q == 0 || q == 3 ? box.w - radius : radius;
		float cy = q < 2 ? box.h - radius : radius;
		for (int i = 0; i <= steps; i++) {
			const float angle = (q + (float)i / steps) * 1.57079633f;
			float x = SDL_clamp(cx + radius * SDL_cosf(angle), 0.f, (float)box.w);
			float y = SDL_clamp(cy + radius * SDL_sinf(angle), 0.f, (float)box.h);
			verts[n + 1] = (SDL_Vertex){{box.x + x, box.y + y},
			                            white,
			                            {.5f + (x / box.w - .5f) * u, .5f + (y / box.h - .5f) * v}};
			indices[n * 3] = 0;
			indices[n * 3 + 1] = n + 1;
			indices[n * 3 + 2] = n + 2;
			n++;
		}
	}
	indices[3 * n - 1] = 1;
	if (SDL_RenderGeometry(r, tex, verts, n + 1, indices, n * 3) < 0) SDL_RenderCopy(r, tex, &src, &box);
}

static void fade(SDL_Renderer *r, SDL_Rect box, bool vertical, Uint8 start, Uint8 end)
{
	SDL_Color a = {UI_BG_R, UI_BG_G, UI_BG_B, start}, b = {UI_BG_R, UI_BG_G, UI_BG_B, end};
	const int x = box.x, y = box.y, x1 = x + box.w, y1 = y + box.h;
	SDL_Vertex points[] = {{{x, y}, a, {0, 0}},
	                       {{x1, y}, vertical ? a : b, {0, 0}},
	                       {{x1, y1}, b, {0, 0}},
	                       {{x, y1}, vertical ? b : a, {0, 0}}};
	const int order[] = {0, 1, 2, 0, 2, 3};
	SDL_RenderGeometry(r, NULL, points, 4, order, 6);
}

/* The title face at the smaller sizes used for tabs, captions and facts.
 * The UI keeps these faces and resolves text in other scripts. */
static TTF_Font *strong(int size)
{
	TTF_Font *f = ui_face_at(size, true);
	return f ? f : page_font(PAGE_META);
}

/* Tall posters keep faces near the top, with lettering in the strip below.
 * A wide music still extends lower and puts its centre right of the copy. */
static void backdrop(SDL_Renderer *r, SDL_Texture *pic, int bottom, bool films, float opacity)
{
	int w, h;
	if (!pic || bottom <= 0 || SDL_QueryTexture(pic, NULL, NULL, &w, &h) || w <= 0 || h <= 0) return;
	const int edge = ZYPEROS_SCREEN_W * (films ? 30 : 25) / 100;
	SDL_Rect box = {edge, 0, ZYPEROS_SCREEN_W - edge, bottom};
	SDL_Rect src = {0, 0, SDL_max(1, SDL_min(w, h * box.w / box.h)), SDL_max(1, SDL_min(h, w * box.h / box.w))};
	src.x = films ? (w - src.w) / 2 : 0;
	src.y = (h - src.h) / (h > w ? 8 : 2);
	SDL_SetTextureAlphaMod(pic, (Uint8)(255 * opacity));
	SDL_RenderCopy(r, pic, &src, &box);
	SDL_SetTextureAlphaMod(pic, 255);
	const int split = box.w / 4, fall = bottom * 3 / 10;
	fade(r, (SDL_Rect){edge, 0, split, bottom}, false, 255, 208);
	fade(r, (SDL_Rect){edge + split, 0, box.w * 43 / 100, bottom}, false, 208, 0);
	fade(r, (SDL_Rect){edge, 0, box.w, fall}, true, 245, 0);
	fade(r, (SDL_Rect){edge, bottom - fall, box.w, fall}, true, 0, 255);
}

void mb_backdrop(SDL_Renderer *r, SDL_Texture *pic, int bottom, float opacity)
{
	backdrop(r, pic, bottom, true, opacity);
}

static int heading_y(void)
{
	return TOPBAR_MID - DS_HINT_GAP;
}

static void tabs(SDL_Renderer *r, const browser *b, unsigned phase, uint32_t *wait)
{
	const int base = cinema(b->kind) ? MBR_ALL : MBR_ALBUMS;
	const int cy = heading_y(), gap = DS_SECTION;
	int n = 0, total = 0;
	TTF_Font *font = strong(DS_TYPE_SUPPORT);
	for (int i = base; i < base + 3; i++)
		if (b->has[i]) {
			total += ui_text_width(font, T(names[i]));
			n++;
		}
	if (n < 1 || hometoast_on()) return;
	const int shoulder = SDL_max(ui_button_width("L1", 30), ui_button_width("R1", 30));
	const int room = 2 * (header_half() - (n > 1 ? shoulder + gap : 0));
	if (room <= 0) return;
	total += (n - 1) * gap;
	const bool compact = total > room;
	if (compact) total = SDL_min(room, ui_text_width(font, T(names[b->kind])));
	int x = (ZYPEROS_SCREEN_W - total) / 2;
	if (n > 1) {
		ui_button(r, "L1", x - gap - shoulder / 2, cy, 30, UI_BUTTON_PLAIN);
		ui_button(r, "R1", x + total + gap + shoulder / 2, cy, 30, UI_BUTTON_PLAIN);
	}
	for (int i = base; i < base + 3; i++) {
		const bool on = i == (int)b->kind;
		if (!b->has[i] || (compact && !on)) continue;
		const char *s = T(names[i]);
		int width = SDL_min(room, ui_text_width(font, s));
		mb_text_line(r, font, s, x, cy, width, on ? UI_TEXT : UI_TEXT_SOFT, phase, wait);
		if (on && n > 1) {
			SDL_Rect underline = {x, cy + DS_SECTION - DS_RULE, width, DS_FOCUS_BAR_H};
			ui_round_rect(r, &underline, DS_FOCUS_BAR_H / 2, ui_col(theme()->accent_ink, 255));
		}
		x += width + gap;
	}
}

static void add(char *out, size_t n, const char *s)
{
	if (!s || !*s) return;
	if (*out) SDL_strlcat(out, "  ·  ", n);
	SDL_strlcat(out, s, n);
}

static void facts(int al, int track, char *out, size_t n)
{
	const ml_album *b = &g_mp4.albums[al];
	char word[80];
	*out = 0;
	if (b->year) {
		snprintf(word, sizeof word, "%d", b->year);
		add(out, n, word);
	}
	if (b->show) {
		snprintf(word, sizeof word, TN(S_MP4_N_EPISODES, b->n), b->n);
		add(out, n, word);
	} else {
		const mi_video *v = mp4idx_video(g_mp4.tracks[track].path);
		if (v && v->ms > 0) {
			mpage_length(v->ms, word, sizeof word);
			add(out, n, word);
		}
		if (v && v->w && v->h) {
			snprintf(word, sizeof word, "%d × %d", v->w, v->h);
			add(out, n, word);
		}
	}
}

static void synopsis(SDL_Renderer *r, const char *s, int x, int cy, int w)
{
	if (!*s) return;
	TTF_Font *font = page_font(PAGE_META);
	char lines[3][LB_LINE];
	const int n = ui_fill_lines(font, s, w, SDL_arraysize(lines), lines);
	for (int i = 0; i < n; i++)
		ui_text(r, font, lines[i], x, ui_cap_y(font, cy + i * DS_LINE_SUPPORT), -1, UI_TEXT);
}

static void progress(SDL_Renderer *r, SDL_Rect bar, double at, int ms)
{
	if (ms <= 0 || bar.w <= 0) return;
	ui_round_rect(r, &bar, bar.h / 2, ui_col(theme()->track, 255));
	if (at <= 0) return;
	bar.w = SDL_clamp((int)(bar.w * SDL_min(1., at * 1000. / ms)), 1, bar.w);
	ui_round_rect(r, &bar, bar.h / 2, ui_col(theme()->accent_ink, 255));
}

static int video_track(int al)
{
	const ml_album *v = &g_mp4.albums[al];
	return v->first + (v->show ? video_show_next(al) : 0);
}

static TTF_Font *title_font(const char *name, int w)
{
	TTF_Font *title = ui_font(UI_F_TITLE);
	return ui_text_width(title, name) <= w ? title : strong(DS_TYPE_MENU);
}

static void video_summary(SDL_Renderer *r, int al, int tr, int x, int cy, int w, const char *desc, bool detail,
                          unsigned phase, uint32_t *wait)
{
	char meta[180];
	const char *name = g_mp4.albums[al].name;
	TTF_Font *title = detail ? strong(DS_TYPE_MENU) : title_font(name, w);
	mb_text_line(r, title, name, x, cy, w, UI_TEXT, phase, wait);
	facts(al, tr, meta, sizeof meta);
	cy += detail ? DS_LINE_META + DS_HINT_GAP : DS_LINE_LABEL;
	mb_text_line(r, strong(DS_TYPE_CHROME), meta, x, cy, w, UI_TEXT_SOFT, phase, wait);
	synopsis(r, desc, x, cy + (detail ? 46 : 50), w);
}

/* Keep the show's next episode, the progress bar and the time remaining
 * together. An unknown duration leaves the saved clock in its place. */
static void video_stamp(SDL_Renderer *r, int al, int tr, int x, int cy, int w, unsigned phase, uint32_t *wait)
{
	const vw_state *state = vidstate_all();
	const bool started = state && state[tr].at > 0;
	char by[220] = "";
	if (g_mp4.albums[al].show) video_title(g_mp4.tracks[tr].path, by, sizeof by);
	TTF_Font *font = strong(DS_TYPE_CHROME);
	if (started || (state && state[tr].watched)) {
		video_words info;
		video_about(tr, &info);
		const mi_video *v = mp4idx_video(g_mp4.tracks[tr].path);
		const int gap = DS_HINT_GAP;
		const int bar = started && v && v->ms > 0 ? 108 : 0;
		const int end = SDL_min(w / 2, ui_text_width(font, info.facts));
		const int label = SDL_max(0, SDL_min(ui_text_width(font, by), w - bar - end - 2 * gap));
		int left = x + (label ? label + gap : 0);
		if (bar) {
			progress(r, (SDL_Rect){left, cy - DS_BAR / 2, bar, DS_BAR}, state[tr].at, v->ms);
			left += bar + gap;
		}
		mb_text_line(r, font, info.facts, left, cy, end, UI_TEXT_SOFT, phase, wait);
		w = label;
	}
	mb_text_line(r, font, by, x, cy, w, UI_TEXT, phase, wait);
}

static void record_summary(SDL_Renderer *r, browser *b, int i, int x, int cy, int w, unsigned phase,
                           uint32_t *wait)
{
	const int al = album_at(b, i);
	const ms_lib *m = b->music;
	char by[256] = "", meta[256] = "", txt[80];
	if (b->kind == MBR_CLIPS) {
		const ml_album *clip = &g_mp4.albums[al];
		const ml_track *tr = &g_mp4.tracks[clip->first];
		ml_clip_artist(tr, by, sizeof by);
		const mi_video *v = mp4idx_video(tr->path);
		if (clip->year) snprintf(meta, sizeof meta, "%d", clip->year);
		if (v && v->ms > 0) {
			mmss(txt, sizeof txt, v->ms / 1000.0);
			add(meta, sizeof meta, txt);
		}
	} else {
		/* The representative record supplies the artist's genre. An
		 * artist credited only on Singles has no record to inspect. */
		const ms_album *album = al >= 0 ? &m->albums[al] : NULL;
		if (album && album->n) {
			const int tr = m->songs[m->order[album->first]].track;
			const mi_song *song = mp4idx_song(g_mp4.tracks[tr].path);
			if (song) add(meta, sizeof meta, song->genre);
		}
		if (b->kind == MBR_ARTISTS) {
			const ms_artist *ar = &m->artists[b->ids[i]];
			SDL_strlcpy(by, T(S_SYSMENU_MP4_ARTIST), sizeof by);
			if (ar->n) {
				snprintf(txt, sizeof txt, TN(S_MP4_N_ALBUMS, ar->n), ar->n);
				add(meta, sizeof meta, txt);
			}
			snprintf(txt, sizeof txt, TN(S_MP4_N_SONGS, ar->nsongs), ar->nsongs);
			add(meta, sizeof meta, txt);
		} else if (album) {
			if (album->artist >= 0) SDL_strlcpy(by, m->artists[album->artist].name, sizeof by);
			if (album->year) {
				snprintf(txt, sizeof txt, "%d", album->year);
				add(meta, sizeof meta, txt);
			}
			snprintf(txt, sizeof txt, TN(S_MP4_N_SONGS, album->n), album->n);
			add(meta, sizeof meta, txt);
			if (album->ms) {
				mpage_length(album->ms, txt, sizeof txt);
				add(meta, sizeof meta, txt);
			}
		}
	}
	if (!by[0]) SDL_strlcpy(by, T(names[b->kind]), sizeof by);
	mb_glyph(r, DS_PIXEL_MP4_ARTIST, x + 17, cy, 34);
	mb_text_line(r, strong(DS_TYPE_TOPBAR), by, x + 49, cy, w - 49, UI_TEXT, phase, wait);
	const char *name = item_name(b, i);
	mb_text_line(r, title_font(name, w), name, x, cy + DS_LINE_TITLE, w, UI_TEXT, phase, wait);
	mb_text_line(r, strong(DS_TYPE_CHROME), meta, x, cy + DS_LINE_TITLE + DS_LINE_LABEL, w, UI_TEXT_SOFT, phase, wait);
}

/* Prefer a complete poster. A show without one can use the still from
 * the selected episode, then the show's own local background. */
static SDL_Texture *poster_art(app *a, int al, int tr, int size)
{
	SDL_Texture *pic = mp4thumb_whole(a, al, size);
	if (!pic) pic = mp4thumb_video(a, tr, size);
	if (!pic && size <= MPAGE_QUAD_PX) pic = mp4thumb_feature(a, al, false, MPAGE_QUAD_PX, NULL, 0);
	return pic;
}

static SDL_Texture *picture(app *a, mb_kind kind, int al, int size)
{
	if (al < 0) return NULL;
	if (cinema(kind)) return poster_art(a, al, video_track(al), size);
	SDL_Texture *pic = NULL;
	if (kind == MBR_CLIPS) pic = mp4thumb_video(a, g_mp4.albums[al].first, size);
	if (kind == MBR_ARTISTS && size <= MPAGE_QUAD_PX)
		pic = mp4thumb_feature(a, al, true, MPAGE_QUAD_PX, NULL, 0);
	if (!pic) pic = mp4thumb_whole(a, al, size);
	if (!pic && size < MPAGE_COVER_PX) pic = mp4thumb_feature(a, al, false, MPAGE_QUAD_PX, NULL, 0);
	return pic;
}

static SDL_Texture *feature_art(app *a, mb_kind kind, int al, char *desc, size_t n)
{
	if (al < 0) return NULL;
	const bool artist = kind == MBR_ARTISTS;
	SDL_Texture *pic = mp4thumb_feature(a, al, artist, MP4THUMB_FEATURE_PX, desc, n);
	/* Albums and artists may share a local photograph. Do not borrow a
	 * photograph across unrelated tracks in the Singles folder. */
	if (!pic && (artist || kind == MBR_ALBUMS) && !g_mp4.albums[al].singles)
		pic = mp4thumb_feature(a, al, !artist, MP4THUMB_FEATURE_PX, desc, n);
	return pic ? pic : picture(a, kind, al, MPAGE_COVER_PX);
}

static void missing_poster(SDL_Renderer *r, int al, SDL_Rect box)
{
	const ml_album *item = &g_mp4.albums[al];
	const int cx = box.x + box.w / 2, cy = box.y + box.h / 2;
	TTF_Font *font = strong(box.w > MPAGE_QUAD_PX ? DS_TYPE_SUPPORT : DS_TYPE_CELL);
	char lines[2][LB_LINE];
	int n = ui_balance_lines(font, item->name, box.w - 2 * DS_RELATED, SDL_arraysize(lines), lines);
	const int size = box.w * 3 / 5;
	const int top = cy - (size + DS_HINT_GAP + n * DS_LINE_CHROME) / 2;
	mb_glyph(r, item->show ? DS_PIXEL_MP4_TV : DS_PIXEL_MP4_FILMS, cx, top + size / 2, size);
	for (int i = 0; i < n; i++) {
		int y = top + size + DS_HINT_GAP + DS_LINE_CHROME / 2 + i * DS_LINE_CHROME;
		ui_text(r, font, lines[i], cx, ui_cap_y(font, y), 0, UI_TEXT_SOFT);
	}
}

static void card_frame(SDL_Renderer *r, SDL_Rect box, int radius, bool focus)
{
	if (focus) {
		const int gap = DS_RING, edge = gap + DS_FOCUS_RING + DS_RULE;
		SDL_Rect border = {box.x - edge, box.y - edge, box.w + 2 * edge, box.h + 2 * edge};
		SDL_Rect inner = {box.x - gap, box.y - gap, box.w + 2 * gap, box.h + 2 * gap};
		ui_round_rect(r, &border, radius + edge, ui_col(theme()->accent_ink, 255));
		ui_round_rect(r, &inner, radius + gap, ui_col(theme()->ground, 255));
	}
	ui_round_rect(r, &box, radius, ui_col(theme()->surface, 255));
}

static void browse_card(app *a, browser *b, int i, SDL_Rect box, bool focus, unsigned phase, uint32_t *wait)
{
	const bool films = cinema(b->kind), wide = b->kind == MBR_CLIPS, artist = b->kind == MBR_ARTISTS;
	const int al = album_at(b, i), radius = artist ? box.w / 2 : 10;
	const int cx = box.x + box.w / 2, bottom = box.y + box.h;
	card_frame(a->r, box, radius, focus);
	SDL_Texture *pic = picture(a, b->kind, al, wide ? 320 : MPAGE_QUAD_PX);
	if (pic)
		mb_image_in(a->r, pic, box, radius, !films);
	else if (films)
		missing_poster(a->r, al, box);
	else
		mb_glyph(a->r, wide ? DS_PIXEL_MP4_TV : artist ? DS_PIXEL_MP4_ARTIST : DS_PIXEL_MP4_TAPE,
		      cx, box.y + box.h / 2, box.h * 54 / 100);
	if (films) {
		const int tr = video_track(al);
		const vw_state *v = vidstate_all();
		if (v && v[tr].at > 0) {
			const mi_video *meta = mp4idx_video(g_mp4.tracks[tr].path);
			SDL_Rect line = {box.x + DS_RING, bottom - DS_BAR, box.w - 2 * DS_RING, DS_BAR};
			if (meta) progress(a->r, line, v[tr].at, meta->ms);
		}
		if (!focus) ui_round_rect(a->r, &box, radius, (SDL_Color){0, 0, 0, 36});
		return;
	}
	TTF_Font *font = strong(wide ? DS_TYPE_CHROME : DS_TYPE_CELL);
	const char *name = item_name(b, i);
	const int cy = bottom + DS_LINE_CHROME;
	if (focus && ui_text_width(font, name) > box.w)
		mb_text_line(a->r, font, name, box.x, cy, box.w, UI_TEXT, phase, wait);
	else {
		char fit[LB_LINE];
		ui_fit_text(font, name, fit, sizeof fit, box.w);
		ui_text(a->r, font, fit, cx, ui_cap_y(font, cy), 0, focus ? UI_TEXT : UI_TEXT_SOFT);
	}
}

/* The cinema strip shares a line with progress. Reserve space for the
 * translated library label and the full counter before laying out the stamp. */
static int browse_nav(SDL_Renderer *r, const mpage *p, int x, int cy, int w, bool films, unsigned phase, uint32_t *wait)
{
	char pos[48];
	snprintf(pos, sizeof pos, "%d / %d", p->n ? p->cursor + 1 : 0, p->n);
	TTF_Font *font = strong(DS_TYPE_CHROME);
	const int right = x + w, end = right - ui_text_tabular_width(font, pos) - DS_SECTION;
	const int pad = ui_button_width("^ v", DS_HINT_GLYPH);
	const char *library = T(S_MP4_LIB_TITLE);
	const int label = SDL_min(ui_text_width(font, library), w / 4);
	const int left = films ? end - label - DS_HINT_GAP - pad : x;
	ui_button(r, "^ v", left + pad / 2, cy, DS_HINT_GLYPH, UI_BUTTON_PLAIN);
	mb_text_line(r, font, library, left + pad + DS_HINT_GAP, cy, label, UI_TEXT, phase, wait);
	ui_text_tabular(r, font, pos, right, ui_cap_y(font, cy), 1, UI_TEXT_SOFT);
	return films ? left - DS_SECTION - x : 0;
}

static void browse_body(app *a, mpage *p, const shelf_frame *sf, uint32_t *wait)
{
	browser *b = p->ctx;
	if (!p->n) {
		const char *empty = T(S_MUSIC_NO_TRACKS);
		browse_nav(a->r, p, sf->sys.x, sf->keys.y - DS_LIST_ROW, sf->sys.w, false, 0, wait);
		ui_text(a->r, page_font(PAGE_META), empty, ZYPEROS_SCREEN_W / 2,
		        ui_cap_y(page_font(PAGE_META), ZYPEROS_SCREEN_H / 2), 0, UI_TEXT_SOFT);
		return;
	}
	const int focus = p->cursor, al = album_at(b, focus);
	if (b->kind == MBR_ARTISTS) SDL_strlcpy(b->artist, item_name(b, focus), sizeof b->artist);
	const bool films = cinema(b->kind), wide = b->kind == MBR_CLIPS;
	/* The reference strip holds five 168-unit covers or three 290-unit
	 * stills. Add columns on wider panels and distribute rounding across gaps. */
	const int margin = sf->sys.x - DS_RELATED, width = sf->sys.w + 2 * DS_RELATED;
	const int gap = wide ? 21 : 18, pitch = (wide ? 290 : 168) + gap;
	int slots = SDL_max(1, (width + gap + pitch / 2) / pitch);
	int cell = (width + gap) / slots - gap;
	if (films && cell * 3 / 2 > 252 + canvas_more_h()) {
		slots++;
		cell = (width + gap) / slots - gap;
	}
	const int height = films ? cell * 3 / 2 : wide ? cell * 9 / 16 : cell;
	const int y = sf->keys.y - (films ? 30 : wide ? 97 : 90) - height;
	const int first = SDL_clamp(focus - slots / 2, 0, SDL_max(0, p->n - slots));
	const unsigned phase = mq_phase(MQ_HEAD, focus, b->kind);
	const float t = b->moved ? ds_out(SDL_min(1.f, (plat_now_ms() - b->moved) / (float)DS_MS_MOVE)) : 1.f;
	if (t < 1.f) *wait = 0;
	const int x = margin + (int)SDL_roundf((1 - t) * b->dir * 14);
	char desc[512] = "";
	SDL_Texture *bg = feature_art(a, b->kind, al, desc, sizeof desc);
	backdrop(a->r, bg, y + (films ? DS_LIST_ROW : 123), films, .65f + .35f * t);
	tabs(a->r, b, phase, wait);
	const int words = bg ? width * 56 / 100 : width - DS_SECTION;
	const int cy = y - DS_LINE_LABEL;
	const int room = browse_nav(a->r, p, margin, cy, width, films, phase, wait);
	if (films) {
		const int tr = video_track(al);
		video_summary(a->r, al, tr, x, 137 + (y - 422) / 3, words, desc, false, phase, wait);
		video_stamp(a->r, al, tr, x, cy, room + margin - x, phase, wait);
	} else
		record_summary(a->r, b, focus, x, 170 + (y - 446) / 2, words, phase, wait);
	for (int i = first; i < p->n && i < first + slots; i++) {
		const int dx = margin + (width - cell) * (i - first) / SDL_max(1, slots - 1);
		browse_card(a, b, i, (SDL_Rect){dx, y, cell, height}, i == focus, phase, wait);
	}
	if (b->kind == MBR_ALBUMS && !shot_path && p->n > slots &&
	    (b->warm_first != first || b->warm_slots != slots)) {
		b->warm_first = first;
		b->warm_slots = slots;
		if (first + slots < p->n) mp4thumb_whole(a, album_at(b, first + slots), MPAGE_QUAD_PX);
		if (first > 0) mp4thumb_whole(a, album_at(b, first - 1), MPAGE_QUAD_PX);
	}
}

static const char *play_label(int al)
{
	const vw_state *w = vidstate_all();
	return T(w && w[video_track(al)].at > 0 ? S_GAMES_RESUME : S_MP4_HINT_PLAY);
}

static void film_controls(SDL_Renderer *r, int al, int tr, int x, int y, int w, unsigned phase, uint32_t *wait)
{
	const vw_state *v = vidstate_of(al);
	const mi_video *meta = mp4idx_video(g_mp4.tracks[tr].path);
	const double at = v ? v->at : 0;
	TTF_Font *small = strong(DS_TYPE_CHROME);
	if (meta && meta->ms > 0) {
		char elapsed[32], total[32];
		mmss(elapsed, sizeof elapsed, at);
		mmss(total, sizeof total, meta->ms / 1000.);
		const int left = x + ui_text_tabular_width(small, elapsed) + DS_HINT_GAP;
		const int right = x + w - ui_text_tabular_width(small, total) - DS_HINT_GAP;
		ui_text_tabular(r, small, elapsed, x, ui_cap_y(small, y), -1, UI_TEXT_SOFT);
		ui_text_tabular(r, small, total, x + w, ui_cap_y(small, y), 1, UI_TEXT_SOFT);
		progress(r, (SDL_Rect){left, y - DS_BAR / 2, right - left, DS_BAR}, at, meta->ms);
		y += DS_SECTION;
	} else if (v && (at > 0 || v->watched)) {
		video_words info;
		video_about(tr, &info);
		mb_text_line(r, small, info.facts, x, y, w, UI_TEXT_SOFT, phase, wait);
		y += DS_SECTION;
	}
	const SDL_Rect btn = {x, y, w, DS_LIST_ROW};
	ui_round_rect(r, &btn, DS_RADIUS_ROW, ui_col(theme()->accent, 255));
	ui_button(r, "A", x + 40, y + btn.h / 2, DS_LINE_SUPPORT, UI_BUTTON_ON_ACCENT);
	mb_text_line(r, strong(DS_TYPE_TOPBAR), play_label(al), x + 72, y + btn.h / 2, w - 90,
	             ui_col(theme()->on_accent, 255), phase, wait);
}

/* The same poster and synopsis as the browser, followed by the current
 * season and its episodes, or the film's own clock and play button. */
static void detail(app *a, mpage *p, const shelf_frame *sf, uint32_t *wait, int al, int tr)
{
	const ml_album *b = &g_mp4.albums[al];
	const int x = sf->sys.x - DS_RELATED, right = ZYPEROS_SCREEN_W - x;
	const int pw = SDL_min((sf->keys.y - 218) * 2 / 3, (right - x) * 36 / 100);
	const int height = pw * 3 / 2, top = (ZYPEROS_SCREEN_H - height) / 2 - DS_RULE;
	const int tx = x + pw + DS_LINE_META, tw = right - tx;
	const SDL_Rect poster = {x, top, pw, height};
	char desc[512] = "";
	const unsigned phase = mq_phase(MQ_HEAD, al, 0);
	/* Every cache lookup can evict a previous texture. Copy the words
	 * first and use the borrowed poster before requesting any more art. */
	mp4thumb_feature(a, al, false, MP4THUMB_FEATURE_PX, desc, sizeof desc);
	SDL_Texture *pic = poster_art(a, al, tr, MPAGE_COVER_PX);
	if (!pic) pic = mp4thumb_feature(a, al, false, MP4THUMB_FEATURE_PX, desc, sizeof desc);
	if (pic)
		mb_image_in(a->r, pic, poster, DS_RADIUS_CELL, false);
	else {
		ui_round_rect(a->r, &poster, DS_RADIUS_CELL, ui_col(theme()->surface, 255));
		missing_poster(a->r, al, poster);
	}
	/* The language list follows the selected episode, not the playing file. */
	char subtitles[160];
	vidsubs_of(g_mp4.tracks[tr].path, subtitles, sizeof subtitles);
	if (*subtitles) {
		const int cy = poster.y + poster.h + DS_LINE_CHROME;
		const int icon = DS_HINT_GLYPH;
		ui_glyph_draw(a->r, UI_GLYPH_CAPTIONS, x + icon / 2, cy, icon, UI_TEXT_SOFT);
		mb_text_line(a->r, page_font(PAGE_CHROME), subtitles, x + icon + DS_HINT_GAP, cy,
		             pw - icon - DS_HINT_GAP, UI_TEXT_SOFT, phase, wait);
	}
	if (!hometoast_on()) {
		TTF_Font *f = strong(DS_TYPE_SUPPORT);
		const char *word = T(b->show ? S_MP4_EPISODES : S_GAMES_DETAILS);
		const int w = SDL_min(2 * header_half(), ui_text_width(f, word));
		mb_text_line(a->r, f, word, (ZYPEROS_SCREEN_W - w) / 2, heading_y(), w, UI_TEXT, phase, wait);
	}
	video_summary(a->r, al, tr, tx, top + 21, tw, desc, true, phase, wait);
	int y = top + (*desc ? 227 : 119);
	if (!b->show) {
		film_controls(a->r, al, tr, tx, y + DS_HINT_GAP, tw, phase, wait);
		return;
	}
	ui_round_rect(a->r, &(SDL_Rect){tx, y, tw, DS_RULE}, 0, ui_col(theme()->edge, 255));
	if (p->tabs) {
		const char *word = p->tabs->name(p->tabs->at);
		TTF_Font *f = strong(DS_TYPE_TOPBAR);
		const int cw = SDL_max(ui_button_width("L1", 30), ui_button_width("R1", 30));
		const int w = SDL_min(tw - 2 * (cw + DS_HINT_GAP), ui_text_width(f, word));
		const int cy = y + DS_LINE_SUPPORT;
		ui_button(a->r, "L1", tx + cw / 2, cy, 30, UI_BUTTON_PLAIN);
		ui_button(a->r, "R1", right - cw / 2, cy, 30, UI_BUTTON_PLAIN);
		mb_text_line(a->r, f, word, tx + (tw - w) / 2, cy, w, UI_TEXT, phase, wait);
		y += DS_LINE_LABEL;
	} else
		y += DS_SECTION;
	p->col = (SDL_Rect){tx + DS_ROWS_PLATE_OUT, y, tw - 2 * DS_ROWS_PLATE_OUT, 0};
	p->rows = SDL_max(1, (sf->keys.y - y - 18) / p->row_h);
	uint32_t next = ds_rows_draw(&p->m, a->r,
	                             &(ds_rows){.col = p->col,
	                                        .rows = p->rows,
	                                        .row_h = p->row_h,
	                                        .count = p->n,
	                                        .cursor = p->cursor,
	                                        .every = in_held_every(&a->in),
	                                        .name_of = p->name_of,
	                                        .end_of = p->end_of,
	                                        .lead = p->lead,
	                                        .lead_w = p->lead_w,
	                                        .mark_of = p->mark_of,
	                                        .tone_of = p->tone_of,
	                                        .done_of = p->done_of,
	                                        .accent = true},
	                             p->ctx, plat_now_ms(), mq_phase(MQ_ROWS, p->cursor, p->n));
	*wait = SDL_min(*wait, next);
}

void mp4_episode_body(app *a, mpage *p, const shelf_frame *sf, uint32_t *wait, int al, int track)
{
	detail(a, p, sf, wait, al, track);
}

typedef struct {
	browser *b;
	int al;
	bool played;
} film_ctx;

static int film_count(mpage *p)
{
	(void)p;
	return 1;
}
static const char *film_name(void *ctx, int i)
{
	(void)i;
	return play_label(((film_ctx *)ctx)->al);
}

static void film_body(app *a, mpage *p, const shelf_frame *sf, uint32_t *wait)
{
	const film_ctx *film = p->ctx;
	detail(a, p, sf, wait, film->al, g_mp4.albums[film->al].first);
}

static mp4_exit play_film(app *a, const film_ctx *film)
{
	const char *path = g_mp4.tracks[g_mp4.albums[film->al].first].path;
	if (!mpage_loaded() || strcmp(mp4c_path(), path))
		video_films(film->b->ids, film->b->n, film->al);
	else if (!mp4c_playing())
		mp4c_toggle();
	return mp4_now_screen(a);
}

static bool film_accept(app *a, mpage *p, mp4_exit *how)
{
	((film_ctx *)p->ctx)->played = true;
	*how = play_film(a, p->ctx);
	return true;
}

static bool film_more(app *a, mpage *p, mp4_exit *how)
{
	film_ctx *film = p->ctx;
	if (!video_item_more(a, p, film->al, 0, film->b->ids, film->b->n, how)) return false;
	film->played = *how == MP4_BACK;
	return true;
}

static void film_mark(app *a, mpage *p)
{
	(void)a;
	video_mark_toggle(g_mp4.albums[((film_ctx *)p->ctx)->al].first);
}

static int film_hints(mpage *p, key_hint *h)
{
	const film_ctx *c = p->ctx;
	const vw_state *v = vidstate_of(c->al);
	h[0] = (key_hint){"A", play_label(c->al)};
	h[1] = (key_hint){"X", T(S_GAMES_DETAILS)};
	h[2] = (key_hint){"Y", T(v && v->watched && v->at <= 0 ? S_MP4_SAID_UNWATCHED : S_MP4_WATCHED)};
	h[3] = (key_hint){"B", T(S_CONTROLS_BACK)};
	return 4;
}

static mp4_exit film_page(app *a, film_ctx *c)
{
	mpage p = {.ctx = c,
	           .videos = true,
	           .count = film_count,
	           .name_of = film_name,
	           .body = film_body,
	           .accept = film_accept,
	           .x_key = film_more,
	           .y_key = film_mark,
	           .hints = film_hints};
	snprintf(p.heading, sizeof p.heading, "MP4 / %s / %s", T(S_SYSMENU_MP4_VIDEOS), g_mp4.albums[c->al].name);
	return mpage_run(a, &p);
}

/* Playback may have moved on while the browser was underneath. */
static void follow_player(mpage *p)
{
	browser *b = p->ctx;
	if (p->gen != g_mp4_gen || !mp4c_is_videos()) return;
	/* A stopped player has no live path. The queue still names the film
	 * that just finished, which may be different from the first one. */
	const char *path = mp4c_track(mp4c_now()->index);
	if (!path || !*path) return;
	for (int i = 0; i < b->n; i++) {
		const ml_album *al = &g_mp4.albums[b->ids[i]];
		if (!al->show && !strcmp(path, g_mp4.tracks[al->first].path)) {
			p->cursor = i;
			return;
		}
	}
}

static bool open_item(app *a, mpage *p, mp4_exit *how, bool direct)
{
	browser *b = p->ctx;
	int id = b->ids[p->cursor];
	mp4_exit got;
	if (b->kind == MBR_ARTISTS)
		got = music_artist_open(a, id, direct);
	else if (b->kind == MBR_ALBUMS) {
		const ms_album *al = &b->music->albums[id];
		got = direct ? music_play_track(a, b->music->songs[b->music->order[al->first]].track)
		             : music_album_page(a, id);
	} else if (b->kind == MBR_CLIPS) {
		got = video_item_open(a, id, 0);
		follow_player(p);
	} else if (g_mp4.albums[id].show) {
		got = direct ? video_item_open(a, id, video_show_next(id)) : video_show_page(a, id, false);
	} else {
		film_ctx film = {.b = b, .al = id};
		got = direct ? play_film(a, &film) : film_page(a, &film);
		if (direct || film.played) follow_player(p);
	}
	return mpage_after(a, got, how);
}

static bool accept(app *a, mpage *p, mp4_exit *how)
{
	return open_item(a, p, how, false);
}

/* Up Next follows the actual shuffled order, not the order of the
 * covers. Without a loaded clip the same list previews the next queue. */
typedef struct {
	browser *b;
	bool live, played;
	unsigned queue;
} clip_list;

static int clip_count(mpage *p)
{
	clip_list *list = p->ctx;
	if (!list->live) return list->b->n;
	return mp4c_is_videos() && list->queue == mp4c_queue_left() ? mp4c_now()->count : 0;
}

static int clip_track(void *ctx, int i)
{
	const clip_list *list = ctx;
	if (!list->live) return g_mp4.albums[list->b->ids[i]].first;
	return vidstate_track(mp4c_track(i));
}

static const char *clip_name(void *ctx, int i)
{
	int tr = clip_track(ctx, i);
	return tr >= 0 ? g_mp4.tracks[tr].name : "";
}

static void clip_body(app *a, mpage *p, const shelf_frame *sf, uint32_t *wait)
{
	mpage_queue_body(a, p, sf, wait, clip_track);
}

static int clip_mark(void *ctx, int i)
{
	return ((clip_list *)ctx)->live && mpage_loaded() && mp4c_now()->index == i ? UI_GLYPH_PLAY : -1;
}

static int clip_hints(mpage *p, key_hint *h)
{
	int n = 0;
	if (p->n) {
		h[n++] = (key_hint){"A", T(S_MP4_HINT_PLAY)};
		h[n++] = (key_hint){"Y", T(S_MP4_SHUFFLE_CLIPS)};
	}
	h[n++] = (key_hint){"B", T(S_CONTROLS_BACK)};
	return n;
}

static bool clip_shuffle(app *a, mpage *p, mp4_exit *how)
{
	clip_list *list = p->ctx;
	if (!p->n) return false;
	uisound_play(DS_SOUND_ACCEPT);
	*how = video_clips(a, -1);
	list->played = true;
	return true;
}

static bool clip_accept(app *a, mpage *p, mp4_exit *how)
{
	clip_list *list = p->ctx;
	int tr = clip_track(list, p->cursor);
	if (tr < 0) return false;
	if (!list->live)
		*how = video_clips(a, tr);
	else {
		if (list->queue != mp4c_queue_left() || !mp4c_is_videos()) return false;
		if (mp4c_now()->index != p->cursor) {
			if (!mp4c_clip_jump(p->cursor)) return false;
		} else if (!mp4c_playing()) {
			/* The last item can finish while this page is open. */
			mp4c_toggle();
		}
		*how = mp4_now_screen(a);
	}
	list->played = true;
	return true;
}

static mp4_exit clip_queue(app *a, mpage *p)
{
	browser *b = p->ctx;
	clip_list list = {.b = b,
	                  .queue = mp4c_queue_left(),
	                  .live = mpage_loaded() && mp4c_is_videos() && vidstate_clip(mp4c_path())};
	mpage q = {.ctx = &list,
	           .videos = true,
	           .count = clip_count,
	           .name_of = clip_name,
	           .body = clip_body,
	           .mark_of = clip_mark,
	           .hints = clip_hints,
	           .accept = clip_accept,
	           .y_open = clip_shuffle,
	           .cursor = list.live ? mp4c_now()->index : p->cursor};
	snprintf(q.heading, sizeof q.heading, "%s / %s", T(S_MP4_CLIPS), T(S_MP4_UP_NEXT));
	const int before = mp4c_now()->index;
	const mp4_exit got = mpage_run(a, &q);
	if (list.played || (list.live && before != mp4c_now()->index)) follow_player(p);
	return got;
}

static bool quick(app *a, mpage *p, mp4_exit *how)
{
	browser *b = p->ctx;
	if (b->kind == MBR_CLIPS) {
		mp4_exit got = clip_queue(a, p);
		return mpage_after(a, got, how);
	}
	return open_item(a, p, how, true);
}

static bool library(app *a, mpage *p, mp4_exit *how)
{
	browser *b = p->ctx;
	mb_kind target = MBR_COUNT; /* Back, unless the user chose a tab. */
	const mp4_exit got = mp4_library_tab(a, b->kind, &target);
	if (got == MP4_REBUILT || p->gen != g_mp4_gen) {
		/* A folder change can replace all IDs while the library stays
		 * open. Carry only a subsequent explicit choice into a new view. */
		b->reopen = target;
		*how = got == MP4_CLOSE ? MP4_CLOSE : MP4_REBUILT;
		return true;
	}
	if (mpage_after(a, got, how)) return true;
	if (target != MBR_COUNT && target != b->kind) select_tab(p, target);
	return false;
}

static bool secondary(app *a, mpage *p, mp4_exit *how)
{
	browser *b = p->ctx;
	if (!p->n) return false;
	int al = album_at(b, p->cursor);
	if (cinema(b->kind)) {
		if (g_mp4.albums[al].solo)
			video_mark_toggle(g_mp4.albums[al].first);
		else
			uisound_play(DS_SOUND_DENY);
		return false;
	}
	uisound_play(DS_SOUND_ACCEPT);
	if (b->kind == MBR_CLIPS) {
		const mp4_exit got = video_clips(a, -1);
		follow_player(p);
		return mpage_after(a, got, how);
	}
	return mp4_shuffle_all() && mpage_after(a, mp4_now_screen(a), how);
}

static int hints(mpage *p, key_hint *out)
{
	const browser *b = p->ctx;
	int n = 0;
	if (p->n) {
		int al = album_at(b, p->cursor);
		if (cinema(b->kind)) {
			const bool show = g_mp4.albums[al].show;
			out[n++] = (key_hint){"A", T(show ? S_MP4_EPISODES : S_GAMES_DETAILS)};
			out[n++] = (key_hint){"X", play_label(al)};
			if (!show) {
				const vw_state *v = vidstate_of(al);
				out[n++] = (key_hint){
				        "Y", T(v && v->watched && v->at <= 0 ? S_MP4_SAID_UNWATCHED : S_MP4_WATCHED)};
			}
		} else {
			const bool clip = b->kind == MBR_CLIPS;
			out[n++] = (key_hint){"A", T(clip ? S_MP4_HINT_PLAY : S_GAMES_OPEN)};
			out[n++] = (key_hint){"X", T(clip ? S_MP4_UP_NEXT : S_MP4_HINT_PLAY)};
			out[n++] = (key_hint){"Y", T(clip ? S_MP4_SHUFFLE_CLIPS : S_MP4_MODE_SHUFFLE)};
		}
	}
	out[n++] = (key_hint){"B", T(S_CONTROLS_BACK)};
	return n;
}

void mp4_film_shot(app *a, int row)
{
	int al = -1;
	for (int i = 0; i < g_mp4.nalbums; i++) {
		if (!g_mp4.albums[i].solo) continue;
		al = i;
		if (row-- <= 0) break;
	}
	if (al >= 0) {
		film_ctx c = {.al = al};
		film_page(a, &c);
	}
}

mp4_exit mp4_browser(app *a, mb_kind initial)
{
	for (;;) {
		browser b = {.kind = initial, .reopen = MBR_COUNT};
		mpage p = {.ctx = &b,
		           .body = browse_body,
		           .count = count,
		           .name_of = item_name,
		           .navigate = navigate,
		           .down_open = library,
		           .accept = accept,
		           .x_key = quick,
		           .y_open = secondary,
		           .hints = hints};
		mp4idx_open();
		b.ids = calloc((size_t)SDL_max(g_mp4.nalbums, g_mp4.ntracks) + 1, sizeof *b.ids);
		if (!b.ids) return MP4_BACK;
		title_of(&p);
		mp4_exit how = mpage_run(a, &p);
		free(b.ids);
		if (how != MP4_REBUILT || b.reopen == MBR_COUNT || !a->running || want_quit) return how;
		initial = b.reopen;
	}
}
