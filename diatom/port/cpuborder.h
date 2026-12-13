/* SPDX-License-Identifier: GPL-3.0-only */
/* The Border (diatom_port_border) on a port that paints some of its frames
 * into its pages on the CPU, the TrimUI Brick's (port/brick.c): the host's
 * picture kept as it was handed, the panel-size copy the CPU paints made
 * from it only when a CPU frame paints it, and which frames are the GPU's.
 *
 * The Blur hands a new 32x24 picture every sixth frame (src/border.h). Made
 * into the panel-size copy at each call, that was a smooth stretch of every
 * panel pixel (786,432 on the Brick) on the frame loop's thread, for a copy
 * the GPU path never reads; and the CPU path then painted all three of its
 * pages over again, 9 MB of black and 9 MB of the picture into fb0's slow
 * memory. On the Brick the frame after each blur came 13 to 55 ms late,
 * and games with room around them ran at 40 to 54 fps of 60. So:
 *
 *   cpuborder_keep   the host's call: a copy of what it handed (3 KB for
 *                    the blur) and nothing else
 *   cpuborder_panel  a CPU frame that paints the pages: the panel-size
 *                    copy, made once for each picture handed, the first
 *                    time one is asked for
 *   cpuborder_gpu    a frame with a Border and room around it goes to the
 *                    GPU, where the Border is one quad drawn where the
 *                    clear was, however often it moves
 *
 * One thread: the host's calls and the CPU frames are both the frame
 * loop's. Plain C, header only: test/cpuborder_test.c. */
#ifndef DIATOM_CPUBORDER_H
#define DIATOM_CPUBORDER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "diatom_port.h"

typedef struct {
	uint8_t  *src;           /* the host's picture as handed, BGRA */
	int       src_w, src_h;
	uint32_t *px;            /* the panel-size copy, made from src */
	int       px_w, px_h;
	bool      stale;         /* src handed since px was made */
	unsigned  made;          /* panel-size copies made, ever */
} cpuborder;

/* A picture is held: none is black */
static inline bool cpuborder_on(const cpuborder *b)
{
	return b->src != NULL;
}

/* The host's picture kept: copied, nothing made from it yet. NULL, or a
 * picture of no size, is none (black). False when there was no memory for
 * the copy, and the Border is none then too. */
static inline bool cpuborder_keep(cpuborder *b, const uint8_t *bgra, int w, int h)
{
	size_t n = bgra && w > 0 && h > 0 ? (size_t)w * (size_t)h * 4 : 0;

	b->stale = true;
	if (n && (!b->src || w != b->src_w || h != b->src_h)) {
		uint8_t *p = (uint8_t *)realloc(b->src, n);

		if (!p) {
			free(b->src);
			b->src = NULL;
			b->src_w = b->src_h = 0;
			return false;
		}
		b->src = p;
	}
	if (!n) {
		free(b->src);
		b->src = NULL;
		b->src_w = b->src_h = 0;
		return true;
	}
	memcpy(b->src, bgra, n);
	b->src_w = w;
	b->src_h = h;
	return true;
}

/* Whether a picture at `dst` leaves any of a `W` x `H` surface uncovered:
 * the Border shows only there (the host's border_room_now, the GPU's
 * draw_scene) */
static inline bool cpuborder_room(diatom_rect dst, int W, int H)
{
	return dst.x > 0 || dst.y > 0 || dst.x + dst.w < W || dst.y + dst.h < H;
}

/* A frame the GPU draws, for the Border: the picture at `dst` leaves room on
 * the `W` x `H` surface, and a Border is held to fill it. The room first: a
 * loading picture, which covers the panel, is presented from the host's
 * loading thread and never reads what the frame loop's thread keeps. */
static inline bool cpuborder_gpu(const cpuborder *b, diatom_rect dst, int W, int H)
{
	return cpuborder_room(dst, W, H) && cpuborder_on(b);
}

/* The panel-size copy: `W` x `H` pixels in the pages' format (red, green
 * and blue at their bit offsets, `opaque` or'ed in), the kept picture
 * stretched smoothly over the panel (bilinear: a small picture is soft by
 * being stretched, one of the panel's size is itself). Made when a picture
 * was handed since the last one made, else that one again. NULL for none
 * (black), or when there was no memory. */
static inline const uint32_t *cpuborder_panel(cpuborder *b, int W, int H, unsigned ro, unsigned go,
                                              unsigned bo, uint32_t opaque)
{
	const uint8_t *s = b->src;
	const int w = b->src_w, h = b->src_h;
	uint32_t *px;
	int x, y;

	if (!s || W <= 0 || H <= 0) {
		free(b->px);
		b->px = NULL;
		b->px_w = b->px_h = 0;
		b->stale = false;
		return NULL;
	}
	if (b->px && !b->stale && b->px_w == W && b->px_h == H) return b->px;
	px = b->px && b->px_w == W && b->px_h == H ? b->px : (uint32_t *)malloc((size_t)W * (size_t)H * sizeof *px);
	if (!px) return NULL;
	if (px != b->px) free(b->px);
	for (y = 0; y < H; y++) {
		/* The panel pixel's centre in the picture's pixels */
		const float fy = ((float)y + 0.5f) * (float)h / (float)H - 0.5f;
		const int y0 = fy < 0 ? 0 : (int)fy, y1 = y0 + 1 < h ? y0 + 1 : h - 1;
		const float ty = fy < 0 ? 0 : fy - (float)y0;

		for (x = 0; x < W; x++) {
			const float fx = ((float)x + 0.5f) * (float)w / (float)W - 0.5f;
			const int x0 = fx < 0 ? 0 : (int)fx, x1 = x0 + 1 < w ? x0 + 1 : w - 1;
			const float tx = fx < 0 ? 0 : fx - (float)x0;
			const uint8_t *a = s + ((size_t)y0 * w + x0) * 4, *bb = s + ((size_t)y0 * w + x1) * 4;
			const uint8_t *c = s + ((size_t)y1 * w + x0) * 4, *d = s + ((size_t)y1 * w + x1) * 4;
			unsigned ch[3];
			int k;

			for (k = 0; k < 3; k++) {
				const float top = a[k] + (bb[k] - a[k]) * tx, bot = c[k] + (d[k] - c[k]) * tx;

				ch[k] = (unsigned)(top + (bot - top) * ty + 0.5f);
			}
			px[(size_t)y * W + x] = (ch[2] << ro) | (ch[1] << go) | (ch[0] << bo) | opaque;
		}
	}
	b->px = px;
	b->px_w = W;
	b->px_h = H;
	b->stale = false;
	b->made++;
	return px;
}

#endif
