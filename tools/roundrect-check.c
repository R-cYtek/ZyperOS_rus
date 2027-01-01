/* SPDX-License-Identifier: GPL-3.0-only */
/* round_rect_rects against the shape pixel by pixel: for every radius up to
 * ROUND_MAX and a spread of sizes around it, every pixel whose centre is in
 * the shape is in exactly one rect, and no other pixel is in any. A corner's
 * pixel is in the shape when its centre is in the corner's circle, in whole
 * numbers here, apart from the inset sums round_rect_rects makes. Exactly
 * once is what keeps a translucent fill's blend the same. A square's shape
 * is also its own quarter turn: a circle as tall as it is wide (until
 * 2026-12-17 a 34 by 34 one was 32 tall). No rect is empty: SDL's software
 * renderer fills one a row high, so a half clear pill had its middle row
 * twice. The rects are about as many as the rows were, but no wider than a
 * corner except the two bands (roundrect.h). */
#include "../src/roundrect.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

/* Whether pixel (x, y) of a w by h rect with corners of `radius` is in the
 * shape: in the middle cross, or its centre in its corner's circle */
static int inside(int w, int h, int radius, int x, int y)
{
	long a, b;

	if (radius <= 0 || (x >= radius && x < w - radius) || (y >= radius && y < h - radius))
		return 1;
	/* Fold the pixel into the top left corner */
	if (x >= w - radius) x = w - 1 - x;
	if (y >= h - radius) y = h - 1 - y;
	a = 2L * (radius - x) - 1;
	b = 2L * (radius - y) - 1;
	return a * a + b * b <= 4L * radius * radius;
}

/* The shape, pixel by pixel, into `want` */
static void rows(int w, int h, int radius, unsigned char *want)
{
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) want[(size_t)y * w + x] = (unsigned char)inside(w, h, radius, x, y);
}

static void one(int w, int h, int asked, unsigned char *want, unsigned char *got,
                long *sum_rows, long *sum_rects)
{
	rr_rect out[ROUND_RECTS];
	int radius = round_rect_radius(w, h, asked), n;
	const int ox = 7, oy = 3;   /* anywhere on the screen, not only at 0,0 */

	if (radius > ROUND_MAX) return;
	rows(w, h, radius, want);
	memset(got, 0, (size_t)w * h);
	n = round_rect_rects(ox, oy, w, h, radius, out);
	if (n > ROUND_RECTS) { printf("FAIL %dx%d r%d: %d rects\n", w, h, radius, n); failures++; return; }
	for (int i = 0; i < n; i++) {
		const rr_rect *q = &out[i];

		if (q->w <= 0 || q->h <= 0) {
			printf("FAIL %dx%d r%d: rect %d is %dx%d\n", w, h, radius, i, q->w, q->h);
			failures++;
			return;
		}
		for (int y = q->y - oy; y < q->y - oy + q->h; y++)
			for (int x = q->x - ox; x < q->x - ox + q->w; x++) {
				if (x < 0 || y < 0 || x >= w || y >= h) {
					printf("FAIL %dx%d r%d: rect %d leaves the rect\n", w, h, radius, i);
					failures++;
					return;
				}
				got[(size_t)y * w + x]++;
			}
	}
	for (int k = 0; k < w * h; k++)
		if (got[k] != want[k]) {
			printf("FAIL %dx%d r%d: pixel %d,%d drawn %d times, the shape says %d\n",
			       w, h, radius, k % w, k / w, got[k], want[k]);
			failures++;
			return;
		}
	if (w == h)
		for (int y = 0; y < h; y++)
			for (int x = 0; x < w; x++)
				if (want[(size_t)y * w + x] != want[(size_t)x * w + y]) {
					printf("FAIL %dx%d r%d: not its own quarter turn at %d,%d\n", w, h, radius, x, y);
					failures++;
					return;
				}
	*sum_rows += radius > 0 ? 1 + 2 * radius : 1;
	*sum_rects += n;
}

int main(void)
{
	/* Room for the largest below: a panel, 900 by 600 */
	const size_t room = 1024 * 1024;
	unsigned char *want = malloc(room), *got = malloc(room);
	long sum_rows = 0, sum_rects = 0, shapes = 0;

	if (!want || !got) return 1;
	/* Every radius, on rects just big enough for it, a little bigger, and a
	 * panel's size; and radii past the sides, which the shape clamps */
	for (int r = 0; r <= ROUND_MAX; r++) {
		const int sides[] = { 2 * r, 2 * r + 1, 2 * r + 7, 2 * r + 40 };

		for (int a = 0; a < 4; a++)
			for (int b = 0; b < 4; b++) {
				if (sides[a] < 1 || sides[b] < 1) continue;
				one(sides[a], sides[b], r, want, got, &sum_rows, &sum_rects);
				shapes++;
			}
		one(r + 1, 3 * r + 1, r, want, got, &sum_rows, &sum_rects);
		shapes++;
	}
	/* The ones the launcher draws: a key, a row, a card, a panel, a glyph */
	{
		const int sizes[][3] = { { 76, 62, 12 }, { 860, 46, 14 }, { 300, 300, 22 },
		                         { 900, 600, 28 }, { 40, 40, 20 }, { 96, 96, 48 } };

		for (int i = 0; i < 6; i++) {
			rr_rect out[ROUND_RECTS];
			int rad = round_rect_radius(sizes[i][0], sizes[i][1], sizes[i][2]);

			one(sizes[i][0], sizes[i][1], sizes[i][2], want, got, &sum_rows, &sum_rects);
			printf("%dx%d radius %d: %d rects, was %d rows\n", sizes[i][0], sizes[i][1],
			       rad, round_rect_rects(0, 0, sizes[i][0], sizes[i][1], rad, out), 1 + 2 * rad);
			shapes++;
		}
	}
	free(want);
	free(got);
	if (failures) {
		printf("roundrect-check: %d failure(s)\n", failures);
		return 1;
	}
	printf("ok: %ld rounded rects drawn as %ld rects where they were %ld rows, every pixel once\n",
	       shapes, sum_rects, sum_rows);
	return 0;
}
