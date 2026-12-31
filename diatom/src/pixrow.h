/* SPDX-License-Identifier: GPL-3.0-only */
/* One row of a game's frame as a 24-bit BMP's (blue, green, red), and one of
 * the GPU's (red, green, blue, alpha) as XRGB8888's.
 *
 * A row at a time, and on an ARM core sixteen pixels at a time: MENU over a
 * game waits for this picture (menu_pause), and pixel by pixel a 640x480
 * frame took longer than the menu's own first frame does. The bytes are the
 * same either way (test/pixrow_test.c holds the two against each other):
 * RGB565's five and six bits spread over 0 to 255 by v * 255 / 31 and / 63,
 * rounded down, as every preview on a card already has them. */
#ifndef DIATOM_PIXROW_H
#define DIATOM_PIXROW_H

#include <stddef.h>
#include <stdint.h>

#if defined(__aarch64__)
#include <arm_neon.h>
#endif

static inline void pixrow_bgr_565_one(uint8_t *o, uint16_t v)
{
	o[2] = (uint8_t)(((v >> 11) & 0x1f) * 255 / 31);
	o[1] = (uint8_t)(((v >>  5) & 0x3f) * 255 / 63);
	o[0] = (uint8_t)(( v        & 0x1f) * 255 / 31);
}

static inline void pixrow_bgr_8888_one(uint8_t *o, uint32_t v)
{
	o[2] = (uint8_t)(v >> 16);
	o[1] = (uint8_t)(v >> 8);
	o[0] = (uint8_t)v;
}

static inline void pixrow_bgr_565(uint8_t *o, const uint16_t *s, int w)
{
	int x = 0;

#if defined(__aarch64__)
	uint8_t five[32], six[64];
	uint8x16x2_t t5;
	uint8x16x4_t t6;
	int i;

	for (i = 0; i < 32; i++) five[i] = (uint8_t)(i * 255 / 31);
	for (i = 0; i < 64; i++) six[i] = (uint8_t)(i * 255 / 63);
	t5 = vld1q_u8_x2(five);
	t6 = vld1q_u8_x4(six);
	for (; x + 16 <= w; x += 16, o += 48) {
		const uint16x8_t a = vld1q_u16(s + x), b = vld1q_u16(s + x + 8);
		const uint8x16_t m5 = vdupq_n_u8(0x1f), m6 = vdupq_n_u8(0x3f);
		uint8x16x3_t p;

		p.val[2] = vqtbl2q_u8(t5, vcombine_u8(vshrn_n_u16(a, 8), vshrn_n_u16(b, 8)) >> 3);
		p.val[1] = vqtbl4q_u8(t6, vandq_u8(vcombine_u8(vshrn_n_u16(a, 5), vshrn_n_u16(b, 5)), m6));
		p.val[0] = vqtbl2q_u8(t5, vandq_u8(vcombine_u8(vmovn_u16(a), vmovn_u16(b)), m5));
		vst3q_u8(o, p);
	}
#endif
	for (; x < w; x++, o += 3) pixrow_bgr_565_one(o, s[x]);
}

static inline void pixrow_bgr_8888(uint8_t *o, const uint32_t *s, int w)
{
	int x = 0;

#if defined(__aarch64__)
	for (; x + 16 <= w; x += 16, o += 48) {
		const uint8x16x4_t v = vld4q_u8((const uint8_t *)(s + x));      /* blue first in memory */
		const uint8x16x3_t p = { { v.val[0], v.val[1], v.val[2] } };

		vst3q_u8(o, p);
	}
#endif
	for (; x < w; x++, o += 3) pixrow_bgr_8888_one(o, s[x]);
}

/* RGBA bytes to 0x00RRGGBB */
static inline void pixrow_8888_rgba(uint32_t *o, const uint8_t *s, int w)
{
	int x = 0;

#if defined(__aarch64__)
	for (; x + 16 <= w; x += 16) {
		const uint8x16x4_t v = vld4q_u8(s + x * 4);
		const uint8x16x4_t p = { { v.val[2], v.val[1], v.val[0], vdupq_n_u8(0) } };

		vst4q_u8((uint8_t *)(o + x), p);
	}
#endif
	for (; x < w; x++)
		o[x] = (uint32_t)s[x * 4] << 16 | (uint32_t)s[x * 4 + 1] << 8 | s[x * 4 + 2];
}

#endif
