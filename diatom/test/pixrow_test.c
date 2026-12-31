/* A preview's rows (src/pixrow.h): every RGB565 value and every byte of an
 * XRGB8888 pixel, at every width around the sixteen taken at a time, against
 * the pixel-by-pixel rule each preview on a card was written with; the GPU's
 * bytes as XRGB8888; and nothing past the row. Offline: the header alone. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pixrow.h"

static int g_fail, g_pass;

static void ck(int cond, const char *what)
{
	if (cond) { g_pass++; return; }
	g_fail++;
	printf("  FAIL %s\n", what);
}

/* The rule, written out once more */
static void rule(uint8_t *o, unsigned v, int is565)
{
	o[2] = is565 ? (uint8_t)(((v >> 11) & 0x1f) * 255 / 31) : (uint8_t)(v >> 16);
	o[1] = is565 ? (uint8_t)(((v >>  5) & 0x3f) * 255 / 63) : (uint8_t)(v >> 8);
	o[0] = is565 ? (uint8_t)(( v        & 0x1f) * 255 / 31) : (uint8_t)v;
}

int main(void)
{
	enum { N = 65536 };
	static uint16_t s16[N];
	static uint32_t s32[N];
	static uint8_t got[N * 3 + 8], want[N * 3];
	unsigned r = 1;
	int i, w, ok;

	for (i = 0; i < N; i++) {
		s16[i] = (uint16_t)i;
		r = r * 1103515245u + 12345u;
		s32[i] = r ^ (r << 13);
	}
	pixrow_bgr_565(got, s16, N);
	for (i = 0; i < N; i++) rule(want + i * 3, s16[i], 1);
	ck(!memcmp(got, want, sizeof want), "every RGB565 value");
	pixrow_bgr_8888(got, s32, N);
	for (i = 0; i < N; i++) rule(want + i * 3, s32[i], 0);
	ck(!memcmp(got, want, sizeof want), "XRGB8888 pixels");

	for (ok = 1, w = 0; w <= 70; w++) {
		/* From an odd pixel, as a cropped frame's row can begin */
		memset(got, 0xa5, sizeof got);
		pixrow_bgr_565(got, s16 + 4097, w);
		for (i = 0; i < w; i++) rule(want + i * 3, s16[4097 + i], 1);
		ok &= !memcmp(got, want, (size_t)w * 3) && got[w * 3] == 0xa5 && got[w * 3 + 7] == 0xa5;
		memset(got, 0xa5, sizeof got);
		pixrow_bgr_8888(got, s32 + 1, w);
		for (i = 0; i < w; i++) rule(want + i * 3, s32[1 + i], 0);
		ok &= !memcmp(got, want, (size_t)w * 3) && got[w * 3] == 0xa5 && got[w * 3 + 7] == 0xa5;
	}
	ck(ok, "widths 0 to 70, and nothing past the row");

	for (ok = 1, w = 0; w <= 70; w++) {
		static uint32_t out[80];
		const uint8_t *in = (const uint8_t *)s32 + 4;

		memset(out, 0xa5, sizeof out);
		pixrow_8888_rgba(out, in, w);
		for (i = 0; i < w; i++)
			ok &= out[i] == ((uint32_t)in[i * 4] << 16 | (uint32_t)in[i * 4 + 1] << 8 | in[i * 4 + 2]);
		ok &= out[w] == 0xa5a5a5a5u;
	}
	ck(ok, "the GPU's bytes as XRGB8888");

	printf("pixrow-test: %d checks, %d failed\n", g_pass + g_fail, g_fail);
	return g_fail != 0;
}
