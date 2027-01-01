/* A clip's file (src/clipfile.h) with the picture's writer (src/png.h): what
 * is put in comes out, the picture is a whole PNG, and a file cut short or
 * spoilt anywhere is refused, with nothing read past it (address sanitizer).
 * With a path, one is left there for a program that reads pictures. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "clipfile.h"
#include "png.h"

static int g_fail, g_pass;

static void ck(int cond, const char *what)
{
	if (cond) { g_pass++; return; }
	g_fail++;
	printf("  FAIL %s\n", what);
}

static void put(const char *path, const uint8_t *p, size_t n)
{
	FILE *f = fopen(path, "wb");

	if (!f || fwrite(p, 1, n, f) != n) { printf("  FAIL no %s\n", path); exit(1); }
	fclose(f);
}

int main(int argc, char **argv)
{
	enum { W = 160, H = 144, N = 200000 };
	static uint16_t px[W * H];
	const char *path = argc > 1 ? argv[1] : "build/desktop/clipfile-test.clip";
	uint8_t *tape = malloc(N), *packed, *file, *back, *again;
	size_t packed_n = 0, n = 0, back_n = 0, again_n = 0, i;
	char meta[CLIP_META_MOST] = "", got[CLIP_META_MOST], v[64], big[CLIP_META_MOST + 8];
	int bad = 0;

	srand(3);
	for (i = 0; i < N; i++) tape[i] = (uint8_t)(i % 97 ? i / 512 : (size_t)rand());
	for (i = 0; i < W * H; i++) px[i] = (uint16_t)(i * 7);
	ck(clip_say(meta, sizeof meta, "v", "1") && clip_say(meta, sizeof meta, "rom", "GB/Tetris = 1.gb") &&
	   clip_say(meta, sizeof meta, "name", "x") && clip_say(meta, sizeof meta, "name", "The Long One"), "its lines are set");
	ck(clip_said(meta, "rom", v, sizeof v) && !strcmp(v, "GB/Tetris = 1.gb"), "a value with = in it");
	ck(clip_said(meta, "name", v, sizeof v) && !strcmp(v, "The Long One"), "set again, it is the new one");
	ck(!clip_said(meta, "ro", v, sizeof v) && !v[0] && !clip_said(meta, "nam", v, sizeof v), "a part of a key is none");
	memset(big, 'a', sizeof big - 1);
	big[sizeof big - 1] = 0;
	ck(!clip_say(meta, sizeof meta, "big", big) && clip_said(meta, "name", v, sizeof v), "no room: said, the rest as it was");
	ck(clip_say(meta, sizeof meta, "name", "") && !clip_said(meta, "name", v, sizeof v), "taken out");

	packed = clip_packed(tape, N, &packed_n);
	ck(packed && packed_n < N, "the tape packs");
	{
		const png_more more[2] = {
			{ "zyMt", (const uint8_t *)meta, (uint32_t)strlen(meta), 1 }, { "zyRw", packed, (uint32_t)packed_n, 0 }
		};

		file = png_encode((const uint8_t *)px, W, H, 2, more, 2, &n);
	}
	ck(file && n > packed_n && !memcmp(file, "\x89PNG\r\n\x1a\n", 8), "it is a PNG");
	put(path, file, n);
	ck(clip_meta(path, got, sizeof got) && !strcmp(got, meta), "it says what it is of");
	back = clip_tape(path, got, sizeof got, &back_n);
	ck(back && back_n == N && !memcmp(back, tape, N) && !strcmp(got, meta), "and its tape is the one put in");
	free(back);

	/* A name given to it, and nothing else of it changed */
	(void)clip_say(meta, sizeof meta, "name", "Jump \xc3\xa9");
	again = clip_resaid(path, meta, &again_n);
	ck(again != NULL, "said anew");
	if (again) put(path, again, again_n);
	back = clip_tape(path, got, sizeof got, &back_n);
	ck(back && back_n == N && !memcmp(back, tape, N) && clip_said(got, "name", v, sizeof v) && !strcmp(v, "Jump \xc3\xa9"),
	   "its new name, and the same tape");
	free(back);

	/* Cut short anywhere, or one byte of it spoilt */
	for (i = 0; again && i < 400; i++) {
		const size_t cut = i < 60 ? i : (size_t)rand() % again_n;

		put(path, again, cut);
		(void)clip_meta(path, got, sizeof got);
		back = clip_tape(path, got, sizeof got, &back_n);
		bad += back != NULL;
		free(back);
	}
	ck(!bad, "cut short, it is refused");
	for (bad = 0, i = 0; again && i < 400; i++) {
		const size_t at = (size_t)rand() % again_n;
		const uint8_t was = again[at];

		again[at] ^= (uint8_t)(1 + rand() % 255);
		put(path, again, again_n);
		(void)clip_meta(path, got, sizeof got);
		back = clip_tape(path, got, sizeof got, &back_n);
		bad += back && (back_n != N || memcmp(back, tape, N));
		free(back);
		again[at] = was;
	}
	ck(!bad, "spoilt, no other tape comes out of it");
	{
		uint8_t *plain = png_encode((const uint8_t *)px, W, H, 2, NULL, 0, &back_n);

		put(path, plain, back_n);
		ck(!clip_meta(path, got, sizeof got) && !clip_tape(path, got, sizeof got, &back_n), "a screenshot is no clip");
		free(plain);
	}
	put(path, file, n);
	free(tape);
	free(packed);
	free(file);
	free(again);
	printf("clipfile: %d passed, %d failed\n", g_pass, g_fail);
	return g_fail != 0;
}
