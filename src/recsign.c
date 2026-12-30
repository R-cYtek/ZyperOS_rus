/* SPDX-License-Identifier: GPL-3.0-only */
/* See recsign.h. */
#include "recsign.h"

#include "app.h"
#include "corner.h"
#include "design.h"
#include "platform.h"
#include "recpill.h"
#include "record.h"
#include "shareview_screen.h"
#define SHARESIGN_TV_HERE screenshare_tv_here()
#include "sharesign.h"
#include "theme.h"
#include "topbar.h"

#include <SDL.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>


static struct {
	bool         on, up;             /* one runs; its pill is on the panel */
	uint8_t      share;              /* none runs, and this many watch (recpill_look) */
	Uint32       began;
	long         ms;                 /* what its clock was taken from */
	SDL_Surface *words;              /* what is said now: how to stop it, or that it is smaller */
	Uint32       again;              /* when the second began, ms into it, 0 for not */
	bool         asked;
	bool         told;               /* that a private screen is not in it, once */
	recpill_look look;
	ds_theme     colors;
	uint32_t    *px;
	size_t       room;
	sharesign_no no;                 /* the display refuses a share's */
	bool         refused;            /* ...for so long that the share ends, not asked for yet */
	int          w, h, x;            /* as it is up */
} G;

/* Nothing in a frame asks: the frame is the same with one as without */
void recsign_shot(unsigned ms)
{
	G.on = true;
	G.ms = (long)ms;
}

void recsign_share_shot(int share) { G.share = (uint8_t)share; }

void recsign_place(float scale, int w, int h, int sw, int left, int *x, int *y)
{
	const float in = (float)(canvas_w - TOPBAR_RIGHT) * scale, end = (float)sw - in;
	const float beside = (float)sw - (float)(canvas_w - left + DS_REC_PILL_BESIDE) * scale;
	/* Its words do not always fit left of the marks: then it is moved over
	 * them as far as it needs, and goes back as the words close */
	const float right = left > 0 ? fminf(fmaxf(beside, in + (float)w), end) : end;

	*x = (int)lroundf(right) - w;
	*y = (int)lroundf((float)TOPBAR_MID * scale - (float)h / 2);
}

static void look_at(Uint32 ms, recpill_look *l)
{
	memset(l, 0, sizeof *l);
	recpill_at(ms, l);
	recpill_again(ms, G.again, l);
}

static void words_gone(void)
{
	if (G.words) SDL_FreeSurface(G.words);
	G.words = NULL;
}

/* Painted and put up; false where it did not go up, and is tried again */
static bool put(const recpill_look *l, int sw, float scale)
{
	int w, h, x, y;
	size_t n;

	recpill_size(scale, l, G.words ? G.words->w : 0, &w, &h);
	n = (size_t)w * (size_t)h;
	if (n > G.room) {
		uint32_t *more = realloc(G.px, n * sizeof *more);

		if (!more) return false;
		G.px = more;
		G.room = n;
	}
	recsign_place(scale, w, h, sw, corner_left(), &x, &y);
	recpill_render(G.px, w, h, w, scale, l, G.words ? G.words->pixels : NULL, G.words ? G.words->w : 0,
	               G.words ? G.words->h : 0, theme());
	G.w = w;
	G.h = h;
	G.x = x;
	return plat_sign_show(G.px, w, h, x, y, l->share != 0);
}

void recsign_frame(void)
{
	float scale;
	int sw, x, y;

	if (!G.up || !plat_sign_room(&sw, &scale)) return;
	recsign_place(scale, G.w, G.h, sw, corner_left(), &x, &y);
	if (x == G.x) return;
	G.x = x;
	G.up = plat_sign_show(G.px, G.w, G.h, x, y, G.share != 0);
}

bool recsign_refused(void)
{
	const bool was = G.refused;

	G.refused = false;
	return was;
}

/* With no recording: the pill of the screen shared, while somebody watches.
 * False for nobody. */
static bool tick_share(Uint32 now)
{
	static sharesign s;
	recpill_look l;
	float scale;
	bool tv;
	int sw;
	const int n = sharesign_look(&s, now, &tv);

	memset(&l, 0, sizeof l);
	l.share = G.share = (uint8_t)(n ? n : tv ? RECPILL_TV : 0);
	if (!G.share) {
		sharesign_refused(&G.no, false, now);
		return false;
	}
	if (!plat_sign_room(&sw, &scale)) {
		G.up = false;
		sharesign_refused(&G.no, false, now);
		return true;
	}
	/* One that the platform took down is put up again, whatever is kept here */
	if (plat_sign_shown() && !memcmp(&l, &G.look, sizeof l) && !memcmp(theme(), &G.colors, sizeof G.colors)) return true;
	G.look = l;
	G.colors = *theme();
	G.up = put(&l, sw, scale);
	/* Tried again at each look; there is room for it, so this is the display's no */
	if (sharesign_refused(&G.no, !G.up, now)) G.refused = true;
	return true;
}

void recsign_tick(const sysrec *r)
{
	const Uint32 now = plat_now_ms();
	recpill_look l;
	float scale;
	int sw;

	if (r->state != SYSREC_ON) {
		words_gone();
		G.on = G.asked = G.told = false;
		G.again = 0;
		if (tick_share(now)) return;
		if (G.up) plat_sign_show(NULL, 0, 0, 0, 0, false);
		G.up = false;
		return;
	}
	G.share = 0;
	/* Its clock is the recording's, taken again at each new look */
	if (!G.on || r->ms != G.ms) {
		G.ms = r->ms;
		G.began = now - (Uint32)r->ms;
	}
	G.on = true;
	if (!plat_sign_room(&sw, &scale)) {
		G.up = false;
		return;
	}
	if (sysrec_fewer(r, (long)(now - G.began))) {
		G.again = now - G.began;
		words_gone();
		G.words = record_words_half(plat_renderer());
	}
	/* The first private screen of it: that the video has a card there */
	if (r->hidden && !G.told) {
		G.told = G.asked = true;
		G.again = now - G.began ? now - G.began : 1;
		words_gone();
		G.words = record_words_hidden(plat_renderer());
	}
	look_at(now - G.began, &l);
	l.hidden = r->hidden;
	/* Made once for a recording, and only while they are said */
	if (l.open > 0 && !G.asked) {
		G.asked = true;
		G.words = record_words(plat_renderer());
	} else if (l.open <= 0) {
		words_gone();
	}
	if (plat_sign_shown() && !memcmp(&l, &G.look, sizeof l) && !memcmp(theme(), &G.colors, sizeof G.colors)) return;
	G.look = l;
	G.colors = *theme();
	G.up = put(&l, sw, scale);
}
