/* SPDX-License-Identifier: GPL-3.0-only */
/* MP4's Vinyl (src/pixvinyl.h) round a whole turn, a degree a step, with no
 * window, on the panel sizes the handhelds have:
 *
 *   - The label, with a cover of one color no other part has, is inside its
 *     ring at every angle: each cell of it, and no cell or pixel past it.
 *   - The label, marks and both reflections turn at the same angle.
 *     The platter, spindle and gaps between songs stay put.
 *   - With no cover the label has a print, and it turns too. */
#include "../src/platform.h"
#include "../src/pixvinyl.h"
#include "../src/vinyl.h"
#include "../src/mp4look.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define COVER 0xffff00ffu
#define ARM_AWAY (-90.0f)      /* the tonearm clear of the record */

static int fails;

static void check(bool ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	fails += !ok;
}

static Uint32 at(const SDL_Surface *s, int x, int y)
{
	return *(const Uint32 *)(const void *)((const char *)s->pixels + y * s->pitch + x * 4);
}

static float away(float i, float j) { return hypotf(i - PV_CX, j - PV_CY); }

/* The two lit groove tones for 0x2d4a5f, mixed 26% and 36% towards white.
 * Neither a mark nor any other groove tone has these colors. */
static bool reflection(Uint32 c)
{
	return (c & 0xffffff) == 0x647989 || (c & 0xffffff) == 0x798b99;
}

static Uint32 cell(const SDL_Surface *s, int i, int j)
{
	return at(s, i * PV_CELL + PV_CELL / 2, j * PV_CELL + PV_CELL / 2);
}

static void together(SDL_Renderer *r, SDL_Surface *s, pv_tex *t, SDL_Texture *cover, bool dark, int tracks)
{
	static const int DX[] = { 0, 4, 0, -4 }, DY[] = { -4, 0, 4, 0 };
	Uint32 first[PV_W * PV_H];
	unsigned char base[PV_W * PV_H * 4];
	char said[160];
	int bad = 0, fixed = 0, wrong = 0, gaps = 0;

	if (!pv_ready(r, t, &DS_THEME[dark ? DS_DARK : DS_LIGHT], dark, 0x2d4a5f, tracks)) {
		check(false, "prepare the vinyl");
		return;
	}
	/* A dark scuff can have the same color as a gap. Check the layout
	 * on the unmarked face, and the gaps again on every drawn frame. */
	if (!pv_cells(&DS_THEME[dark ? DS_DARK : DS_LIGHT], dark, 0x2d4a5f, tracks, base)) {
		check(false, "read the groove colors");
		return;
	}
	mp4l_disc disc = { 0 };
	mp4l_wind wind = { 0 };
	for (int step = 0; step <= 96; step++) {
		int a = step <= 72 ? step * 5 : 360 - (step - 72) * 15;
		if (step > 72) {
			/* An accepted backward seek on a paused record, 15 degrees per step. */
			mp4l_disc_seek(&wind, 1, step * 32, -1, 100, 90);
			mp4l_disc_wind(&wind, 1, step * 32, true, false);
			mp4l_disc_frame(&disc, 31.25f, 0, 0, &wind, step * 32 + 32);
			if (fabsf(disc.ang - a) > .001f) wrong++;
		}
		int count[2] = { 0 };
		float sum[2] = { 0 };

		SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
		SDL_RenderClear(r);
		pv_draw(r, t, PV_CX * PV_CELL, PV_CY * PV_CELL, cover, step > 72 ? disc.ang : (float)a, ARM_AWAY);
		SDL_RenderFlush(r);
		if (a % 90 == 0) {
			int q = a / 90 % 4;
			if (cell(s, PV_CX + DX[q], PV_CY + DY[q]) != COVER ||
			    cell(s, PV_CX - DX[q], PV_CY - DY[q]) != 0xff00ff00u) wrong++;
		}
		for (int j = 0; j < PV_H; j++)
			for (int i = 0; i < PV_W; i++) {
				const Uint32 c = cell(s, i, j);
				const float dx = i + 0.5f - PV_CX, dy = j + 0.5f - PV_CY, d = hypotf(dx, dy);
				const int n = j * PV_W + i;
				const float out = VIN_GROOVE_OUT / PV_CELL, in = VIN_GROOVE_IN / PV_CELL;
				const bool groove = d >= in && d <= VIN_R / PV_CELL - 2;
				bool gap = false;

				for (int k = 1; k < tracks; k++)
					if (fabsf(d - (out - (out - in) * k / tracks)) < fminf(.5f, 4.0f / tracks)) gap = true;
				/* A track gap is the base 0x2d4a5f darkened by 30 percent.
				 * Check its actual color, not just that it stays still. */
				if (!step && groove) {
					const unsigned char *f = base + n * 4;

					if (gap) gaps++;
					if (gap != (f[0] == 0x20 && f[1] == 0x34 && f[2] == 0x43)) fixed++;
				}
				if (groove && gap && (c & 0xffffff) != 0x203443) fixed++;
				if (!step) first[n] = c;
				if (((!groove && d > VIN_LABEL_R / PV_CELL) || d < 1 || gap ||
				     (a == 360 && groove)) && c != first[n]) fixed++;
				if (groove && reflection(c)) {
					const float phi = atan2f(dy, dx) - (float)a * (float)M_PI / 180.0f;
					const float off = remainderf(phi + 2.0f, 2.0f * (float)M_PI);
					const int k = fabsf(off) > (float)M_PI / 2;
					const float err = remainderf(off, (float)M_PI);

					if (gap || fabsf(err) > 0.43f) bad++;
					sum[k] += err;
					count[k]++;
				}
			}
		for (int k = 0; k < 2; k++)
			if (count[k] < 6 || fabsf(sum[k]) > 0.16f * count[k]) bad++;
	}
	snprintf(said, sizeof said, "%s, %d tracks, both reflections follow the label (%d light errors, %d label errors, %d fixed cells moved)",
	         dark ? "dark" : "light", tracks, bad, wrong, fixed);
	check(!bad && !wrong && !fixed && (tracks == 1 || gaps > 0), said);
}

