/* SPDX-License-Identifier: GPL-3.0-only */
/* check-coverturn: the JPEG made from a film's own frame has the shape and
 * corners FFmpeg shows for it, however the phone was held. The height is
 * bounded after the turn, with the pixels' shape accounted for first.
 *
 *     coverturn-check FILM WIDTH HEIGHT PNG ...
 *     coverturn-check carried FILM PICTURE
 *
 * mk/checks/check-coverturn.mk makes the films and FFmpeg's pictures of
 * them. A picture carried by the film comes out byte for byte. */
#include "../src/mp4d/cover.h"

#include <SDL_image.h>
#include <libavutil/log.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(ok, ...) do { const bool k_ = (ok); printf("%s ", k_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); putchar('\n'); fails += !k_; } while (0)

static SDL_Surface *read_rgb(const char *path)
{
	SDL_Surface *raw = IMG_Load(path), *s;

	if (!raw) return NULL;
	s = SDL_ConvertSurfaceFormat(raw, SDL_PIXELFORMAT_RGB24, 0);
	SDL_FreeSurface(raw);
	return s;
}

static const Uint8 *corner(const SDL_Surface *s, int i)
{
	const int x = s->w * (i % 2 ? 3 : 1) / 4, y = s->h * (i / 2 ? 3 : 1) / 4;

	return (const Uint8 *)s->pixels + y * s->pitch + x * 3;
}

static void one(const char *film, int w, int h, const char *png)
{
	char base[1024], out[1100];
	const char *name = strrchr(film, '/') ? strrchr(film, '/') + 1 : film;
	SDL_Surface *s = NULL, *want = read_rgb(png);
	int got, right = 0;

	if (!want) exit(2);
	snprintf(base, sizeof base, "%s.cover", film);
	got = cover_extract(film, base, out, sizeof out);
	CHECK(got == 1, "%s: a cover written", name);
	if (got == 1) s = read_rgb(out);
	CHECK(s != NULL, "%s: the cover decodes", name);
	if (s) {
		CHECK(s->w == w && s->h == h, "%s: %dx%d, wanted %dx%d", name, s->w, s->h, w, h);
		CHECK(s->h <= 480, "%s: at most 480 high after the turn", name);
		for (int i = 0; i < 4; i++) {
			const Uint8 *a = corner(s, i), *b = corner(want, i);

			right += abs(a[0] - b[0]) < 40 && abs(a[1] - b[1]) < 40 && abs(a[2] - b[2]) < 40;
		}
		CHECK(right == 4, "%s: upright, as FFmpeg turns it (%d of 4 corners)", name, right);
	}
	SDL_FreeSurface(s);
	SDL_FreeSurface(want);
}

static void carried(const char *film, const char *picture)
{
	char base[1024], out[1100];
	FILE *f, *g;
	bool same;
	int a, b;

	snprintf(base, sizeof base, "%s.cover", film);
	CHECK(cover_extract(film, base, out, sizeof out) == 1, "%s: its carried picture written", film);
	f = fopen(out, "rb");
	g = fopen(picture, "rb");
	same = f && g;
	while (same) {
		a = fgetc(f);
		b = fgetc(g);
		if (a != b) same = false;
		if (a == EOF || b == EOF) break;
	}
	if (f && ferror(f)) same = false;
	if (g && ferror(g)) same = false;
	CHECK(same, "%s: its carried picture stays byte for byte", film);
	if (f) fclose(f);
	if (g) fclose(g);
}

int main(int argc, char **argv)
{
	setvbuf(stdout, NULL, _IOLBF, 0);
	av_log_set_level(AV_LOG_QUIET);
	if (argc == 4 && !strcmp(argv[1], "carried")) carried(argv[2], argv[3]);
	else {
		if (argc < 5 || (argc - 1) % 4) return 2;
		for (int i = 1; i + 3 < argc; i += 4) one(argv[i], atoi(argv[i + 1]), atoi(argv[i + 2]), argv[i + 3]);
	}
	if (fails) { printf("check-coverturn: %d wrong\n", fails); return 1; }
	printf("ok: a film's cover is upright, and its own art stays as it is\n");
	return 0;
}
