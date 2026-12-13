/* SPDX-License-Identifier: GPL-3.0-only */
/* The Border on the Brick's CPU path (port/cpuborder.h): what the host hands
 * is kept, and the panel-size copy is made only when a CPU frame paints the
 * pages, once for each picture; a frame with a Border and room around it is
 * the GPU's.
 *
 * The Blur hands a new 32x24 picture every sixth frame. When each one was
 * stretched to the panel as it came (1.1.1), the Brick's games with room
 * around them lost a refresh or more at every blur: 40 to 54 fps of 60, the
 * sound broken up. This fails if a picture handed makes the panel-size copy
 * again, if a paint makes it again with nothing new handed, if the copy is
 * not the picture stretched, or if a bordered frame with room is not the
 * GPU's. Offline: the header alone. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpuborder.h"

static int g_fail, g_pass;

static void ck(int cond, const char *what)
{
	if (cond) {
		g_pass++;
		return;
	}
	g_fail++;
	printf("  FAIL %s\n", what);
}

/* The Brick's panel, and its pages' pixels: XRGB, alpha set */
#define W 1024
#define H 768
#define RO 16
#define GO 8
#define BO 0
#define OPAQUE 0xff000000u

static uint32_t pack(unsigned r, unsigned g, unsigned b)
{
	return (r << RO) | (g << GO) | (b << BO) | OPAQUE;
}

int main(void)
{
	static uint8_t blur[32 * 24 * 4];
	cpuborder b;
	const uint32_t *px, *again;
	diatom_rect letterbox = { 112, 24, 800, 720 }, full = { 0, 0, W, H };
	diatom_rect zoomed = { -64, -48, W + 128, H + 96 }, side = { 10, 0, 1003, 768 };
	int i, x, y, ok;

	memset(&b, 0, sizeof b);

	/* None held: black, and every frame the CPU's as before */
	ck(!cpuborder_on(&b), "nothing held at first");
	ck(cpuborder_panel(&b, W, H, RO, GO, BO, OPAQUE) == NULL, "no picture: no copy, black");
	ck(!cpuborder_gpu(&b, letterbox, W, H), "no Border: a letterboxed frame stays the CPU's");

	/* A minute of the Blur at 10 a second, nothing painted: kept, never
	 * made into the panel-size copy */
	for (i = 0; i < 600; i++) {
		memset(blur, i & 0xff, sizeof blur);
		ck(cpuborder_keep(&b, blur, 32, 24), "a blur kept");
	}
	ck(cpuborder_on(&b), "a Border held");
	ck(b.made == 0, "600 blurs handed: no panel-size copy made at any of them");

	/* Its frames with room are the GPU's; covering the panel, the CPU's */
	ck(cpuborder_gpu(&b, letterbox, W, H), "a Border and a letterbox: the GPU's frame");
	ck(cpuborder_gpu(&b, side, W, H), "a Border and 10 px each side: the GPU's frame");
	ck(!cpuborder_gpu(&b, full, W, H), "a Border, the panel covered: the CPU's frame");
	ck(!cpuborder_gpu(&b, zoomed, W, H), "a Border, a zoom past the panel's edges: the CPU's frame");
	ck(!cpuborder_room(full, W, H) && cpuborder_room(letterbox, W, H), "room: only where the panel shows");

	/* A paint: made once, the last picture handed, and once only */
	px = cpuborder_panel(&b, W, H, RO, GO, BO, OPAQUE);
	ck(px != NULL, "a paint: the panel-size copy");
	ck(b.made == 1, "made once at the paint");
	if (px) {
		const unsigned v = (unsigned)(599 & 0xff);   /* the last blur's bytes */

		for (ok = 1, i = 0; i < W * H; i++)
			if (px[i] != pack(v, v, v)) ok = 0;
		ck(ok, "the copy is the last picture handed, every pixel");
	}
	again = cpuborder_panel(&b, W, H, RO, GO, BO, OPAQUE);
	ck(again == px && b.made == 1, "painted again, nothing new handed: the same copy, not made again");

	/* Another minute, then one paint: one copy, not 600 */
	for (i = 0; i < 600; i++) {
		memset(blur, 0x40, sizeof blur);
		cpuborder_keep(&b, blur, 32, 24);
	}
	ck(b.made == 1, "600 more blurs handed: still nothing made");
	px = cpuborder_panel(&b, W, H, RO, GO, BO, OPAQUE);
	ck(b.made == 2, "one paint after them: one copy made");
	ck(px && px[0] == pack(0x40, 0x40, 0x40) && px[W * H - 1] == pack(0x40, 0x40, 0x40),
	   "and it is the newest picture");

	/* Stretched smoothly: a 2x2 picture's corners at the panel's corners,
	 * channels where the pages keep them, and in between a blend */
	{
		static const uint8_t four[2 * 2 * 4] = {
			/* B, G, R, A: blue, green / red, white */
			255, 0, 0, 0,   0, 255, 0, 0,
			0, 0, 255, 0,   255, 255, 255, 0,
		};

		cpuborder_keep(&b, four, 2, 2);
		px = cpuborder_panel(&b, W, H, RO, GO, BO, OPAQUE);
		ck(px && px[0] == pack(0, 0, 255), "top left: the picture's top left (blue), opaque");
		ck(px && px[W - 1] == pack(0, 255, 0), "top right: green");
		ck(px && px[(size_t)(H - 1) * W] == pack(255, 0, 0), "bottom left: red");
		ck(px && px[(size_t)H * W - 1] == pack(255, 255, 255), "bottom right: white");
		if (px) {
			uint32_t m = px[(size_t)(H / 2) * W + W / 2];
			unsigned r = (m >> RO) & 255, g = (m >> GO) & 255, bl = (m >> BO) & 255;

			ck(r > 64 && r < 192 && g > 64 && g < 192 && bl > 64 && bl < 192,
			   "the middle: a blend of all four, not one of them");
		}
		for (ok = 1, y = 0; y < H && px; y += 97)
			for (x = 0; x < W; x += 61)
				if ((px[(size_t)y * W + x] & OPAQUE) != OPAQUE) ok = 0;
		ck(ok, "every pixel opaque, whatever the picture's alpha");
	}

	/* Black again: nothing held, the copy let go */
	ck(cpuborder_keep(&b, NULL, 0, 0), "black again");
	ck(!cpuborder_on(&b) && cpuborder_panel(&b, W, H, RO, GO, BO, OPAQUE) == NULL && b.px == NULL,
	   "black: no copy, none kept");
	ck(!cpuborder_gpu(&b, letterbox, W, H), "black: a letterboxed frame is the CPU's again");

	printf("cpuborder: %d passed, %d failed\n", g_pass, g_fail);
	return g_fail ? 1 : 0;
}