int main(void)
{
	/* A unit in panel pixels: 640 x 480, 1024 x 768, 720 x 720 and 1280 x 720 */
	static const float SCALE[] = { 480 / 768.0f, 1, 720 / 768.0f, 720 / 912.0f };
	static unsigned char face[PV_W * PV_H * 4], seen[32][72];
	const float ring = VIN_LABEL_R / PV_CELL - 0.5f;
	char said[160];
	int past = 0, first_past = -1, lost = 0, still = 0, cells = 0, bins = 0, rings = 0, label_turns = 0;
	SDL_Surface *s, *one;
	SDL_Renderer *r;
	SDL_Texture *cover;
	pv_tex t = { 0 };

	if (SDL_Init(0) != 0) return 2;
	s = SDL_CreateRGBSurfaceWithFormat(0, PV_W * PV_CELL, PV_H * PV_CELL, 32, SDL_PIXELFORMAT_ARGB8888);
	one = SDL_CreateRGBSurfaceWithFormat(0, 64, 64, 32, SDL_PIXELFORMAT_ARGB8888);
	if (!s || !one || !(r = SDL_CreateSoftwareRenderer(s))) return 2;
	SDL_FillRect(one, NULL, COVER);
	cover = SDL_CreateTextureFromSurface(r, one);
	if (!cover || !pv_ready(r, &t, &DS_THEME[DS_LIGHT], false, 0x2d4a5f, 8)) return 2;

	for (size_t k = 0; k < sizeof SCALE / sizeof *SCALE; k++)
		for (int a = 0; a < 360; a++) {
			int n = 0, want = 0;

			SDL_RenderSetScale(r, SCALE[k], SCALE[k]);
			SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
			SDL_RenderClear(r);
			pv_draw(r, &t, PV_CX * PV_CELL, PV_CY * PV_CELL, cover, (float)a, ARM_AWAY);
			SDL_RenderFlush(r);
			/* A pixel of a cell in the ring is no farther than the cell's
			 * corner, and a pixel for the scale's rounding */
			for (int y = 0; y < (int)(s->h * SCALE[k]); y++)
				for (int x = 0; x < (int)(s->w * SCALE[k]); x++)
					if (at(s, x, y) == COVER &&
					    away((x + 0.5f) / SCALE[k] / PV_CELL, (y + 0.5f) / SCALE[k] / PV_CELL) > ring + 0.71f + 1 / (SCALE[k] * PV_CELL)) {
						past++;
						if (first_past < 0) first_past = a;
					}
			if (SCALE[k] != 1) continue;
			for (int j = 0; j < PV_H; j++)
				for (int i = 0; i < PV_W; i++) {
					const bool in = away(i + 0.5f, j + 0.5f) <= ring && !(abs(2 * (i - PV_CX) + 1) == 1 && abs(2 * (j - PV_CY) + 1) == 1);
					const bool is = at(s, i * PV_CELL + 4, j * PV_CELL + 4) == COVER;

					want += in;
					n += in && is;
					if (is && !in) past++;
				}
			lost += want - n;
		}
	snprintf(said, sizeof said, "no pixel of the cover is past the label's ring in a whole turn on four panel sizes (%d, the first at %d degrees)", past, first_past);
	check(past == 0, said);
	snprintf(said, sizeof said, "and every cell inside the ring is the cover's (%d are not)", lost);
	check(lost == 0, said);

	/* The marks: exclude the reflections and the still face. Turned back by the record's
	 * angle, is always at the same few places of its ring */
	SDL_RenderSetScale(r, 1, 1);
	pv_cells(&DS_THEME[DS_LIGHT], false, 0x2d4a5f, 8, face);
	for (int a = 0; a < 360; a++) {
		int here = 0;

		pv_draw(r, &t, PV_CX * PV_CELL, PV_CY * PV_CELL, cover, (float)a, ARM_AWAY);
		SDL_RenderFlush(r);
		for (int j = 0; j < PV_H; j++)
			for (int i = 0; i < PV_W; i++) {
				const unsigned char *f = face + (j * PV_W + i) * 4;
				const float d = away(i + 0.5f, j + 0.5f);
				const Uint32 c = at(s, i * PV_CELL + 4, j * PV_CELL + 4);

				if (d < VIN_GROOVE_IN / PV_CELL || d > VIN_R / PV_CELL) continue;
				if (reflection(c)) continue;
				if ((c & 0xffffff) == ((Uint32)f[0] << 16 | (Uint32)f[1] << 8 | f[2])) continue;
				seen[(int)d][(int)fmodf(atan2f(j + 0.5f - PV_CY, i + 0.5f - PV_CX) * 180 / (float)M_PI - (float)a + 720, 360) / 5] = 1;
				here++;
			}
		cells += here;
		if (!here) still++;
	}
	for (int d = 0; d < 32; d++) {
		int n = 0;

		for (int b = 0; b < 72; b++) n += seen[d][b];
		bins += n;
		rings += n > 0;
	}
	snprintf(said, sizeof said, "marks on %d rings turn with the record at its angle (%d cells a frame, at %d of %d places; %d frames have none)",
	         rings, cells / 360, bins, rings * 72, still);
	check(rings >= 8 && !still && bins * 4 < rings * 72, said);

	/* No cover */
	for (int a = 0; a < 360; a += 10) {
		static Uint32 was[PV_W * PV_H];
		int moved = 0;

		pv_draw(r, &t, PV_CX * PV_CELL, PV_CY * PV_CELL, NULL, (float)a, ARM_AWAY);
		SDL_RenderFlush(r);
		for (int j = 0; j < PV_H; j++)
			for (int i = 0; i < PV_W; i++) {
				const Uint32 c = at(s, i * PV_CELL + 4, j * PV_CELL + 4);

				if (away(i + 0.5f, j + 0.5f) <= ring) moved += c != was[j * PV_W + i];
				was[j * PV_W + i] = c;
			}
		label_turns += a && moved >= 5;
	}
	snprintf(said, sizeof said, "with no cover the label's print turns (%d of 35 steps of 10 degrees)", label_turns);
	check(label_turns == 35, said);

	/* The upper half of the label stays magenta. Follow it and the green
	 * lower half through every quarter turn with the two reflections. */
	SDL_DestroyTexture(cover);
	SDL_FillRect(one, &(SDL_Rect){ 0, 32, 64, 32 }, 0xff00ff00u);
	cover = SDL_CreateTextureFromSurface(r, one);
	if (!cover) return 2;
	for (int dark = 0; dark < 2; dark++) {
		together(r, s, &t, cover, dark != 0, 8);
		together(r, s, &t, cover, dark != 0, 9);
		together(r, s, &t, cover, dark != 0, 1);
		/* Narrow gaps still leave room for both reflections. */
		together(r, s, &t, cover, dark != 0, 16);
		together(r, s, &t, cover, dark != 0, 32);
	}
	pv_free(&t);
	SDL_DestroyTexture(cover);
	SDL_DestroyRenderer(r);
	SDL_FreeSurface(one);
	SDL_FreeSurface(s);
	printf("pixvinyl: %s\n", fails ? "FAIL" : "PASS");
	return fails != 0;
}
