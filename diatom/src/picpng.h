/* SPDX-License-Identifier: GPL-3.0-only OR MPL-2.0 */
/* Vendored from ZyperOS src/picpng.h, which is where it is changed: a state's picture is named and
 * written by the same rule in the launcher and in Diatom. Copy it back here whole;
 * tools/check-copies.py compares. */
#ifndef ZYPEROS_PICPNG_H
#define ZYPEROS_PICPNG_H

/* A frame as a PNG, in memory: 8-bit RGB, every row's filter none, zlib's
 * level 6. Diatom's screenshots and quick saves, the launcher's save slots and
 * a port's are all written by it. A state's picture is a small frame of flat
 * color: 59 of them from a card went from 10.2 MB as BMP to 0.7 MB. */

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static inline void png_u32(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}

/* A chunk at out: its length, type, data and CRC; the new end */
static inline uint8_t *png_chunk(uint8_t *out, const char *type, const uint8_t *data, uint32_t n)
{
	png_u32(out, n);
	memcpy(out + 4, type, 4);
	if (n) memcpy(out + 8, data, n);
	png_u32(out + 8 + n, (uint32_t)crc32(0L, out + 4, 4 + n));
	return out + 12 + n;
}

/* A chunk beside the picture's own, as a clip has its game and its tape in
 * one: `early` right after the header, or last */
typedef struct { const char *type; const uint8_t *p; uint32_t n; int early; } png_more;

/* `w` x `h` pixels, the top row first, `pitch` bytes a row, `bpp` bytes a
 * pixel (2: RGB565, 4: XRGB8888), and `nmore` chunks more; malloc'd, NULL
 * when it could not be */
static inline uint8_t *pic_png_more(const void *px, int w, int h, size_t pitch, int bpp, const png_more *more, int nmore, size_t *len)
{
	static const uint8_t SIG[8] = { 137, 'P', 'N', 'G', 13, 10, 26, 10 };
	const size_t row = (size_t)w * 3 + 1, raw_n = row * (size_t)h;
	uint8_t *raw, *out, *o, ihdr[13];
	size_t extra = 0;
	uLongf zn;
	int x, y, i;

	*len = 0;
	for (i = 0; i < nmore; i++) extra += 12 + (size_t)more[i].n;
	if (!px || w <= 0 || h <= 0 || !(raw = malloc(raw_n))) return NULL;
	for (y = 0; y < h; y++) {
		uint8_t *r = raw + (size_t)y * row;
		const uint8_t *src = (const uint8_t *)px + (size_t)y * pitch;

		r[0] = 0;
		for (x = 0; x < w; x++) {
			uint8_t *d = r + 1 + x * 3;

			if (bpp == 2) {
				unsigned v = ((const uint16_t *)src)[x];

				d[0] = (uint8_t)(((v >> 11) & 0x1f) * 255 / 31);
				d[1] = (uint8_t)(((v >> 5) & 0x3f) * 255 / 63);
				d[2] = (uint8_t)((v & 0x1f) * 255 / 31);
			} else {
				uint32_t v = ((const uint32_t *)src)[x];

				d[0] = (uint8_t)(v >> 16); d[1] = (uint8_t)(v >> 8); d[2] = (uint8_t)v;
			}
		}
	}
	zn = compressBound((uLong)raw_n);
	if (!(out = malloc(8 + 25 + 12 + zn + 12 + extra))) { free(raw); return NULL; }
	memcpy(out, SIG, 8);
	png_u32(ihdr, (uint32_t)w);
	png_u32(ihdr + 4, (uint32_t)h);
	ihdr[8] = 8; ihdr[9] = 2; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;   /* 8-bit RGB */
	o = png_chunk(out + 8, "IHDR", ihdr, 13);
	for (i = 0; i < nmore; i++) if (more[i].early) o = png_chunk(o, more[i].type, more[i].p, more[i].n);
	if (compress2(o + 8, &zn, raw, (uLong)raw_n, 6) != Z_OK) { free(raw); free(out); return NULL; }
	free(raw);
	/* the IDAT written in place: its data is already at o + 8 */
	png_u32(o, (uint32_t)zn);
	memcpy(o + 4, "IDAT", 4);
	png_u32(o + 8 + zn, (uint32_t)crc32(0L, o + 4, (uInt)(4 + zn)));
	o += 12 + zn;
	for (i = 0; i < nmore; i++) if (!more[i].early) o = png_chunk(o, more[i].type, more[i].p, more[i].n);
	o = png_chunk(o, "IEND", NULL, 0);
	*len = (size_t)(o - out);
	return out;
}

static inline uint8_t *pic_png(const void *px, int w, int h, size_t pitch, int bpp, size_t *len)
{
	return pic_png_more(px, w, h, pitch, bpp, NULL, 0, len);
}

#endif
