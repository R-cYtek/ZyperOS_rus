/* SPDX-License-Identifier: GPL-3.0-only */
/* MP4's Vinyl (src/pixvinyl.h) round a whole turn, a degree a step, with no
 * window, on the panel sizes the handhelds have:
 *
 *   - The label, with a cover of one color no other part has, is inside its
 *     ring at every angle: each cell of it, and no cell or pixel past it.
 *   - The record's marks go round with it at its own angle, and between
 *     them its face, with the light on it, stands still.
 *   - With no cover the label has a print, and it turns too. */
#include "../src/platform.h"
#include "../src/pixvinyl.h"
#include "../src/vinyl.h"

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

	/* The marks: what is not the still face, turned back by the record's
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

	pv_free(&t);
	SDL_DestroyTexture(cover);
	SDL_DestroyRenderer(r);
	printf("pixvinyl: %s\n", fails ? "FAIL" : "PASS");
	return fails != 0;
}
