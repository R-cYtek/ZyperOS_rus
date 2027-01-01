/* SPDX-License-Identifier: GPL-3.0-only */
/* A save state's picture (src/picname.h, src/picpng.h, src/picwrite.h): the
 * file that is shown with a .png, a .bmp of before or both; a new one taking
 * the old one's place, and never a good one lost to a write that fails; and
 * the PNG the same pixels as the frame, from both of a core's formats.
 *
 *     make check-statepic */
#include <errno.h>
#include <time.h>
#include <unistd.h>

/* A card that does not write out a rename: once the file named here is there,
 * no fsync works (src/safemove.h, SAFEMOVE_UNSYNCED) */
static const char *stuck;
static int card_fsync(int fd)
{
	if (!stuck || access(stuck, F_OK)) return fsync(fd);
	errno = EIO;
	return -1;
}
#define SAFEMOVE_FSYNC(fd) card_fsync(fd)

#include "picwrite.h"

static int fails;
static void ck(bool ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) fails++;
}

static char dir[] = "/tmp/zyperos-statepic-XXXXXX";
static const char *in(const char *name)
{
	static char b[8][300];
	static int n;

	n = (n + 1) % 8;
	snprintf(b[n], sizeof b[n], "%s/%s", dir, name);
	return b[n];
}

static void put(const char *name, const char *text, long at)
{
	const struct timespec t[2] = { { .tv_sec = at }, { .tv_sec = at } };
	FILE *f = fopen(in(name), "wb");

	fputs(text, f);
	fclose(f);
	utimensat(AT_FDCWD, in(name), t, 0);
}

static bool there(const char *name) { return access(in(name), F_OK) == 0; }

static bool finds(const char *png, const char *want)
{
	char at[600];
	const bool has = pic_find(in(png), at, sizeof at);

	return has == (want != NULL) && !strcmp(at, in(want ? want : png));
}

static void which(void)
{
	printf("the picture that is shown:\n");
	ck(finds("a.1.png", NULL), "none: its name is the .png, and there is none");
	put("a.1.state", "state", 1000);
	put("a.1.bmp", "old", 1000);
	ck(finds("a.1.png", "a.1.bmp"), "a card from before: its .bmp");
	put("a.1.png", "new", 1001);
	ck(finds("a.1.png", "a.1.bmp"), "both, the .bmp the state's own: a handheld from before saved last");
	put("a.1.state", "state", 5000);
	put("a.1.png", "new", 5001);
	ck(finds("a.1.png", "a.1.png"), "both, the .png the state's own");
	put("a.1.bmp", "old", 9000);
	ck(finds("a.1.png", "a.1.png"), "a .bmp of a later time than the state's is not nearer for it");
	put("a.1.bmp", "old", 5001);
	ck(finds("a.1.png", "a.1.png"), "both of one time: the .png");
	put("a.1.png", "", 5000);
	ck(finds("a.1.png", "a.1.bmp"), "an empty .png is no picture");
	put("a.card.png", "new", 10);
	put("a.card.bmp", "old", 9000);
	ck(finds("a.card.png", "a.card.png"), "a card frame, which has no state: the .png");
}

/* The PNG `f` read back: every chunk's CRC, its size, and its pixels */
static bool same(const uint8_t *f, size_t n, const uint32_t *px, int w, int h)
{
	uint8_t *raw = malloc((size_t)(w * 3 + 1) * (size_t)h);
	uLongf rn = (uLongf)(w * 3 + 1) * (uLongf)h;
	size_t at = 8;
	bool ok = n > 57 && !memcmp(f, "\211PNG\r\n\032\n", 8), end = false;

	while (ok && !end) {
		const uint32_t l = (uint32_t)f[at] << 24 | (uint32_t)f[at + 1] << 16 | (uint32_t)f[at + 2] << 8 | f[at + 3];
		uint8_t crc[4];

		png_u32(crc, (uint32_t)crc32(0L, f + at + 4, 4 + l));
		ok = at + 12 + l <= n && !memcmp(crc, f + at + 8 + l, 4);
		if (ok && !memcmp(f + at + 4, "IHDR", 4))
			ok = f[at + 11] == w && f[at + 15] == h && f[at + 16] == 8 && f[at + 17] == 2;
		if (ok && !memcmp(f + at + 4, "IDAT", 4))
			ok = uncompress(raw, &rn, f + at + 8, l) == Z_OK && rn == (uLongf)(w * 3 + 1) * (uLongf)h;
		end = !memcmp(f + at + 4, "IEND", 4);
		at += 12 + l;
	}
	ok = ok && at == n;
	for (int y = 0; ok && y < h; y++) {
		const uint8_t *r = raw + (size_t)y * (size_t)(w * 3 + 1);

		ok = r[0] == 0;
		for (int x = 0; ok && x < w; x++)
			ok = ((uint32_t)r[1 + x * 3] << 16 | (uint32_t)r[2 + x * 3] << 8 | r[3 + x * 3]) == px[y * w + x];
	}
	free(raw);
	return ok;
}

