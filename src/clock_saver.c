/* SPDX-License-Identifier: GPL-3.0-only */
/* The clock screensaver on the screen. See src/clock_saver.h. */
#include "clock_saver.h"

#include "clock.h"
#include "clockscene.h"
#include "ds/focus.h"
#include "ds/layout.h"
#include "hemisphere.h"
#include "i18n.h"
#include "panel.h"
#include "randgame.h"
#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

const char *g_shot_clock, *g_shot_clock_day;
int g_shot_clock_ms = 2000;
bool g_shot_clock_south;

static SDL_Texture *g_tex, *g_small;
static uint32_t *g_px;
static int g_w, g_h;
static unsigned g_drawn, g_from, g_turn;   /* when it began, and at which of his turns */
static clockscene_now g_is;
static bool g_saver, g_timed;
static uint32_t g_date_ink, g_caption_ink;

/* The time, and the place it is told over; `ms` for what moves */
static void now_is(clockscene_now *n, unsigned ms)
{
	struct timespec wall = { 0 };
	struct tm *tm = &n->tm;
	time_t t;

	/* The wall's clock to the millisecond: what a minute of its own does begins on its second */
	clock_gettime(CLOCK_REALTIME, &wall);
	t = wall.tv_sec;
	*n = (clockscene_now){ .h24 = g_clock24, .south = zone_south(getenv("TZ")), .ms = ms, .sub = (uint16_t)(wall.tv_nsec / 1000000) };
	localtime_r(&t, tm);
	/* Never set, on the tutorial's step: any time but a wrong one */
	if (!clock_is_set(t)) {
		tm->tm_hour = 10;
		tm->tm_min = 8;
	}
	if (g_shot_clock) {
		n->ms = (uint32_t)g_shot_clock_ms;
		n->south = g_shot_clock_south;
		n->sub = 0;
	}
	if (g_shot_clock && sscanf(g_shot_clock, "%d:%d", &tm->tm_hour, &tm->tm_min) == 2) {
		static const int KEY[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
		int y = 2026, m = 12, d = 22;

		/* A shot of another day: --saver-day 2026-06-24 */
		if (g_shot_clock_day) {
			static const int LEN[12] = { 31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

			if (sscanf(g_shot_clock_day, "%d-%d-%d", &y, &m, &d) != 3 || y < 1970 || y > 2099 || m < 1 || m > 12 || d < 1 || d > LEN[m - 1] ||
			    (m == 2 && d == 29 && (y % 4 != 0 || (y % 100 == 0 && y % 400 != 0))))
				y = 2026, m = 12, d = 22;
		}
		tm->tm_sec = 0;
		tm->tm_year = y - 1900;
		tm->tm_mon = m - 1;
		tm->tm_mday = d;
		/* Its day of the week, for the words above the time */
		y -= m < 3;
		tm->tm_wday = (y + y / 4 - y / 100 + y / 400 + KEY[m - 1] + d) % 7;
	}
}

bool clock_saver_time(struct tm *tm)
{
	time_t t = time(NULL);
	/* A shot's is its top line's: the host's would change it each minute */
	const bool own = g_shot_saver < 0 && shot_time(&t);

	localtime_r(&t, tm);
	if (own) return clock_is_set(t);
	tm->tm_hour = 10;
	tm->tm_min = 8;
	tm->tm_sec = 0;
	return true;
}

void clock_saver_small_free(void)
{
	if (g_small) SDL_DestroyTexture(g_small);
	g_small = NULL;
}

/* A texture of w x h cells, drawn sharp; NULL with none to be had */
static SDL_Texture *cells(SDL_Renderer *r, int w, int h)
{
	SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);

	if (t) SDL_SetTextureScaleMode(t, SDL_ScaleModeNearest);
	return t;
}

void clock_saver_end(void)
{
	if (g_tex) SDL_DestroyTexture(g_tex);
	if (g_small) SDL_DestroyTexture(g_small);
	free(g_px);
	g_tex = g_small = NULL;
	g_px = NULL;
	g_w = g_h = 0;
	g_drawn = 0;
	g_saver = false;
}

bool clock_saver_step(unsigned now)
{
	return !g_drawn || now - g_drawn >= clockscene_frame_ms(&g_is);
}

unsigned clock_saver_next(unsigned now)
{
	return clock_saver_step(now) ? now : g_drawn + clockscene_frame_ms(&g_is);
}

/* "Tuesday, December 22", and before it AM or PM where the clock has twelve
 * hours, since the digits do not say */
static void day_words(const struct tm *tm, char *out, size_t n)
{
	static const str_id WDAY[7] = { S_ALBUM_WDAY_SUN, S_ALBUM_WDAY_MON, S_ALBUM_WDAY_TUE, S_ALBUM_WDAY_WED,
	                                S_ALBUM_WDAY_THU, S_ALBUM_WDAY_FRI, S_ALBUM_WDAY_SAT };
	char day[96], whole[192];

	snprintf(day, sizeof day, T(S_ALBUM_DAY), clock_month_dated(tm->tm_mon), tm->tm_mday);
	snprintf(whole, sizeof whole, T(S_SAVER_CLOCK_DAY), T(WDAY[tm->tm_wday % 7]), day);
	if (g_clock24) snprintf(out, n, "%s", whole);
	else snprintf(out, n, "%s \xc2\xb7 %s", tm->tm_hour < 12 ? "AM" : "PM", whole);
}

/* The date and the clock have one origin in both views. Reuse the cached
 * texture while a key moves or a song changes between native scene frames. */
static void date_star(SDL_Renderer *r, int cx, int cy, int side, SDL_Color ink)
{
	const SDL_Rect star[] = { { cx - 3, cy - 12, 6, 24 }, { cx - 7, cy - 7, 14, 14 },
	                          { cx - 12, cy - 3, 24, 6 }, { cx + 22 * side - 3, cy - 3, 6, 6 },
	                          { cx + 35 * side - 2, cy - 2, 4, 4 } };

	SDL_SetRenderDrawColor(r, ink.r, ink.g, ink.b, ink.a);
	SDL_RenderFillRects(r, star, sizeof star / sizeof *star);
}

static SDL_Color from_ink(uint32_t ink)
{
	return (SDL_Color){ ink >> 16, ink >> 8, ink, 255 };
}

static void clock_date(SDL_Renderer *r, int y, unsigned now)
{
	TTF_Font *f = ui_face_at(37, true);
	const int cx = ZYPEROS_SCREEN_W / 2, room = ZYPEROS_SCREEN_W - 2 * DS_INSET;
	const SDL_Color ink = from_ink(g_date_ink);
	char words[256];
	int width;

	day_words(&g_is.tm, words, sizeof words);
	width = ui_text_width(f, words);
	if (width + 148 <= room) {
		date_star(r, cx - width / 2 - 32, y, -1, ink);
		date_star(r, cx + width / 2 + 32, y, 1, ink);
	}
	if (width > room) {
		ui_text_marquee(r, f, words, DS_INSET, ui_cap_y(f, y), room, now - g_from, ink);
		return;
	}
	if (ink.b > 127)
		ui_text(r, f, words, cx, ui_cap_y(f, y) + 3, 0, (SDL_Color){ 8, 10, 22, 150 });
	ui_text(r, f, words, cx, ui_cap_y(f, y), 0, ink);
}

static int clock_draw(app *a, unsigned now, bool lock, bool date)
{
	SDL_Renderer *r = a->r;
	const float k = ds_focus_k();
	const int pw = (int)lroundf(ZYPEROS_SCREEN_W * k), ph = (int)lroundf(ZYPEROS_SCREEN_H * k);
	int px = (int)lroundf((float)ph / CLOCKSCENE_ROWS), w, h;

	if (px < 1) px = 1;
	/* Six extra cells below the glass keep the skyline clear of the words,
	 * at exactly the same pixel pitch as the clock. */
	while ((pw + px - 1) / px > CLOCKSCENE_MOST || (ph + px - 1) / px + 6 > CLOCKSCENE_MOST) px++;
	w = (pw + px - 1) / px;
	h = (ph + px - 1) / px + 6;
	if (w != g_w || h != g_h) {
		clock_saver_end();
		g_px = malloc((size_t)w * h * sizeof *g_px);
		if (g_px) g_tex = cells(r, w, h);
		if (!g_tex) fprintf(stderr, "clock: %s\n", g_px ? SDL_GetError() : "no memory for scene");
		g_w = w;
		g_h = h;
	}
	if (!lock) g_saver = true;
	if (!g_drawn) {
		g_from = now;
		g_turn = rg_random() % 4096;
	}
	/* Completely replace the screen underneath even on an allocation or
	 * upload failure. Never draw a stale frame from another screen. */
	SDL_SetRenderDrawColor(r, 8, 10, 22, 255);
	SDL_RenderClear(r);
	if (clock_saver_step(now)) {
		time_t t = time(NULL);

		now_is(&g_is, g_turn * CLOCKSCENE_TURN_MS + (now - g_from));
		g_timed = !lock || (shot_time(&t) && clock_is_set(t));
		if (lock && shot_path) {
			if (g_timed) localtime_r(&t, &g_is.tm);
			g_is.south = g_shot_clock_south;
			g_is.ms = (unsigned)g_shot_clock_ms;
			g_is.sub = 0;
		} else if (!g_shot_clock) g_is.up = now - g_from + 1;
		g_date_ink = clockscene_words_ink(&g_is);
		g_caption_ink = clockscene_caption_ink(&g_is);
		if (g_tex) {
			if (g_timed) clockscene_draw(g_px, w, h, &g_is);
			else clockscene_lock(g_px, w, h, &g_is);
			if (SDL_UpdateTexture(g_tex, NULL, g_px, w * (int)sizeof *g_px) < 0) {
				fprintf(stderr, "clock: upload: %s\n", SDL_GetError());
				SDL_DestroyTexture(g_tex);
				g_tex = NULL;
			}
		}
		g_drawn = now ? now : 1;
	}
	if (!g_tex || SDL_RenderCopyF(r, g_tex, NULL, &(SDL_FRect){ 0, 0, w * px / k, h * px / k }) < 0)
		g_date_ink = g_caption_ink = 0xffffff;
	if (g_timed && date) clock_date(r, (int)lroundf((clockscene_words_row(h) + 3.5f) * px / k), now);
	return (int)lroundf(clockscene_below(h) * px / k);
}

void clock_saver_draw(app *a, unsigned now)
{
	clock_draw(a, now, false, true);
}

int clock_lock_draw(app *a, unsigned now, bool date, SDL_Color *ink)
{
	const int y = clock_draw(a, now, true, date);

	*ink = from_ink(g_caption_ink);
	return y;
}

void clock_lock_end(void)
{
	/* A lock entered from a running saver borrows its scene and time. */
	if (!g_saver) clock_saver_end();
}

void clock_saver_small(SDL_Renderer *r, const SDL_Rect *in, unsigned now)
{
	/* The place whole, the width the small screen's shape asks for */
	static uint32_t *px;
	static int w;
	static unsigned at;
	static clockscene_now is;
	const int h = CLOCKSCENE_ROWS, want = in->h > 0 ? in->w * h / in->h : h;

	if (want < 60 || want > CLOCKSCENE_MOST) return;
	if (w != want || !g_small) {
		if (g_small) SDL_DestroyTexture(g_small);
		free(px);
		w = want;
		px = malloc((size_t)w * (size_t)h * sizeof *px);
		g_small = cells(r, w, h);
		if (g_small) SDL_SetTextureScaleMode(g_small, SDL_ScaleModeLinear);
		at = 0;
	}
	if (!px || !g_small) return;
	if (!at || now - at >= clockscene_frame_ms(&is)) {
		now_is(&is, now);
		clockscene_draw(px, w, h, &is);
		SDL_UpdateTexture(g_small, NULL, px, w * (int)sizeof *px);
		at = now ? now : 1;
	}
	SDL_RenderCopy(r, g_small, NULL, in);
}
