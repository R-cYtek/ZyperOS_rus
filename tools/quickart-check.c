/* SPDX-License-Identifier: GPL-3.0-only */
/* The color drawings of Quick Settings (src/quickart.h).
 *
 *   make check-quickart */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/ds/layout.h"
#include "../src/quickart.h"

static int checks, fails;

static void ck(bool ok, const char *what, const char *name, int n)
{
	checks++;
	if (ok) return;
	fails++;
	printf("  FAIL %s: %s (%d)\n", name, what, n);
}

/* The step a level's drawing is, from its name */
static int step_of(int art)
{
	const quickart *q = quickart_get(art);

	return q ? atoi(strrchr(q->name, '-') + 1) : -1;
}

static void level(const char *name, int top, int max)
{
	int l, was = -1;

	for (l = 0; l <= max; l++) {
		const int s = step_of(quickart_level(name, l, max, false, false));

		ck((s == 0) == (l == 0), "the first step at 0 and only there", name, l);
		ck((s == top) == (l == max), "the last step at the top and only there", name, l);
		ck(s >= was, "a step back", name, l);
		/* as many levels as steps, or more: none is passed over */
		if (max >= top) ck(s <= was + 1, "a step passed over", name, l);
		was = s;
	}
}

int main(void)
{
	static const float SCALES[] = { 640.0f / 1024, 720.0f / 1056, 1280.0f / 1624, 1024.0f / 1368, 1.0f, 2.0f };
	const ds_rgb none = { 0, 0, 0 }, wave = { 0xbe, 0xf2, 0x3c };
	int i, x, y;
	size_t k;

	for (i = 0; i < quickart_count(); i++) {
		const quickart *q = quickart_get(i);

		ck(quickart_at(q->name) == i, "found by its name", q->name, i);
		ck(q->w > 0 && q->w <= 20 && q->h > 0 && q->h <= 20, "20 cells a side at most", q->name, q->w);
		for (y = 0; y < q->h; y++) {
			ck((int)strlen(q->rows[y]) == q->w, "a row's cells", q->name, y);
			for (x = 0; q->rows[y][x]; x++) {
				const char c = q->rows[y][x];
				const uint32_t plain = quickart_cell(c, QUICKART_COLOR, none);
				const uint32_t gray = quickart_cell(c, QUICKART_GRAY, none), lit = quickart_cell(c, QUICKART_LIT, none);
				const int r = lit >> 16 & 0xff, g = lit >> 8 & 0xff, b = lit & 0xff;

				ck((c == '.') == !plain && !plain == !gray && !plain == !lit, "a cell with no color", q->name, y);
				ck((gray >> 16 & 0xff) == (gray >> 8 & 0xff) && (gray >> 8 & 0xff) - (gray & 0xff) <= 8,
				   "off, a cell that is not gray", q->name, y);
				ck(!(g > 120 && g > r && g - b > 80), "lime under the cursor", q->name, y);
			}
		}
		for (k = 0; k < sizeof SCALES / sizeof SCALES[0]; k++) {
			const int n = q->w > q->h ? q->w : q->h, px = quickart_px(n, DS_QUICK_ART, SCALES[k]);

			ck(px >= 1 && (float)(px * n) <= DS_QUICK_ART * SCALES[k] + 0.5f, "out of its box", q->name, px);
		}
	}
	ck(quickart_px(20, DS_QUICK_ART, 1.0f) == 4, "4 pixels a cell on a 1024 x 768 panel", "size", 0);
	for (i = 1; i <= 20; i++) {
		level("sun", 5, i);
		level("speaker", 7, i);
		level("game-speaker", 4, i);
	}
	ck(quickart_level("speaker", 9, 20, true, false) == quickart_at("speaker-off"), "muted", "speaker", 9);
	ck(quickart_level("speaker", 20, 20, false, true) == quickart_at("speaker-boost"), "boost", "speaker", 20);
	ck(quickart_level("sun", 11, 11, false, true) == quickart_at("sun-boost"), "boost", "sun", 11);
	ck(quickart_level("night", 1, 2, false, false) == -1, "no level", "night", 1);
	ck(quickart_cell('8', QUICKART_COLOR, wave) == 0xffbef23cu, "the waves in the color they were given", "speaker", 0);
	for (i = 0; i < 8; i++) {
		const quickart *q = quickart_get(quickart_switch(i & 1, i & 2, i & 4));

		ck(q && q->w == 15 && q->h == 9, "15 cells by 9", "switch", i);
		/* its key at the right for on, at the left for off */
		ck(q && strchr(q->rows[2], 'W') && (strchr(q->rows[2], 'W') - q->rows[2] > 7) == (i & 1), "its key's side", "switch", i);
	}
	ck(quickart_switch(false, true, true) == quickart_at("switch-off"), "off under the cursor in dark", "switch", 0);
	/* the five lime letters and their creams, as the approved picture has them */
	{
		static const struct { char c; uint32_t to; } CREAM[] = {
			{ 'l', 0xfff5f4ee }, { '3', 0xffffffff }, { 'F', 0xffffffff }, { '4', 0xffc9c7bc }, { '8', 0xff8f8d84 },
			{ '7', 0xff3f5212 }, { 'P', 0xff26330a }, { '1', 0xffc9c7bc },
		};

		for (k = 0; k < sizeof CREAM / sizeof CREAM[0]; k++)
			ck(quickart_cell(CREAM[k].c, QUICKART_LIT, wave) == CREAM[k].to, "its color under the cursor", "letter",
			   CREAM[k].c);
	}
	printf("quickart: %d checks, %d failed\n", checks, fails);
	return fails ? 1 : 0;
}