static void pixels(void)
{
	uint32_t wide[5 * 3], px[4 * 3];
	uint16_t five[2] = { 0xf800, 0x07ff };
	const uint32_t want[2] = { 0xff0000, 0x00ffff };
	uint8_t *f;
	size_t n;

	printf("the PNG:\n");
	for (int y = 0; y < 3; y++)
		for (int x = 0; x < 5; x++) {
			wide[y * 5 + x] = 0xff000000u | (uint32_t)(x * 70) << 16 | (uint32_t)(y * 99) << 8 | (uint32_t)(x + y * 5);
			if (x < 4) px[y * 4 + x] = wide[y * 5 + x] & 0xffffff;
		}
	f = pic_png(wide, 4, 3, 5 * 4, 4, &n);
	ck(f && same(f, n, px, 4, 3), "the frame's pixels, its rows longer than the picture");
	free(f);
	f = pic_png(five, 2, 1, 4, 2, &n);
	ck(f && same(f, n, want, 2, 1), "a 16-bit core's colors, whole at both ends");
	free(f);
	ck(!pic_png(NULL, 4, 3, 16, 4, &n) && !n && !pic_png(px, 0, 3, 16, 4, &n), "no frame: no picture");
}

static void writes(void)
{
	char at[600];

	printf("a slot saved again:\n");
	put("b.1.bmp", "old", 1000);
	ck(pic_write(in("b.1.png"), "new", 3) && there("b.1.png") && !there("b.1.bmp") && !there("b.1.png.tmp"),
	   "the .png is there, the .bmp of before gone, and nothing beside it");
	put("b.2.bmp", "old", 1000);
	mkdir(in("b.2.png.tmp"), 0755);
	ck(!pic_write(in("b.2.png"), "new", 3) && !there("b.2.png") && there("b.2.bmp"),
	   "one the card does not take: the picture from before stays");
	put("b.7.bmp", "old", 1000);
	stuck = in("b.7.png");
	ck(!pic_write(stuck, "new", 3) && there("b.7.bmp"),
	   "one the card has not written out: the picture from before stays, and it is said");
	stuck = NULL;
	ck(there("b.7.png") && !there("b.7.png.tmp"), "the new one stays as well");
	ck(pic_write(in("b.7.png"), "new", 3) && !there("b.7.bmp"), "and the next save takes the old one away");
	put("b.3.png", "whole", 1000);
	put("b.3.png.tmp", "ha", 1000);
	ck(pic_write(in("b.3.png"), "again", 5) && !there("b.3.png.tmp"), "over what a cut left of an earlier one");
	put("b.4.bmp", "old", 1000);
	put("b.5.png", "new", 1000);
	ck(pic_drop_old(in("b.5.png")) && there("b.5.png"), "with none of before, there is nothing to take away");
	mkdir(in("b.6.bmp"), 0755);
	ck(!pic_drop_old(in("b.6.png")) && there("b.6.bmp"), "one that cannot be taken away is said to stay");
	ck(pic_drop_old(in("b.4.bmp")) && there("b.4.bmp"), "only a .png takes a .bmp's place");
	ck(!pic_end("x.jpg", ".bmp", at, sizeof at) && !pic_end("x.png", ".bmp", at, 5) && pic_end("x.png", ".bmp", at, 6),
	   "a name that is no .png's, or too long, has none of before");
}

int main(void)
{
	char cmd[300];

	setvbuf(stdout, NULL, _IONBF, 0);
	if (!mkdtemp(dir)) return 1;
	which();
	pixels();
	writes();
	snprintf(cmd, sizeof cmd, "rm -rf '%s'", dir);
	if (system(cmd)) { }
	printf(fails ? "statepic: %d FAILED\n" : "statepic: all held\n", fails);
	return fails != 0;
}
