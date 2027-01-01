/* SPDX-License-Identifier: GPL-3.0-only OR MPL-2.0 */
/* Vendored from ZyperOS src/pixel2speaker.h, where the table is changed. */
#ifndef ZYPEROS_PIXEL2SPEAKER_H
#define ZYPEROS_PIXEL2SPEAKER_H

/* A missing jack reading never selects the louder speaker curve. */
static inline int pixel2_headphone_gain(int state) { return state != 0; }

/* Pixel 2 speaker only. Keep the two quiet steps and both ends. Use more
 * of the register range below the midpoint and smaller steps near the top. */
static inline int pixel2_speaker_raw(int level)
{
	static const unsigned char raw[21] = {
		0, 163, 168, 174, 181, 188, 195, 202, 208, 214, 220,
		225, 230, 234, 238, 241, 244, 247, 250, 253, 255
	};
	return raw[level < 0 ? 0 : level > 20 ? 20 : level];
}

/* Read the nearest audible step after handover. Preserve the old cut
 * below the first step. A midpoint rounds to the quieter of the two. */
static inline int pixel2_speaker_level(int raw)
{
	if (raw <= 160) return 0;
	for (int i = 1; i < 20; i++) {
		if (raw <= (pixel2_speaker_raw(i) + pixel2_speaker_raw(i + 1)) / 2)
			return i;
	}
	return 20;
}

#endif
