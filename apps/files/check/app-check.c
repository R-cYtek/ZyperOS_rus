/* SPDX-License-Identifier: MIT */
/* Files itself, driven by its buttons on a scratch card, with no window:
 * the app's own sources (apps/files/src) built with this file in the place
 * of main.c, SDL's dummy video driver and its own drawing. The buttons are
 * the SDK's script for them (ZY_KEYS, sdk/docs/script.md): each run of the
 * app here is one script, written first and then played, a frame the app's
 * own files_frame. After each run the card is read back: every file where
 * it is expected, with its bytes, and no part left.
 *
 *     files-app-check              one card: everything a player does
 *     files-app-check cards        two cards: the cards page, a copy to the
 *                                  other card, the second card taken out
 *     files-app-check top          a card's top, which the system changes for
 *                                  an app: a folder made, renamed, removed
 *     files-app-check bios         the Bios folder, which takes the BIOS files
 *                                  the system knows, through the system

 *     files-app-check moves        what Files says to the system that it moved
 *     files-app-check album DIR    an album moved and renamed on the card in
 *                                  DIR, which stays: what was said in
 *                                  DIR/moves.txt (tools/files-moves-check.py)
 *     files-app-check box          the folders the system keeps: Roms' top and
 *                                  the folders programs are run from, read
 *                                  only
 *     files-app-check shot NAME DIR [PREFIX]
 *                                  a picture of one screen, DIR/PREFIXNAME.bmp
 *                                  (shots.sh)
 *
 * The cards are the SDK's stand-in for them on a computer (ZY_CARDS_DIR),
 * which does what the system does at a card's top and in Bios, by the same
 * rules and with the same events.
 *
 * Why the app is built into the check, and not started with a script as
 * `zyper run --keys` starts it: a script presses and takes pictures, and
 * that is all. What the app shows is read here from the app itself at a
 * frame (the name under the cursor, why a button is dead); and the engine's
 * own hooks (fops.h) say what room a card has,
 * fail a write and hold a job at one of its pieces. The rest is the
 * script's: a job's end is waited for by the mark the app sets for it
 * (`until done`), a name is typed (`type`), and the system's pause, resume
 * and quit and the second card going out and in are steps of its own. */
#include "../src/files.h"

#include <SDL.h>

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

static int fails;
static char root[PATH_MAX];     /* the scratch folder */
static char card[PATH_MAX];     /* the system card in it */
static char card2[PATH_MAX];    /* the second card */
static files *app;

/* A row that waits for ever says so and ends (hung): many times what the
 * longest takes on a loaded computer. Each row judged begins it again. */
#define PART_SECONDS "120"

static void ck_(int ok, const char *what, const char *cond, int line)
{
	alarm((unsigned)atoi(PART_SECONDS));
	if (ok) {
		printf("ok   %s\n", what);
	} else {
		printf("FAILED %s: not true at line %d: %s\n", what, line, cond);
		fails++;
	}
}
#define CK(cond, what) ck_((cond) ? 1 : 0, what, #cond, __LINE__)

static const char *shots_dir;   /* where the pictures go, on a run that takes them */

static void die(const char *what, const char *path)
{
	printf("FAILED the check itself: %s %s: %s\n", what, path, strerror(errno));
	exit(2);
}

/* A path on the system card. The last 16 asked stay good. */
__attribute__((format(printf, 1, 2))) static const char *C(const char *format, ...)
{
	static char ring[16][PATH_MAX];
	static int at;
	char rel[PATH_MAX];
	char *out = ring[at++ % 16];
	va_list ap;

	va_start(ap, format);
	vsnprintf(rel, sizeof rel, format, ap);
	va_end(ap);
	if (snprintf(out, PATH_MAX, "%s%s%s", card, *rel ? "/" : "", rel) >= PATH_MAX) die("path", rel);
	return out;
}

/* ---- Files on the scratch card ---- */

static void bytes_of(unsigned char *out, size_t n, unsigned seed)
{
	unsigned x = seed * 2654435761u + 12345u;

	for (size_t i = 0; i < n; i++) {
		x = x * 1664525u + 1013904223u;
		out[i] = (unsigned char)(x >> 24);
	}
}

static void write_all(const char *path, const void *bytes, size_t n)
{
	int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0644);

	if (fd < 0 || write(fd, bytes, n) != (ssize_t)n || close(fd)) die("write", path);
}

static void mkd(const char *path)
{
	if (mkdir(path, 0755)) die("mkdir", path);
}

/* A file of `n` bytes that follow from `seed` */
static void put(const char *path, unsigned seed, size_t n)
{
	unsigned char *b = malloc(n ? n : 1);

	if (!b) die("malloc", path);
	bytes_of(b, n, seed);
	write_all(path, b, n);
	free(b);
}

/* A file that says it is `n` bytes and takes no room: for a list to show */
static void put_large(const char *path, long long n)
{
	int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0644);

	if (fd < 0 || ftruncate(fd, (off_t)n) || close(fd)) die("make", path);
}

static bool is(const char *path, unsigned seed, size_t n)
{
	unsigned char *want = malloc(n ? n : 1), *got = malloc(n ? n : 1);
	struct stat st;
	bool same = false;
	int fd;

	if (!want || !got) die("malloc", path);
	if (!lstat(path, &st) && S_ISREG(st.st_mode) && (size_t)st.st_size == n && (fd = open(path, O_RDONLY)) >= 0) {
		bytes_of(want, n, seed);
		same = read(fd, got, n) == (ssize_t)n && !memcmp(want, got, n);
		close(fd);
	}
	free(want);
	free(got);
	return same;
}

static bool there(const char *path)
{
	struct stat st;

	return !lstat(path, &st);
}

static bool is_dir(const char *path)
{
	struct stat st;

	return !lstat(path, &st) && S_ISDIR(st.st_mode);
}

static bool has_text(const char *path, const char *text)
{
	char got[4096];
	FILE *in = fopen(path, "rb");
	size_t n;

	if (!in) return false;
	n = fread(got, 1, sizeof got - 1, in);
	fclose(in);
	got[n] = '\0';
	return !strcmp(got, text);
}

/* The entries under a folder, and how many of them are a job's parts */
static void walk(const char *dir, int *entries, int *parts)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	char path[PATH_MAX];

	if (!d) return;
	while ((e = readdir(d))) {
		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
		++*entries;
		if (!strncmp(e->d_name, FOP_PART_PREFIX, strlen(FOP_PART_PREFIX))) ++*parts;
		snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
		if (is_dir(path)) walk(path, entries, parts);
	}
	closedir(d);
}

static int parts_left(void)
{
	int entries = 0, parts = 0;

	walk(root, &entries, &parts);
	return parts;
}

static int entries_in(const char *dir)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	int n = 0;

	if (!d) return -1;
	while ((e = readdir(d))) n += strcmp(e->d_name, ".") && strcmp(e->d_name, "..");
	closedir(d);
	return n;
}

static void clear(const char *path)
{
	struct dirent *e;
	char child[PATH_MAX];
	struct stat st;
	DIR *d;

	if (lstat(path, &st)) return;
	if (!S_ISDIR(st.st_mode)) {
		unlink(path);
		return;
	}
	/* A run that ended with the app open left the stand-in's kept folders
	 * with no write bit: the scratch folder is the check's to remove */
	chmod(path, 0700);
	if ((d = opendir(path))) {
		while ((e = readdir(d))) {
			if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
			snprintf(child, sizeof child, "%s/%s", path, e->d_name);
			clear(child);
		}
		closedir(d);
	}
	rmdir(path);
}

/* ---- A picture and a zip file, written here ---- */

static unsigned crc_of(unsigned crc, const unsigned char *b, size_t n)
{
	crc = ~crc;
	for (size_t i = 0; i < n; i++) {
		crc ^= b[i];
		for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
	}
	return ~crc;
}

static void be32(unsigned char *p, unsigned v)
{
	p[0] = (unsigned char)(v >> 24), p[1] = (unsigned char)(v >> 16), p[2] = (unsigned char)(v >> 8), p[3] = (unsigned char)v;
}

static void chunk(FILE *out, const char *kind, const unsigned char *data, size_t n)
{
	unsigned char head[8], tail[4];
	unsigned crc;

	be32(head, (unsigned)n);
	memcpy(head + 4, kind, 4);
	crc = crc_of(0, head + 4, 4);
	crc = crc_of(crc, data, n);
	be32(tail, crc);
	fwrite(head, 1, 8, out);
	fwrite(data, 1, n, out);
	fwrite(tail, 1, 4, out);
}

/* A small scene as a PNG, w x h: a sky, a sun, two hills. `look` moves
 * its colors, so each picture is its own. Its pixel data is stored, not
 * packed: a PNG any reader takes. */
static void put_png(const char *path, int w, int h, unsigned look)
{
	const size_t row = (size_t)w * 3 + 1, raw_n = row * (size_t)h;
	unsigned char *raw = malloc(raw_n), *z = malloc(raw_n + raw_n / 65535 * 5 + 16), head[13];
	static const unsigned char SIGN[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
	unsigned a = 1, b = 0;
	size_t zn = 0, at = 0;
	FILE *out;

	if (!raw || !z) die("malloc", path);
	for (int y = 0; y < h; y++) {
		unsigned char *p = raw + (size_t)y * row;

		*p++ = 0;
		for (int x = 0; x < w; x++, p += 3) {
			const int sx = x - w * 3 / 4, sy = y - h / 4, hill = h * 2 / 3 + (int)((x * 7 + (int)look * 31) % w) / 9 - (x > w / 2 ? (x - w / 2) / 3 : 0);

			if (sx * sx + sy * sy < (h / 9) * (h / 9)) p[0] = 255, p[1] = 210, p[2] = 63;
			else if (y > hill + h / 8) p[0] = 46, p[1] = (unsigned char)(125 - look % 30), p[2] = 50;
			else if (y > hill) p[0] = 76, p[1] = 175, p[2] = (unsigned char)(80 + look % 60);
			else p[0] = (unsigned char)(60 + look * 23 % 90 + y * 40 / h), p[1] = (unsigned char)(150 + y * 60 / h), p[2] = 255;
		}
	}
	z[zn++] = 0x78, z[zn++] = 0x01;
	while (at < raw_n) {
		const size_t n = raw_n - at > 65535 ? 65535 : raw_n - at;

		z[zn++] = at + n == raw_n;
		z[zn++] = (unsigned char)n, z[zn++] = (unsigned char)(n >> 8);
		z[zn++] = (unsigned char)~n, z[zn++] = (unsigned char)(~n >> 8);
		memcpy(z + zn, raw + at, n);
		zn += n;
		at += n;
	}
	for (size_t i = 0; i < raw_n; i++) {
		a = (a + raw[i]) % 65521;
		b = (b + a) % 65521;
	}
	be32(z + zn, (b << 16) | a);
	zn += 4;
	be32(head, (unsigned)w);
	be32(head + 4, (unsigned)h);
	head[8] = 8, head[9] = 2, head[10] = head[11] = head[12] = 0;
	if (!(out = fopen(path, "wb"))) die("write", path);
	fwrite(SIGN, 1, 8, out);
	chunk(out, "IHDR", head, 13);
	chunk(out, "IDAT", z, zn);
	chunk(out, "IEND", head, 0);
	if (fclose(out)) die("write", path);
	free(raw);
	free(z);
}

static const char README[] =
	"Homebrew pack, December 2026\n\nSix small games for the Game Boy\nAdvance, each free to share.\n\n"
	"Copy the .gba files to\nRoms / GBA on your card.\n\nSaves go to Saves / GBA by\nthemselves the first time\n"
	"you play.\n\nThanks to everyone who made\nthese and gave them away.\n\nMoss Quest      a short adventure\n"
	"Gem Cave        dig, do not stop\nHop Frog        one button, one frog\nNight Drive     the road at 2 a.m.\n"
	"Star Map        name the stars\nTiny Tactics    six turns to win\n\nHave fun.\n";

/* README packed (deflate), as a zip file's entry holds it: 475 bytes in 304 */
static const unsigned char README_PACKED[] = {
	0x35,0x91,0x4d,0x72,0x83,0x30,0x0c,0x85,0xf7,0x3a,0xc5,0x3b,0x00,0x43,0x3b,0x59,0x74,0x9f,0x9f,0x69,0xb2,0x49,0x67,
	0xda,0xe4,0x02,0x02,0x04,0x78,0x8a,0x2d,0xc6,0x36,0x50,0x6e,0x5f,0x9b,0x24,0x5a,0xc9,0xd6,0xd3,0x27,0x3d,0xfb,0xa2,
	0x56,0x2a,0x2f,0x0b,0x46,0xae,0x7f,0x0b,0x9c,0xa4,0x16,0x5b,0x89,0xc7,0xee,0x7d,0xf7,0x41,0x74,0x33,0x7f,0x08,0x96,
	0x87,0x01,0x1d,0x5b,0x09,0x68,0xd5,0x23,0xf6,0x82,0x73,0x3a,0xe1,0xa0,0x2b,0xed,0x9b,0x99,0x5d,0x2d,0x05,0x84,0xeb,
	0x1e,0xad,0x17,0x41,0x54,0x84,0x9e,0xbd,0x94,0x44,0x47,0x1d,0xd7,0x4d,0x5f,0x76,0x15,0xa3,0x35,0x43,0x42,0x44,0xa5,
	0x1f,0xb5,0x01,0x6f,0x38,0x1f,0xf6,0x50,0x87,0x55,0x27,0x8f,0x9a,0x7d,0x93,0x1a,0x6e,0x3c,0x27,0x49,0xa7,0x19,0xf2,
	0xc8,0x1f,0xb2,0x6a,0xa5,0x84,0xb1,0x41,0x86,0x7c,0x97,0x89,0xad,0xf1,0x21,0x22,0x1a,0x2b,0x94,0x00,0x18,0x07,0x5e,
	0x53,0xff,0xbd,0x67,0xf7,0x9b,0x67,0x40,0x66,0xf1,0xab,0x3a,0xc1,0xd2,0x2b,0x2c,0x37,0x92,0x01,0x41,0xc0,0xae,0x49,
	0x5e,0x66,0xc9,0x10,0x0b,0x5e,0xb6,0xb6,0xab,0x86,0x80,0xef,0x49,0x12,0x71,0x0b,0x4e,0x0e,0xd4,0x47,0x70,0x33,0x8b,
	0x8b,0x93,0x17,0x3a,0x27,0xf1,0x31,0xb7,0x3d,0xa3,0x31,0x5d,0x81,0x46,0xe1,0x34,0x22,0x44,0x1d,0xe9,0xa2,0x23,0x3e,
	0xbd,0x76,0x2f,0x41,0x1e,0x5d,0x4d,0x31,0xaa,0x2b,0xb6,0xbc,0x4d,0x35,0xfa,0x32,0x5d,0x1f,0x71,0xf2,0xe6,0x09,0xca,
	0x46,0xbc,0x72,0x03,0x8e,0xd8,0x81,0x4b,0x5b,0xd2,0x2d,0xb2,0xc7,0x95,0xc7,0x17,0xc7,0xe5,0x97,0xce,0xba,0x90,0x0a,
	0x81,0xee,0xc6,0xad,0xb8,0x73,0x1d,0x4d,0x1d,0x72,0x39,0xa4,0x0f,0x4a,0x0b,0xba,0xcd,0xf3,0x62,0x1c,0xd1,0x25,0x6f,
	0xd9,0x4e,0xae,0xa4,0x7f,
};

/* A zip file, written an entry at a time */
struct zipper {
	FILE *out;
	unsigned char dir[8192];
	size_t dir_n;
	int count;
};

static void le16(unsigned char *p, unsigned v)
{
	p[0] = (unsigned char)v, p[1] = (unsigned char)(v >> 8);
}

static void le32(unsigned char *p, unsigned v)
{
	le16(p, v & 0xffff);
	le16(p + 2, v >> 16);
}

static void zip_begin(struct zipper *z, const char *path)
{
	memset(z, 0, sizeof *z);
	if (!(z->out = fopen(path, "wb"))) die("write", path);
}

/* One entry: `data` as it is in the file (packed where `method` is 8),
 * `size` and `crc` of what it unpacks to. `link`: it says it is a link. */
static void zip_add(struct zipper *z, const char *name, const void *data, size_t n, unsigned method, size_t size,
                    unsigned crc, bool link)
{
	const size_t len = strlen(name);
	const long at = ftell(z->out);
	unsigned char local[30], *c = z->dir + z->dir_n;

	memset(local, 0, sizeof local);
	le32(local, 0x04034b50);
	le16(local + 4, 20);
	le16(local + 6, 0x0800);    /* its name is UTF-8 */
	le16(local + 8, method);
	le16(local + 10, 0x6000);   /* 12:00 */
	le16(local + 12, 0x5b96);   /* 22 Dec 2025 */
	le32(local + 14, crc);
	le32(local + 18, (unsigned)n);
	le32(local + 22, (unsigned)size);
	le16(local + 26, (unsigned)len);
	fwrite(local, 1, sizeof local, z->out);
	fwrite(name, 1, len, z->out);
	fwrite(data, 1, n, z->out);
	if (z->dir_n + 46 + len > sizeof z->dir) die("zip", name);
	memset(c, 0, 46);
	le32(c, 0x02014b50);
	le16(c + 4, link ? 0x0314 : 20);   /* made on Unix, where a link is said */
	memcpy(c + 6, local + 4, 26);
	le32(c + 38, link ? 0xA1FF0000u : 0);
	le32(c + 42, (unsigned)at);
	memcpy(c + 46, name, len);
	z->dir_n += 46 + len;
	z->count++;
}

static void zip_file(struct zipper *z, const char *name, const void *data, size_t n)
{
	zip_add(z, name, data, n, 0, n, crc_of(0, data, n), false);
}

static void zip_seeded(struct zipper *z, const char *name, unsigned seed, size_t n)
{
	unsigned char *b = malloc(n ? n : 1);

	if (!b) die("malloc", name);
	bytes_of(b, n, seed);
	zip_file(z, name, b, n);
	free(b);
}

/* An entry that says what it likes of itself: `claims` bytes once
 * unpacked, as a number of 64 bits (the zip's own way to say a large one:
 * its 32-bit places full, the real numbers in an extra field), over packed
 * data that is `README_PACKED` */
static void zip_claims(struct zipper *z, const char *name, unsigned long long claims)
{
	const size_t len = strlen(name), n = sizeof README_PACKED;
	const long at = ftell(z->out);
	unsigned char local[30], extra[20], *c = z->dir + z->dir_n;

	memset(local, 0, sizeof local);
	le32(local, 0x04034b50);
	le16(local + 4, 45);
	le16(local + 6, 0x0800);
	le16(local + 8, 8);
	le16(local + 10, 0x6000);
	le16(local + 12, 0x5b96);
	le32(local + 14, crc_of(0, (const unsigned char *)README, sizeof README - 1));
	le32(local + 18, 0xffffffffu);
	le32(local + 22, 0xffffffffu);
	le16(local + 26, (unsigned)len);
	le16(local + 28, sizeof extra);
	le16(extra, 0x0001);
	le16(extra + 2, 16);
	le32(extra + 4, (unsigned)(claims & 0xffffffffu));
	le32(extra + 8, (unsigned)(claims >> 32));
	le32(extra + 12, (unsigned)n);
	le32(extra + 16, 0);
	fwrite(local, 1, sizeof local, z->out);
	fwrite(name, 1, len, z->out);
	fwrite(extra, 1, sizeof extra, z->out);
	fwrite(README_PACKED, 1, n, z->out);
	if (z->dir_n + 46 + len + sizeof extra > sizeof z->dir) die("zip", name);
	memset(c, 0, 46);
	le32(c, 0x02014b50);
	le16(c + 4, 45);
	memcpy(c + 6, local + 4, 26);
	le32(c + 42, (unsigned)at);
	memcpy(c + 46, name, len);
	memcpy(c + 46 + len, extra, sizeof extra);
	z->dir_n += 46 + len + sizeof extra;
	z->count++;
}

static void zip_end(struct zipper *z)
{
	const long at = ftell(z->out);
	unsigned char end[22];

	fwrite(z->dir, 1, z->dir_n, z->out);
	memset(end, 0, sizeof end);
	le32(end, 0x06054b50);
	le16(end + 8, (unsigned)z->count);
	le16(end + 10, (unsigned)z->count);
	le32(end + 12, (unsigned)z->dir_n);
	le32(end + 16, (unsigned)at);
	fwrite(end, 1, sizeof end, z->out);
	if (fclose(z->out)) die("write", "zip");
}

/* ---- The scratch cards: made-up names, as a card that is in use ---- */

#define KB 1024LL
#define MB (1024LL * 1024)

/* The names of fops-check.c's own list, in the ten languages of ZyperOS */
static const char *const LANGUAGES[] = {
	"Save Game (final).sav",
	"\xe6\xb8\xb8\xe6\x88\x8f\xe5\xad\x98\xe6\xa1\xa3 \xe7\xae\x80\xe4\xbd\x93\xe4\xb8\xad\xe6\x96\x87.sav",
	"Partida guardada se\xc3\xb1or \xc2\xa1Ol\xc3\xa9!.sav",
	"Grava\xc3\xa7\xc3\xa3o cora\xc3\xa7\xc3\xa3o p\xc3\xa3o.sav",
	"\xc3\x89l\xc3\xa8ve \xc3\xa0 l'\xc5\x93uvre No\xc3\xabl.sav",
	"Gr\xc3\xb6\xc3\x9f" "e Stra\xc3\x9f" "e \xc3\x84pfel \xc3\x9c" "bung.sav",
	"\xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e\xe3\x81\xae\xe3\x82\xbb\xe3\x83\xbc\xe3\x83\x96 \xe3\x82\xb2\xe3\x83\xbc\xe3\x83\xa0.sav",
	"Citt\xc3\xa0 perch\xc3\xa9 pi\xc3\xb9 cos\xc3\xac.sav",
	"Ti\xe1\xba\xbfng Vi\xe1\xbb\x87t \xe1\xba\xa4 \xe1\xbb\x82 \xe1\xbb\x96 \xe1\xbb\xaf \xc6\xb0\xe1\xbb\xa3.sav",
	"\xed\x95\x9c\xea\xb5\xad\xec\x96\xb4 \xec\xa0\x80\xec\x9e\xa5 \xed\x8c\x8c\xec\x9d\xbc.sav",
	"\xf0\x9f\x8e\xae game \xf0\x9f\x91\xa8\xe2\x80\x8d\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x91\xa7.sav",
};
#define LANGUAGES_N ((int)(sizeof LANGUAGES / sizeof *LANGUAGES))

/* Days before 22 Dec 2026 as a file's time */
static void aged(const char *path, int days)
{
	struct timeval t[2] = { { 1797940800 - (time_t)days * 86400, 0 }, { 1797940800 - (time_t)days * 86400, 0 } };

	if (lutimes(path, t)) die("time", path);
}

/* The two cards, as the SDK's stand-in for them has them on a computer:
 * `card` and `card2` in one folder (ZY_CARDS_DIR) */
static void make_cards(void)
{
	static const char *const SHOTS[] = {
		"Gem Cave 2026-12-18 21.04.png", "Hop Frog 2026-12-11 08.15.png", "Lap Timer GP 2026-12-02 17.40.png",
		"Moss Quest 2026-12-20 19.32.png", "Night Drive 2026-12-21 23.58.png", "Star Map DX 2026-12-09 22.10.png",
		"Tiny Tactics 2026-12-15 13.27.png",
	};
	static const char *const GBA[] = {
		"Block Drop Advance.gba", "Dice Tray Deluxe.gba", "Lap Timer GP.gba", "Night Drive.gba", "Pixel Paint Party.gba",
		"Star Map DX.gba",
	};
	struct zipper z;

	snprintf(card, sizeof card, "%s/card", root);
	snprintf(card2, sizeof card2, "%s/card2", root);
	mkd(card);
	mkd(card2);
	/* The system's own, never shown */
	mkd(C("ZyperOS"));
	mkd(C("Apps"));
	mkd(C(".userdata"));
	put(C(".DS_Store"), 1, 800);

	mkd(C("Audiobooks"));
	mkd(C("Audiobooks/The Time Machine"));
	put_large(C("Audiobooks/The Time Machine/Chapter 01.m4b"), 14 * MB);
	put_large(C("Audiobooks/The Time Machine/Chapter 02.m4b"), 16 * MB);
	mkd(C("Bios"));
	put(C("Bios/gba_bios.bin"), 2, 16 * KB);
	put_large(C("Bios/scph5501.bin"), 512 * KB);
	mkd(C("Books"));
	put(C("Books/Frankenstein.epub"), 3, 48 * KB);
	put(C("Books/The Time Machine.epub"), 4, 40 * KB);

	mkd(C("From My Computer"));
	mkd(C("From My Computer/Old Saves"));
	put(C("From My Computer/Old Saves/Gem Cave.srm"), 5, 32 * KB);
	put(C("From My Computer/Old Saves/Moss Quest.srm"), 6, 64 * KB);
	put(C("From My Computer/Hop Frog.gb"), 7, 96 * KB);
	put(C("From My Computer/Moss Quest.gba"), 8, 120 * KB);
	write_all(C("From My Computer/Read Me.txt"), README, sizeof README - 1);
	put(C("From My Computer/Sky Garden (Rev 1) (Homebrew) (2026).gba"), 9, 200 * KB);
	put(C("From My Computer/Tiny Tactics Advance.gba"), 10, 150 * KB);
	put(C("From My Computer/.DS_Store"), 11, 8 * KB);
	put(C("From My Computer/._Moss Quest.gba"), 12, 4 * KB);
	zip_begin(&z, C("From My Computer/Homebrew Pack.zip"));
	zip_seeded(&z, "Gem Cave.gba", 40, 90 * KB);
	zip_seeded(&z, "Hop Frog Advance.gba", 41, 50 * KB);
	zip_add(&z, "Read Me.txt", README_PACKED, sizeof README_PACKED, 8, sizeof README - 1,
	        crc_of(0, (const unsigned char *)README, sizeof README - 1), false);
	zip_seeded(&z, "Extras/Star Map DX.gba", 42, 70 * KB);
	zip_seeded(&z, "Extras/Maps/World.png", 43, 3 * KB);
	/* What no unpack may follow: out of the folder, from the root, a
	 * link, a name no card takes. Not on the pictures' card: there the zip
	 * is a good one, whose unpacking ends in the pop-up line. */
	if (!shots_dir) {
		zip_file(&z, "../outside.txt", "out", 3);
		zip_file(&z, "Extras/../../outside too.txt", "out", 3);
		zip_file(&z, "/rooted.txt", "out", 3);
		zip_add(&z, "link to root", "/", 1, 0, 1, crc_of(0, (const unsigned char *)"/", 1), true);
		zip_file(&z, "bad:name?.txt", "out", 3);
	}
	zip_end(&z);

	mkd(C("Music"));
	mkd(C("Music/Night Drive OST"));
	put_large(C("Music/Night Drive OST/01 Ignition.mp3"), 6 * MB);
	put_large(C("Music/Night Drive OST/02 Tunnel Lights.mp3"), 7 * MB);
	put_png(C("Music/Night Drive OST/cover.png"), 240, 240, 4);

	mkd(C("Roms"));
	mkd(C("Roms/GB"));
	put(C("Roms/GB/Block Drop.gb"), 13, 64 * KB);
	put(C("Roms/GB/Dice Tray.gb"), 14, 32 * KB);
	mkd(C("Roms/GBA"));
	mkd(C("Roms/GBA/Rom Hacks"));
	put(C("Roms/GBA/Rom Hacks/Gem Cave - Randomizer.gba"), 15, 80 * KB);
	put(C("Roms/GBA/Gem Cave.gba"), 16, 90 * KB);
	put(C("Roms/GBA/Hop Frog Advance.gba"), 17, 50 * KB);
	put(C("Roms/GBA/Moss Quest.gba"), 18, 110 * KB);
	put(C("Roms/GBA/Tiny Tactics Advance.gba"), 19, 140 * KB);
	for (size_t i = 0; i < sizeof GBA / sizeof *GBA; i++) put_large(C("Roms/GBA/%s", GBA[i]), (long long)(4 << (i % 4)) * MB);
	mkd(C("Roms/NDS"));
	put_large(C("Roms/NDS/Pixel Paint Studio.nds"), 64 * MB);
	mkd(C("Roms/PS1"));
	mkd(C("Roms/PS1/Night Drive Turbo"));
	put_large(C("Roms/PS1/Night Drive Turbo/Night Drive Turbo (Disc 1).chd"), 412 * MB);
	write_all(C("Roms/PS1/Night Drive Turbo/Night Drive Turbo.m3u"), "Night Drive Turbo (Disc 1).chd\n", 31);
	put_large(C("Roms/PS1/Star Map Odyssey.chd"), 520 * MB);
	/* A folder the system runs files from: read only to an app, which the
	 * stand-in sees to while the app is open */
	mkd(C("Roms/Ports"));
	put(C("Roms/Ports/Moss Quest Port.sh"), 20, 2 * KB);

	mkd(C("Saves"));
	mkd(C("Saves/GBA"));
	put(C("Saves/GBA/Gem Cave.srm"), 21, 32 * KB);
	mkd(C("Screenshots"));
	for (size_t i = 0; i < sizeof SHOTS / sizeof *SHOTS; i++) {
		put_png(C("Screenshots/%s", SHOTS[i]), 320, 240, (unsigned)i * 7 + 1);
		aged(C("Screenshots/%s", SHOTS[i]), (int)i * 3 + 1);
	}
	mkd(C("Videos"));
	put(C("Videos/ZyperOS Tour.mp4"), 22, 6 * MB);
	mkd(C("Names"));
	for (int i = 0; i < LANGUAGES_N; i++) put(C("Names/%s", LANGUAGES[i]), 300 + (unsigned)i, 3000);

	aged(C("From My Computer/Hop Frog.gb"), 40);
	aged(C("From My Computer/Moss Quest.gba"), 12);
	aged(C("From My Computer/Read Me.txt"), 3);
	aged(C("From My Computer"), 2);
	aged(C("Roms"), 90);

	/* The second card */
	{
		char path[PATH_MAX];

		snprintf(path, sizeof path, "%s/Backup", card2);
		mkd(path);
		snprintf(path, sizeof path, "%s/Music", card2);
		mkd(path);
		snprintf(path, sizeof path, "%s/Roms", card2);
		mkd(path);
		snprintf(path, sizeof path, "%s/Roms/GBA", card2);
		mkd(path);
		snprintf(path, sizeof path, "%s/Roms/GBA/Gem Cave.gba", card2);
		put(path, 50, 90 * KB);
	}
}

/* ---- The engine's hooks: a card's room, and a gate on a job's pieces ---- */

static long long fake_room = -1;            /* a card's free bytes, -1 for its own */
static atomic_int gate_at, gate_reached, gate_open, ticks;

static long long data_room = -1;            /* what the app's own folder is said to have, -1 for enough */

static bool in_data_folder(const char *dir)
{
	const size_t n = strlen(root);

	return !strncmp(dir, root, n) && !strcmp(dir + n, "/data");
}

static long long room_hook(void *ctx, const char *dir)
{
	struct statvfs st;

	(void)ctx;
	/* The app's own folder is on the system card too, and a check says of it
	 * alone what it has: the runs about a card's room are about the card's */
	if (in_data_folder(dir)) return data_room >= 0 ? data_room : 1LL << 40;
	if (fake_room >= 0) return fake_room;
	return statvfs(dir, &st) ? 0 : (long long)st.f_bavail * (long long)st.f_frsize;
}

/* After each piece: at the piece the gate is set for, the job waits here
 * until the check opens it, or until the job is told to stop */
static void gate_tick(void *ctx)
{
	(void)ctx;
	if (atomic_fetch_add(&ticks, 1) + 1 != atomic_load(&gate_at)) return;
	atomic_store(&gate_reached, 1);
	while (!atomic_load(&gate_open) && !(app && app->job && atomic_load(&app->job->stop))) SDL_Delay(1);
}

/* A card that stops taking what is written: the write of this number, from
 * 1, and each one after it, fails as a card that went bad does */
static int fail_at;
static atomic_int writes;

static ssize_t write_hook(void *ctx, int fd, const void *buf, size_t n)
{
	(void)ctx;
	if (fail_at > 0 && atomic_fetch_add(&writes, 1) + 1 >= fail_at) {
		errno = EIO;
		return -1;
	}
	return write(fd, buf, n);
}

/* A card that takes a name in a folder and does not confirm it: the fsync
 * of From My Computer of this number, from 1, fails. 0 for none. */
static int unconfirmed_at;
static atomic_int syncs;

/* A file of the app's own folder */
static const char *mark_at(const char *name)
{
	static char ring[4][PATH_MAX];
	static int at;
	char *out = ring[at++ % 4];

	if (snprintf(out, PATH_MAX, "%s/data/%s", root, name) >= PATH_MAX) die("path", name);
	return out;
}

/* A small file of the app's own folder under a second name there */
static void mark_copy(const char *from, const char *to)
{
	char bytes[PATH_MAX + 64];
	FILE *in = fopen(mark_at(from), "rb");
	size_t n;

	if (!in) die("read", from);
	n = fread(bytes, 1, sizeof bytes, in);
	fclose(in);
	write_all(mark_at(to), bytes, n);
}

/* What a save writes in the app's own folder before it begins, kept as
 * "saving.kept" at its first folder sync: the save itself removes it */
static bool keep_mark;

static int sync_hook(void *ctx, const char *dir)
{
	const char *slash = strrchr(dir, '/');
	int fd, r;

	(void)ctx;
	if (keep_mark && there(mark_at("saving")) && !there(mark_at("saving.kept"))) mark_copy("saving", "saving.kept");
	if (unconfirmed_at > 0 && slash && !strcmp(slash + 1, "From My Computer") && atomic_fetch_add(&syncs, 1) + 1 == unconfirmed_at) {
		errno = EIO;
		return -1;
	}
	if ((fd = open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC)) < 0) return -1;
	r = fsync(fd);
	close(fd);
	return r;
}

/* A card that stops while a job's part folder is read: the entry of this
 * number, from 1, and each one after it. "." and ".." are entries too, so
 * what is left of a folder is what came before. 0 for none. */
static int unread_at;
static atomic_int reads;

static int read_hook(void *ctx, const char *dir)
{
	(void)ctx;
	if (unread_at <= 0 || !strstr(dir, FOP_PART_PREFIX) || atomic_fetch_add(&reads, 1) + 1 < unread_at) return 0;
	errno = EIO;
	return -1;
}

static fop_hooks hooks = { .free_bytes = room_hook, .write = write_hook, .sync = sync_hook, .read = read_hook, .tick = gate_tick };

/* ---- The system's send, in the place of libzyper's ----
 *
 * libzyper's own stand-in on a computer (the env ZY_SEND) gives every send
 * one end at the next round, and does not say which paths it was asked for.
 * The cases here read those paths, hold an answer back and give one to
 * another number. So the check has the call's three functions itself: they
 * keep what they are asked for and answer a number, and the check gives each
 * answer when it wants (files_send_done). Its build names them apart from
 * the library's (check-files-app.mk: zy_send_can, zy_send and
 * zy_send_result_text are check_send_can, check_send and
 * check_send_result_text in this program), so the app's calls come here and
 * the library keeps its own. */
static bool send_can;               /* the system can send */
static bool send_no;                /* ...and takes no request: the number is 0 */
static int send_asks, send_n;       /* the requests taken, and how many paths the last one had */
static unsigned send_id;            /* the last one's number */
static char send_path[ZY_SEND_MOST][PATH_MAX];

bool zy_send_can(zy_app *a)
{
	(void)a;
	return send_can;
}

unsigned zy_send(zy_app *a, const char *const *paths, int n)
{
	(void)a;
	if (!send_can || send_no || n < 1 || n > ZY_SEND_MOST) return 0;
	for (int i = 0; i < n; i++) snprintf(send_path[i], sizeof send_path[i], "%s", paths[i]);
	send_n = n;
	send_asks++;
	return ++send_id;
}

const char *zy_send_result_text(zy_send_result result)
{
	static const char *const TEXT[] = { "sent", "part", "none", "refused" };

	return TEXT[result];
}

/* What the app says it moved. Its build names zy_moved check_moved in the
 * app's sources and here: the word is kept, and the library's own call
 * judges it as it does on a handheld. */
#undef zy_moved
bool zy_moved(zy_app *app, const char *from, const char *to);
static struct {
	bool folder, taken;
	char from[PATH_MAX], to[PATH_MAX];
} told[32];
static int ntold;

bool check_moved(zy_app *a, const char *from, const char *to)
{
	const bool taken = zy_moved(a, from, to);
	struct stat st;

	if (ntold < (int)(sizeof told / sizeof *told)) {
		told[ntold].folder = !lstat(to, &st) && S_ISDIR(st.st_mode);
		told[ntold].taken = taken;
		snprintf(told[ntold].from, sizeof told->from, "%s", from);
		snprintf(told[ntold].to, sizeof told->to, "%s", to);
	}
	ntold++;
	return taken;
}

/* Whether that move is among what was said, and the library took it */
static bool told_of(const char *from, const char *to, bool folder)
{
	for (int i = 0; i < ntold && i < (int)(sizeof told / sizeof *told); i++)
		if (!strcmp(told[i].from, from) && !strcmp(told[i].to, to)) return told[i].taken && told[i].folder == folder;
	return false;
}

static bool sent_path(const char *path)
{
	for (int i = 0; i < send_n; i++)
		if (!strcmp(send_path[i], path)) return true;
	return false;
}

/* The system's answers, for `then` */
static void send_sent(void)
{
	files_send_done(app, send_id, ZY_SEND_SENT);
}

static void send_part(void)
{
	files_send_done(app, send_id, ZY_SEND_PART);
}

static void send_none(void)
{
	files_send_done(app, send_id, ZY_SEND_NONE);
}

static void send_refused(void)
{
	files_send_done(app, send_id, ZY_SEND_REFUSED);
}

/* ...and one to a number that is not the last request's */
static void send_other(void)
{
	files_send_done(app, send_id + 1, ZY_SEND_REFUSED);
}

static void gate_set(int at)
{
	atomic_store(&ticks, 0);
	atomic_store(&gate_reached, 0);
	atomic_store(&gate_open, 0);
	atomic_store(&gate_at, at);
}

#define KEPT      "ZyperOS needs this folder, so it cannot be changed."
#define PORTS     "Ports can only be changed with File Transfer or a card reader."
#define PROGRAMS  "J2ME games can only be changed with File Transfer or a card reader."
#define PROGRAMS_FOLDER "This folder can only be changed with File Transfer or a card reader."
#define TOP_FILE  "Files go in a folder. Press Y, make one, try again."
#define BIOS_ONLY "ZyperOS takes only BIOS files it knows here."
#define DAMAGED   "This zip file is damaged or too large."

/* ---- The script ----
 *
 * The buttons are the SDK's own script (ZY_KEYS, sdk/docs/script.md): a
 * text file of steps, a frame each, which the library gives the app as a
 * player's presses, with its clock counting frames. A run of the app here
 * is one script: the steps are written first, from what is on the card,
 * and then the app is opened and plays them. */

enum { UP, DOWN, LEFT, RIGHT, A, B, X, Y, L1, R1, START, SELECT };
static const char *const BUTTON[] = { "UP", "DOWN", "LEFT", "RIGHT", "A", "B", "X", "Y", "L1", "R1", "START", "SELECT" };

#define GAP 2   /* frames from one press to the next: down, up, and the next goes down */

static char script[1 << 17];
static size_t script_n;
static long at_frame;   /* the frame of the script's last step */
static int waits;       /* the waits for the app's mark written so far (done) */
static int ahead;       /* frames the next step waits, where more than GAP */

__attribute__((format(printf, 1, 2))) static void line(const char *format, ...)
{
	const int frames = ahead > GAP ? ahead : GAP;
	char what[96];
	va_list ap;

	va_start(ap, format);
	vsnprintf(what, sizeof what, format, ap);
	va_end(ap);
	script_n += (size_t)snprintf(script + script_n, sizeof script - script_n, "+%d %s\n", frames, what);
	if (script_n >= sizeof script) {
		errno = E2BIG;
		die("a script", what);
	}
	at_frame += frames;
	ahead = 0;
}

/* The next step no sooner than this many frames after the last */
static void after(int frames)
{
	if (frames > ahead) ahead = frames;
}

static void tap(int button)
{
	line("%s press", BUTTON[button]);
}

static void taps(int button, int n)
{
	while (n-- > 0) tap(button);
}

/* A question's answer, and the frames its panel takes to close: a press
 * made while it closes would only end it sooner */
static void answer(int button)
{
	tap(button);
	after(18);
}

/* The keyboard's Done (or the press that leaves it), and its closing */
static void typed(int button)
{
	tap(button);
	after(12);
}

/* Details is the system's panel (zy_details): it leaves in 140 ms, and a
 * press made while it leaves would only end it sooner and go with it. The
 * next step comes once the screen is the app's again. */
#define DETAILS_LEAVES 14

/* Details' row `row` taken for the item under the cursor. The panel has
 * only the rows that can be taken: Copy is 0 but on a zip file, where
 * Extract Here is; then Move, Rename and Information, each where it is.
 * A text file that can be edited has Edit above them all: its other rows
 * are EDIT_FIRST further down. */
#define EDIT_FIRST 1
static void more(int row)
{
	tap(X);
	taps(DOWN, row);
	tap(A);
	after(DETAILS_LEAVES);
}

/* Details' Delete: the system's own row, the last, which is one press up
 * from the first */
static void more_delete(void)
{
	tap(X);
	tap(UP);
	tap(A);
	after(DETAILS_LEAVES);
}

/* Details opened and closed again: a look after it has the rows the panel
 * had (menu) and the note under them (note) */
static void more_seen(void)
{
	tap(X);
	tap(B);
	after(DETAILS_LEAVES);
}

/* The open keyboard's text becomes `text`, however long it was: the
 * script's own step, which empties the field and types by the keys' rules */
static void type(const char *text)
{
	line("type %s", text);
}

/* Go on once the app has said that what the player asked for is over
 * (zy_mark "done": a job's thread ended and its result is taken, a name
 * given, a BIOS file put or removed). The script's frames stand still
 * meanwhile, so what is under this is at the same frame however long the
 * card took. */
static void done(void)
{
	/* Right under the press that started it, an answer's or the keyboard's
	 * Done too: the wait begins once the screen is the app's again */
	ahead = 0;
	line("until done");
	waits++;
}

/* ---- Where the script is: the list it walks, read from the card ----
 *
 * A step is for a frame, so a script cannot look and then decide: the
 * presses that take the cursor to a name are counted here, from the folder
 * as it is when the script is written, with the app's own reading and
 * order of a folder (dir.c, zip.c). A run ends before what it changed is
 * walked again. */

static struct {
	int   card;
	place at;
	int   cursor;
	char  name[NAME_ROOM];   /* under the cursor */
} model;
static int sort_now;         /* the app's kept choices, which its next start has */
static bool hidden_now;

static const char *card_of(int which)
{
	return which ? card2 : card;
}

static void model_dir(char *out, size_t room)
{
	const int n = model.at.zip >= 0 ? model.at.zip : model.at.n;
	size_t at = (size_t)snprintf(out, room, "%s", card_of(model.card));

	for (int i = 0; i < n && at < room; i++) at += (size_t)snprintf(out + at, room - at, "/%s", model.at.part[i]);
}

static void model_list(entries *l)
{
	char dir[PATH_MAX], inner[PATH_MAX];

	model_dir(dir, sizeof dir);
	l->e = NULL;
	l->n = 0;
	if (model.at.zip >= 0) {
		zip *z;

		snprintf(dir + strlen(dir), sizeof dir - strlen(dir), "/%s", model.at.part[model.at.zip]);
		place_inner(&model.at, inner, sizeof inner);
		if (!(z = zip_open(dir))) die("a zip file to walk", dir);
		zip_list(NULL, z, inner, l);
		zip_close(z);
	} else if (!dir_read(NULL, dir, &model.at, hidden_now, l)) {
		die("a folder to walk", dir);
	}
	entries_sort(NULL, l, sort_now);
}

/* The cursor to `name`, by Up or Down, as a player finds it */
static void cursor_to(const char *name)
{
	entries l;
	int row = -1;

	model_list(&l);
	for (int i = 0; i < l.n; i++)
		if (!strcmp(l.e[i].name, name)) row = i;
	entries_free(&l);
	if (row < 0) {
		char dir[PATH_MAX];

		model_dir(dir, sizeof dir);
		printf("FAILED the check itself: no \"%s\" in %s\n", name, dir);
		exit(2);
	}
	taps(row < model.cursor ? UP : DOWN, abs(row - model.cursor));
	model.cursor = row;
	snprintf(model.name, sizeof model.name, "%s", name);
}

/* A on the folder, or the zip file, under the cursor */
static void enter(void)
{
	entries l;
	bool folder = true;

	model_list(&l);
	for (int i = 0; i < l.n; i++)
		if (!strcmp(l.e[i].name, model.name)) folder = l.e[i].folder;
	entries_free(&l);
	tap(A);
	if (!folder) model.at.zip = model.at.n;
	snprintf(model.at.part[model.at.n++], sizeof model.at.part[0], "%s", model.name);
	model.cursor = 0;
	model.name[0] = '\0';
}

/* B: out of the folder, the cursor on it */
static void back(void)
{
	char was[NAME_ROOM];
	entries l;

	tap(B);
	snprintf(was, sizeof was, "%s", model.at.part[--model.at.n]);
	if (model.at.zip == model.at.n) model.at.zip = -1;
	model_list(&l);
	for (int i = 0; i < l.n; i++)
		if (!strcmp(l.e[i].name, was)) model.cursor = i;
	entries_free(&l);
	snprintf(model.name, sizeof model.name, "%s", was);
}

/* To a folder of the card, from wherever the script is: B to the card's
 * top, then A on each folder of the way */
static void go(const char *rel)
{
	char parts[PATH_MAX], *part, *rest;

	while (model.at.n) back();
	snprintf(parts, sizeof parts, "%s", rel);
	for (part = parts; *part; part = rest) {
		rest = strchr(part, '/');
		if (rest) *rest++ = '\0';
		else rest = part + strlen(part);
		cursor_to(part);
		enter();
	}
}

/* Y on the item under the cursor: selected, and the cursor a row on */
static void pick(void)
{
	entries l;

	tap(Y);
	model_list(&l);
	if (model.cursor < l.n - 1) snprintf(model.name, sizeof model.name, "%s", l.e[++model.cursor].name);
	entries_free(&l);
}

/* On the cards page: A on a card */
static void card_open(int which)
{
	taps(RIGHT, which);
	tap(A);
	memset(&model, 0, sizeof model);
	model.card = which;
	model.at.zip = -1;
}

/* The row a search's result is on */
static int found_row(const char *words, const char *name)
{
	place top = { .zip = -1 };
	entries l;
	int row = -1;

	dir_search(NULL, card, &top, hidden_now, words, 500, &l);
	for (int i = 0; i < l.n; i++)
		if (!strcmp(l.e[i].name, name)) row = i;
	entries_free(&l);
	return row;
}

/* ---- What the app shows at a step: read as it runs ---- */

struct seen {
	long frame;
	int  after;              /* the waits for the app's mark written over it */
	bool done, busy;
	char why[200], cursor[NAME_ROOM], where[PATH_MAX];
	char said[400];          /* the last pop-up line's or notice's words */
	char notice[400];        /* the last notice's words, "" where the run had none: a pop-up line leaves them */
	char notice_of[32];      /* ...and the key of its heading */
	bool reading;            /* the text page is the one that is open */
	int  edit, lines;        /* the editor's cursor line and its file's lines, 0 where no file is edited */
	char menu[64];           /* the rows Details last had, by their ids */
	char note[240];          /* ...and the note under them */
	char foot[200];          /* the keys the foot names, "|A=Open|B=Back" */
	int  sound;              /* the sound of the last press, -1 for none */
	int  panel;              /* the app's own panel that is open, P_NONE for none */
	int  view;               /* the page */
	int  nsel;               /* how many are selected */
	int  count;
	char (*name)[NAME_ROOM];
	bool *locked;
	const char **art;       /* the design each row wears, "" for none */
};
static struct seen seen[64];
static int nseen;

struct todo {
	long frame;
	int  after;
	bool done;
	void (*fn)(void);
};
static struct todo todo[8];
static int ntodo;

/* The frame by which the last step is done: the one after it (a job it
 * started is over by then, see sync_job), or as many after it as were
 * asked for (a question closing). The next step comes after that frame. */
static long settled(void)
{
	const long frame = at_frame + (ahead > 1 ? ahead : 1);

	ahead = (int)(frame - at_frame) + 2;
	return frame;
}

/* The app's state once the last step is done: what the list shows, the
 * name under the cursor, why a button or a row is dead */
static struct seen *look(void)
{
	struct seen *s = &seen[nseen++];

	if (nseen > (int)(sizeof seen / sizeof *seen)) die("too many looks in", "one run");
	memset(s, 0, sizeof *s);
	s->frame = settled();
	s->after = waits;
	return s;
}

/* Something the check does itself once the last step is done: its gate
 * opened */
static void then(void (*fn)(void))
{
	if (ntodo == (int)(sizeof todo / sizeof *todo)) die("too many things to do in", "one run");
	todo[ntodo].frame = settled();
	todo[ntodo].after = waits;
	todo[ntodo].done = false;
	todo[ntodo++].fn = fn;
}

/* The last thing said was `words`, in a notice under the heading of the key
 * `of`, and not in the pop-up line, which cuts what is over two lines */
static bool noticed(const struct seen *s, const char *of, const char *words)
{
	return !strcmp(s->said, words) && !strcmp(s->notice, words) && !strcmp(s->notice_of, of);
}

static bool has(const struct seen *s, const char *name)
{
	for (int i = 0; i < s->count; i++)
		if (!strcmp(s->name[i], name)) return true;
	return false;
}

/* The design of ZyperOS's system art the row `name` wears */
static bool wears(const struct seen *s, const char *name, const char *art)
{
	for (int i = 0; i < s->count; i++)
		if (!strcmp(s->name[i], name)) return !strcmp(s->art[i], art);
	return false;
}

/* What `folder` wears in the place `in` under the card's top ("" for the
 * top), as the system says it, and whether the system has that design's
 * picture, 128 pixels square */
static bool worn_in(const char *in, const char *folder, const char *art)
{
	char path[PATH_MAX];
	zy_image *image;
	bool whole;
	int w = 0, h = 0;
	entry e;

	memset(&e, 0, sizeof e);
	snprintf(e.name, sizeof e.name, "%s", folder);
	e.folder = true;
	e.what.k = K_FOLDER;
	snprintf(path, sizeof path, "%s%s%s/%s", card, *in ? "/" : "", in, folder);
	art_wear(app->app, &e, CARD_SYSTEM, path);
	if (!e.what.art || strcmp(e.what.art, art)) return false;
	image = zy_image_open_art(app->app, e.what.art);
	whole = image && zy_image_size(image, &w, &h) && w == 128 && h == 128;
	zy_image_close(image);
	return whole;
}

/* What a file named `name` wears, by its kind: "" for no design */
static bool file_wears(const char *name, const char *art)
{
	entry e;

	memset(&e, 0, sizeof e);
	snprintf(e.name, sizeof e.name, "%s", name);
	e.what = kind_of(name);
	art_wear(app->app, &e, CARD_SYSTEM, NULL);
	return !strcmp(e.what.art ? e.what.art : "", art);
}

static bool locked(const struct seen *s, const char *name)
{
	for (int i = 0; i < s->count; i++)
		if (!strcmp(s->name[i], name)) return s->locked[i];
	return false;
}

static const char *row(const struct seen *s, int i)
{
	return i < s->count ? s->name[i] : "";
}

static bool all_locked(const struct seen *s)
{
	for (int i = 0; i < s->count; i++)
		if (!s->locked[i]) return false;
	return s->count > 0;
}

static void see(struct seen *s)
{
	s->done = true;
	s->busy = files_busy(app);
	snprintf(s->why, sizeof s->why, "%s", files_why(app));
	snprintf(s->cursor, sizeof s->cursor, "%s", files_cursor(app));
	snprintf(s->said, sizeof s->said, "%s", files_said(app));
	snprintf(s->notice, sizeof s->notice, "%s", app->notice);
	snprintf(s->notice_of, sizeof s->notice_of, "%s", app->notice_action);
	s->reading = app->view == V_TEXT;
	s->edit = files_edit_line(app);
	s->lines = files_edit_lines(app);
	snprintf(s->menu, sizeof s->menu, "%s", files_menu(app));
	snprintf(s->note, sizeof s->note, "%s", files_note(app));
	files_where(app, s->where, sizeof s->where);
	snprintf(s->foot, sizeof s->foot, "%s", app->foot);
	s->sound = app->sounded;
	s->panel = app->panel;
	s->view = app->view;
	s->nsel = app->nsel;
	s->count = files_count(app);
	s->name = calloc((size_t)s->count + 1, sizeof *s->name);
	s->locked = calloc((size_t)s->count + 1, sizeof *s->locked);
	s->art = calloc((size_t)s->count + 1, sizeof *s->art);
	if (!s->name || !s->locked || !s->art) die("malloc", "a look");
	for (int i = 0; i < s->count; i++) {
		snprintf(s->name[i], sizeof *s->name, "%s", files_name(app, i));
		s->locked[i] = files_locked(app, i);
		s->art[i] = files_art(app, i);
	}
}

/* ---- A run ---- */

static bool left;        /* the app said it is to leave */
static enum { ONE_CARD, TWO_CARDS } cards_as;
static bool not_allowed, no_card;  /* a run of an app that may not see the card, and of one with no card there */
static bool two_places;        /* a move copies and then removes, as from one card to the other */
static const char *card_room;   /* ZY_CARD_ROOM for the run, and no hook for a card's room; NULL for none */

static void end(void)
{
	if (app) files_close(app);
	app = NULL;
	for (int i = 0; i < nseen; i++) {
		free(seen[i].name);
		free(seen[i].locked);
		free(seen[i].art);
	}
	nseen = ntodo = 0;
}

/* The copies of unsaved lines in the app's own folder (edit.h): how many,
 * and the path of the last of them. With `drop` they are removed. */
static int copies_left(char *path, bool drop)
{
	char dir[PATH_MAX], one[PATH_MAX];
	struct dirent *e;
	int n = 0;
	DIR *d;

	snprintf(dir, sizeof dir, "%s/data", root);
	if (!(d = opendir(dir))) return 0;
	while ((e = readdir(d))) {
		if (strncmp(e->d_name, EDIT_KEPT, strlen(EDIT_KEPT))) continue;
		if (snprintf(one, sizeof one, "%s/%s", dir, e->d_name) >= (int)sizeof one) die("path", e->d_name);
		if (path) snprintf(path, PATH_MAX, "%s", one);
		if (drop && unlink(one)) die("unlink", one);
		n++;
	}
	closedir(d);
	return n;
}

/* The next run finds the copies the one before it left; every other run
 * starts with none */
static bool with_copies;

/* A new script, for a run that starts as the app starts: at the card's
 * top, or on the cards page */
static void begin(void)
{
	end();
	if (!with_copies) copies_left(NULL, true);
	with_copies = false;
	script_n = 0;
	at_frame = 0;
	ahead = 12;
	waits = 0;
	left = false;
	memset(&model, 0, sizeof model);
	model.at.zip = -1;
}

/* A job the check's gate holds at one of its pieces is waited for there
 * before the next frame, so that the press under it finds the job at that
 * piece on any machine. The gate is the check's own; a job's end the
 * script waits for itself (`until done`). */
static void at_gate(void)
{
	job *j = app->job;

	if (!j || !j->started || atomic_load(&gate_at) <= 0 || atomic_load(&gate_open)) return;
	while (!atomic_load(&gate_reached) && !atomic_load(&j->over)) SDL_Delay(1);
}

/* A step written at `frame` under `after` waits for the app's mark is
 * reached at that frame, or in the frame after the last of those marks
 * came where that is later: while a question or the keyboard left the
 * screen over a wait, the frames went on past what the script wrote */
enum { MARKS = 64 };
static long marked_at[MARKS];
static int marked;

static bool due(long now, long frame, int after)
{
	if (!after) return now >= frame;
	return marked >= after && now >= frame && now >= marked_at[after] + 1;
}

/* A question, a notice and the keyboard run frames of their own until they
 * have their answer, so a script that forgets one never comes back to
 * play()'s own count. The system's quit under every script ends that run,
 * this many frames past its last step: a run that is right is over long
 * before, by the same count on any machine. */
enum { NO_ANSWER = 1200 };

static void play(void)
{
	/* The engine's hooks but the room's: what a card has is the SDK's to
	 * say then (ZY_CARD_ROOM) */
	static const fop_hooks no_room = { .write = write_hook, .tick = gate_tick };
	static fop_hooks far;
	char keys[PATH_MAX], data[PATH_MAX];
	bool waiting = true;

	snprintf(keys, sizeof keys, "%s/steps.keys", root);
	unlink(keys);
	script_n += (size_t)snprintf(script + script_n, sizeof script - script_n, "+%d quit\n", NO_ANSWER);
	if (script_n >= sizeof script) {
		errno = E2BIG;
		die("a script", "its last quit");
	}
	write_all(keys, script, script_n);
	setenv("ZY_KEYS", keys, 1);
	if (shots_dir) setenv("ZY_SHOTS", shots_dir, 1);
	snprintf(data, sizeof data, "%s/data", root);
	mkdir(data, 0755);
	setenv("ZY_DATA_DIR", data, 1);
	/* The cards are the SDK's stand-in for them: an app that is allowed
	 * the card has `card` in this folder, and `card2` in its slot or out */
	setenv("ZY_ALLOWED", not_allowed ? "" : "card", 1);
	setenv("ZY_CARDS_DIR", root, 1);
	unsetenv("ZY_MEDIA_DIR");
	if (no_card) {
		/* As on a handheld whose card did not mount: no folder of it in
		 * the box, and no stand-in for one */
		snprintf(data, sizeof data, "%s/no media", root);
		setenv("ZY_MEDIA_DIR", data, 1);
		unsetenv("ZY_CARDS_DIR");
	}
	setenv("ZY_CARD2", cards_as == TWO_CARDS ? "in" : "out", 1);
	if (card_room) setenv("ZY_CARD_ROOM", card_room, 1);
	else unsetenv("ZY_CARD_ROOM");
	far = hooks;
	far.other_card = true;
	files_hooks = card_room ? &no_room : two_places ? &far : &hooks;
	if (!(app = files_open())) {
		printf("FAILED the check itself: the app does not open: %s\n", zy_error());
		exit(2);
	}
	marked = 0;
	for (long turn = 0; waiting; turn++) {
		/* The frames shown so far: under a script the library's clock is
		 * the frames, 60 to the second */
		const long now = (long)zy_time(app->app) * 3 / 50;

		/* The frame each of the app's marks came at: the wait for it ends
		 * in the frame after */
		while (marked < (int)files_dones(app) && marked < MARKS - 1) marked_at[++marked] = now;
		waiting = now < (marked_at[marked] > at_frame ? marked_at[marked] : at_frame) + 24 || files_busy(app) || marked < waits;
		for (int i = 0; i < nseen; i++) {
			if (!seen[i].done && due(now, seen[i].frame, seen[i].after)) see(&seen[i]);
			waiting = waiting || !seen[i].done;
		}
		for (int i = 0; i < ntodo; i++) {
			if (!todo[i].done && due(now, todo[i].frame, todo[i].after)) {
				todo[i].done = true;
				todo[i].fn();
			}
			waiting = waiting || !todo[i].done;
		}
		if (!waiting) break;
		if (turn > 30000) {
			errno = ETIMEDOUT;
			die("a run that does not end", keys);
		}
		at_gate();
		if (!files_frame(app)) {
			left = true;
			if ((long)zy_time(app->app) * 3 / 50 >= at_frame + NO_ANSWER) {
				printf("FAILED the check itself: a question or a notice the script has no answer for: \"%s\"\n", files_said(app));
				exit(2);
			}
			break;
		}
	}
}

/* ---- What a player does, on one card ---- */

static void browse(void)
{
	struct seen *top, *in, *out;

	begin();
	top = look();
	go("From My Computer");
	in = look();
	back();
	out = look();
	play();
	CK(!strcmp(top->where, card), "one card: the app opens on it, at its top");
	CK(has(top, "Roms") && has(top, "From My Computer") && !has(top, "ZyperOS") && !has(top, "Apps") && !has(top, ".userdata") &&
	   !has(top, ".DS_Store"),
	   "the card's top: its folders, and never ZyperOS, Apps, a dot folder or a dot file");
	CK(!strcmp(row(top, 0), "Audiobooks"), "the list is in the names' order, folders first");
	CK(wears(top, "Roms", "ROMS") && wears(top, "Bios", "BIOS") && wears(top, "Audiobooks", "BOOKS") &&
	   wears(top, "Music", "MUSIC") && wears(top, "From My Computer", "FOLDER"),
	   "the card's own folders wear the system's art for them, and any other folder the system's folder");
	CK(worn_in("", "Menu Music", "BGM") && worn_in("", "save states", "STATES") && worn_in("", "Saves", "SAVES") &&
	   worn_in("", "Videos", "VIDEOS") && worn_in("Roms", "Game Boy Advance", "GBA") && worn_in("roms", "psx", "PS1") &&
	   worn_in("Save States", "Nintendo DS", "NDS") && worn_in("save states", "Game Boy", "GB") &&
	   worn_in("Roms", "My Hacks", "FOLDER") && worn_in("Music", "Game Boy", "FOLDER") &&
	   worn_in("Saves", "Game Boy", "FOLDER") && worn_in("Roms/GBA", "Game Boy", "FOLDER"),
	   "a shelf's folder in Roms and in Save States wears its system's art, under either of its names, and nowhere else");
	CK(wears(in, "Old Saves", "FOLDER") && wears(in, "Homebrew Pack.zip", "") && wears(in, "Moss Quest.gba", "GBA") &&
	   file_wears("Song.MP3", "MUSIC") && file_wears("film.mkv", "VIDEOS") && file_wears("Moss Quest.srm", "SAVES") &&
	   file_wears("scph5501.bin", "BIOS") && file_wears("Read Me.txt", "") && file_wears("no ending", ""),
	   "a file wears the system's art where the system has one for its kind, and Files' own picture where not");
	CK(!strcmp(in->where, C("From My Computer")), "A on a folder opens it");
	CK(!strcmp(row(in, 0), "Old Saves") && !strcmp(row(in, 1), "Homebrew Pack.zip") && in->count == 7,
	   "a folder: its folder first, then its files by name, the dot files not shown");
	CK(!strcmp(out->where, card) && !strcmp(out->cursor, "From My Computer"), "B goes back, the cursor on the folder it left");
}

/* A game's file wears its system's own design: by its ending where that says
 * the system, else by the system's folder it is in, and one that nothing
 * says the system of wears the design of games */
static void games_wear_their_system(void)
{
	static const struct { const char *name, *art; } OF[] = {
		{ "a.gba", "GBA" }, { "a.gb", "GB" }, { "a.GBC", "GBC" }, { "a.sfc", "SNES" }, { "a.smc", "SNES" }, { "a.nes", "NES" },
		{ "a.nds", "NDS" }, { "a.chd", "ROMS" },
	};
	struct seen *shelf, *deep, *zipped;
	bool all = true, there_ = true;

	begin();
	go("Roms/PS1");
	shelf = look();
	go("Roms/PS1/Night Drive Turbo");
	deep = look();
	go("From My Computer");
	cursor_to("Homebrew Pack.zip");
	enter();
	zipped = look();
	play();
	for (size_t i = 0; i < sizeof OF / sizeof *OF; i++) {
		zy_image *image = zy_image_open_art(app->app, OF[i].art);

		all = all && file_wears(OF[i].name, OF[i].art);
		there_ = there_ && image;
		zy_image_close(image);
	}
	CK(all && there_, "a game's file wears its system's design, by its ending, and the system has each of them");
	CK(wears(shelf, "Star Map Odyssey.chd", "PS1") && wears(deep, "Night Drive Turbo (Disc 1).chd", "PS1") && wears(deep, "Night Drive Turbo.m3u", ""),
	   "a disc image, which can be of several systems, wears that of the system's folder it is in, at any depth");
	CK(wears(zipped, "Gem Cave.gba", "GBA") && wears(zipped, "Read Me.txt", ""), "and a game's file in a zip file wears its own too");
}

/* What `draw` puts on a plain ground, as the panel's pixels: SIDE a side,
 * from the unit (100, 100), and the box round what is not the ground */
enum { SIDE = 96 };
static Uint32 panel[SIDE][SIDE];
static int box_x0, box_y0, box_x1, box_y1;
#define GROUND 0xffff00ffu

static void drawn(void (*draw)(void))
{
	SDL_Renderer *r = zy_renderer(app->app);
	const SDL_Rect at = { zy_px(app->app, 100), zy_px(app->app, 100), SIDE, SIDE };

	SDL_RenderSetClipRect(r, NULL);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
	SDL_SetRenderDrawColor(r, 255, 0, 255, 255);
	SDL_RenderFillRect(r, &at);
	draw();
	if (SDL_RenderReadPixels(r, &at, SDL_PIXELFORMAT_ARGB8888, panel, sizeof panel[0])) die("read the picture", SDL_GetError());
	box_x0 = box_y0 = SIDE;
	box_x1 = box_y1 = 0;
	for (int y = 0; y < SIDE; y++) {
		for (int x = 0; x < SIDE; x++) {
			panel[y][x] |= 0xff000000u;
			if (panel[y][x] == GROUND) continue;
			if (x < box_x0) box_x0 = x;
			if (y < box_y0) box_y0 = y;
			if (x >= box_x1) box_x1 = x + 1;
			if (y >= box_y1) box_y1 = y + 1;
		}
	}
}

static void a_lock(void)
{
	art_lock(app, 130, 130, (zy_color){ 255, 255, 255, 255 });
}

static void the_first_card(void)
{
	art_card(app, CARD_SYSTEM, 110, 110, 64, (zy_color){ 255, 255, 255, 255 }, (zy_color){ 0, 0, 0, 255 });
}

static void the_second_card(void)
{
	art_card(app, CARD_SECOND, 110, 110, 64, (zy_color){ 255, 255, 255, 255 }, (zy_color){ 0, 0, 0, 255 });
}

/* Each card's tile wears the picture of its own card: the design system's
 * microSD card, and the one with a 2 for its label */
static void each_card_its_picture(void)
{
	static Uint32 first[SIDE][SIDE];
	int box[4];

	CK(!strcmp(art_card_name(CARD_SYSTEM), "data/card.png") && !strcmp(art_card_name(CARD_SECOND), "data/card-2.png"),
	   "the System Card's tile wears data/card.png, and the Second Card's data/card-2.png");
	drawn(the_first_card);
	memcpy(first, panel, sizeof first);
	box[0] = box_x0, box[1] = box_y0, box[2] = box_x1, box[3] = box_y1;
	drawn(the_second_card);
	CK(box_x1 > box_x0 && box[0] == box_x0 && box[1] == box_y0 && box[2] == box_x1 && box[3] == box_y1 && memcmp(first, panel, sizeof first),
	   "the two are drawn, as large and at one place, and are not one picture");
}

static void a_text_file(void)
{
	entry e;

	memset(&e, 0, sizeof e);
	snprintf(e.name, sizeof e.name, "notes.txt");
	e.what = kind_of(e.name);
	art_icon(app, &e, 110, 110, 48);
}

/* The marks and the pictures drawn here are pixel art as the system's
 * designs beside them are: each cell as many whole pixels of the panel as
 * the next, on a panel whose unit is not a whole pixel (640 x 480) */
static void an_unknown_file(void)
{
	entry e;

	memset(&e, 0, sizeof e);
	snprintf(e.name, sizeof e.name, "no ending");
	e.what = kind_of(e.name);
	art_icon(app, &e, 110, 110, 48);
}

/* A song and a BIOS file with no design of the system's opened for them */
static void of_kind(kind_id k)
{
	entry e;

	memset(&e, 0, sizeof e);
	e.what.k = k;
	art_icon(app, &e, 110, 110, 48);
}

static void a_song(void)
{
	of_kind(K_MUSIC);
}

static void a_bios_file(void)
{
	of_kind(K_SYS);
}

/* Whether what was drawn is these cells, 16 a side in a square of 48 units
 * at (110, 110), each the same whole number of pixels. The letters are the
 * design system's palette's, and "." is the ground or the shadow on it. */
static bool cells_are(const char *const *rows)
{
	static const struct { char letter; Uint32 color; } OF[] = {
		{ 'P', 0xfff4f2eau }, { 'D', 0xff9a9c98u }, { 'F', 0xffc9c6bau }, { 'i', 0xff3b4048u },
		{ 'I', 0xff59606bu }, { 'M', 0xffe2557bu }, { 'H', 0xffffffffu },
	};
	const int side = zy_px(app->app, 158) - zy_px(app->app, 110), cell = (side + 8) / 16;
	const int at = zy_px(app->app, 110) - zy_px(app->app, 100) + (side - cell * 16) / 2;

	for (int y = 0; y < 16 * cell; y++) {
		for (int x = 0; x < 16 * cell; x++) {
			const char want = rows[y / cell][x / cell];
			char got = '.';

			for (size_t i = 0; i < sizeof OF / sizeof *OF; i++)
				if (panel[at + y][at + x] == OF[i].color) got = OF[i].letter;
			if (got != want) return false;
		}
	}
	return true;
}

/* A text file's page and the page of a file of no known kind: one sheet with
 * an edge all round, with its lines and without */
static void two_pages(void)
{
	static const char *const LINES[16] = {
		".DDDDDDDDDDD....", ".DPPPPPPPPPD....", ".DPPPPPPPPPDD...", ".DPPPPPPPPPPDD..",
		".DPPPPPPPPPPPPD.", ".DPDDDDDDDDPPPD.", ".DPPPPPPPPPPPPD.", ".DPDDDDDDDDDDPD.",
		".DPPPPPPPPPPPPD.", ".DPDDDDDDDDDDPD.", ".DPPPPPPPPPPPPD.", ".DPDDDDDDPPPPPD.",
		".DPPPPPPPPPPPPD.", ".DPPPPPPPPPPPPD.", ".DFFFFFFFFFFFFD.", ".DDDDDDDDDDDDDD." };
	const char *plain[16];

	for (int i = 0; i < 16; i++) plain[i] = strstr(LINES[i], "PDDDD") ? LINES[4] : LINES[i];
	drawn(a_text_file);
	CK(cells_are(LINES), "a text file's page: a sheet with an edge all round, a folded corner and four lines, cell for cell");
	drawn(an_unknown_file);
	CK(cells_are(plain), "the page of a file of no known kind: the same sheet with no line on it");
}

/* ...and the two dark pictures that stand in for a design of the system's:
 * each has a lighter rim, which a dark ground does not take */
static void two_rims(void)
{
	static const char *const RECORD[16] = {
		"................", ".....IIIIII.....", "...IIiiiiiiII...", "..IiIIIIIIIIiI..",
		".IiIiiiiiiiiIiI.", ".IiIiiMMMMiiIiI.", ".IIiiMMMMMMiiII.", ".IIiiMMHHMMiiII.",
		".IIiiMMHHMMiiII.", ".IIiiMMMMMMiiII.", ".IiIiiMMMMiiIiI.", ".IiIiiiiiiiiIiI.",
		"..IiIIIIIIIIiI..", "...IIiiiiiiII...", ".....IIIIII.....", "................" };
	static const char *const CHIP[16] = {
		"................", "................", "....D.D.D.D.D...", "....D.D.D.D.D...",
		"...IIIIIIIIII...", "...IiiiiiiiiI...", "...IiHiiiiiiI...", "...IiiiiiiiiI...",
		"...IiiiiiiiiI...", "...IiiiiiiiiI...", "...IiiiiiiiiI...", "...IIIIIIIIII...",
		"....D.D.D.D.D...", "....D.D.D.D.D...", "................", "................" };

	drawn(a_song);
	CK(cells_are(RECORD), "a song with no design of the system's: a record with a lighter rim, cell for cell");
	drawn(a_bios_file);
	CK(cells_are(CHIP), "a BIOS file with no design of the system's: a chip with a lighter rim and its legs, cell for cell");
}

static void pictures_on_cells(void)
{
	char facts[PATH_MAX], from[PATH_MAX], row_[64], cells[16][64];
	int rows = 0, wide = 0, cell, widest = 0;
	bool same = true;
	FILE *in;

	if (snprintf(facts, sizeof facts, "%s/../../sdk/facts/pixel2.txt", getenv("ZY_APP_DIR")) >= (int)sizeof facts ||
	    snprintf(from, sizeof from, "%s/../../design/pixel/toys/lock.txt", getenv("ZY_APP_DIR")) >= (int)sizeof from)
		die("path", "design");
	if (!there(facts)) die("no such", facts);
	if (!(in = fopen(from, "r"))) die("open", from);
	while (rows < 16 && fgets(row_, sizeof row_, in)) {
		row_[strcspn(row_, "\r\n")] = '\0';
		if (*row_ == '#' || !*row_) continue;
		snprintf(cells[rows++], sizeof cells[0], "%s", row_);
		if ((int)strlen(row_) > wide) wide = (int)strlen(row_);
	}
	fclose(in);
	setenv("ZY_FACTS", facts, 1);
	begin();
	look();
	play();
	unsetenv("ZY_FACTS");

	drawn(a_lock);
	cell = wide ? (box_x1 - box_x0) / wide : 0;
	same = cell >= 1 && box_x1 - box_x0 == cell * wide && box_y1 - box_y0 == cell * rows;
	for (int y = box_y0; same && y < box_y1; y++)
		for (int x = box_x0; same && x < box_x1; x++)
			same = panel[y][x] == (cells[(y - box_y0) / cell][(x - box_x0) / cell] == 'X' ? 0xffffffffu : GROUND);
	CK(same, "the lock at a kept folder's row is the design system's, cell for cell, each cell a whole number of the panel's pixels");

	/* A text file's page: the runs of one color along each row of it are
	 * whole cells, all as wide */
	drawn(a_text_file);
	for (int y = box_y0; y < box_y1; y++) {
		for (int x = box_x0, start = x; x <= box_x1; x++) {
			int a, b;

			if (x < box_x1 && panel[y][x] == panel[y][start]) continue;
			for (a = widest, b = x - start; b;) {
				const int left_over = a % b;

				a = b;
				b = left_over;
			}
			widest = a;
			start = x;
			if (x == box_x1) break;
		}
	}
	CK(box_x1 > box_x0 && widest >= 2, "a text file's page and its lines are on cells of one size too");
	two_pages();
	two_rims();
}

static void move_a_file(void)
{
	const char *name = "Sky Garden (Rev 1) (Homebrew) (2026).gba";
	struct seen *held, *put;

	begin();
	go("From My Computer");
	cursor_to(name);
	more(1);
	go("Roms/GBA");
	held = look();
	tap(START);
	done();
	put = look();
	play();
	CK(!*held->why, "carrying a game to Roms/GBA: the tray's button is live");
	CK(is(C("Roms/GBA/%s", name), 9, 200 * KB) && !there(C("From My Computer/%s", name)),
	   "X, Move, walk, START: the file is in the folder it was put down in, and no longer where it was");
	CK(!strcmp(put->cursor, name) && !strcmp(put->where, C("Roms/GBA")), "after a move the cursor is on what landed");
	CK(parts_left() == 0, "after a move: no part left");
}

static void a_name_that_is_there(void)
{
	struct seen *kept;

	/* Keep Both is under the cursor: A takes it */
	begin();
	go("From My Computer");
	cursor_to("Moss Quest.gba");
	more(1);
	go("Roms/GBA");
	tap(START);
	answer(A);
	done();
	kept = look();
	play();
	CK(is(C("Roms/GBA/Moss Quest.gba"), 18, 110 * KB) && is(C("Roms/GBA/Moss Quest 2.gba"), 8, 120 * KB) &&
	   !there(C("From My Computer/Moss Quest.gba")),
	   "a name that is there, Keep Both: the one that was there is as it was, and the new one is beside it");
	CK(!strcmp(kept->cursor, "Moss Quest 2.gba"), "Keep Both: the cursor is on the one kept beside");

	/* Replace is the other answer: Right, then A */
	begin();
	go("From My Computer");
	cursor_to("Tiny Tactics Advance.gba");
	more(0);
	go("Roms/GBA");
	tap(START);
	tap(RIGHT);
	answer(A);
	done();
	play();
	CK(is(C("Roms/GBA/Tiny Tactics Advance.gba"), 10, 150 * KB) && is(C("From My Computer/Tiny Tactics Advance.gba"), 10, 150 * KB) &&
	   !there(C("Roms/GBA/Tiny Tactics Advance 2.gba")),
	   "a name that is there, Replace: the copy is over the one that was there, and its original is as it was");
	CK(parts_left() == 0, "after the two answers: no part left");
}

static void copy_two_selected(void)
{
	struct seen *put;

	begin();
	go("Roms/GBA");
	cursor_to("Gem Cave.gba");
	pick();
	pick();
	more(0);
	go("Books");
	tap(START);
	done();
	put = look();
	play();
	CK(is(C("Books/Gem Cave.gba"), 16, 90 * KB) && is(C("Books/Hop Frog Advance.gba"), 17, 50 * KB) &&
	   is(C("Roms/GBA/Gem Cave.gba"), 16, 90 * KB) && is(C("Roms/GBA/Hop Frog Advance.gba"), 17, 50 * KB) &&
	   entries_in(C("Books")) == 4,
	   "Y on two files, X, Copy, walk, START: both are copied, and both are still where they were");
	CK(!strcmp(put->cursor, "Gem Cave.gba") && parts_left() == 0, "after a copy the cursor is on the first that landed, no part left");
}

static void rename_one(void)
{
	struct seen *named, *same;

	begin();
	go("From My Computer");
	cursor_to("Hop Frog.gb");
	/* Rename opens the keyboard on the name without its ending: another
	 * name is typed, START is done */
	more(2);
	type("Hop Frog2");
	typed(START);
	done();
	named = look();
	play();
	CK(is(C("From My Computer/Hop Frog2.gb"), 7, 96 * KB) && !there(C("From My Computer/Hop Frog.gb")),
	   "Rename: the name typed, its ending kept, the file's bytes as they were");
	CK(!strcmp(named->cursor, "Hop Frog2.gb"), "after a rename the cursor is on the new name");

	/* Its own name: nothing is changed, and nothing is said */
	begin();
	go("From My Computer");
	cursor_to("Read Me.txt");
	more(EDIT_FIRST + 2);
	typed(START);
	done();
	same = look();
	play();
	CK(has_text(C("From My Computer/Read Me.txt"), README) && !*same->why && !strcmp(same->cursor, "Read Me.txt"),
	   "Rename to its own name: nothing is changed");
}

static void new_folder(void)
{
	struct seen *made;
	int before;

	begin();
	go("From My Computer");
	tap(START);
	tap(A);
	typed(START);
	done();
	made = look();
	play();
	CK(is_dir(C("From My Computer/New Folder")) && !strcmp(made->cursor, "New Folder"),
	   "START, New Folder, done: the folder is made and the cursor is on it");
	begin();
	go("From My Computer");
	tap(START);
	tap(A);
	typed(START);
	done();
	made = look();
	play();
	CK(is_dir(C("From My Computer/New Folder 2")) && !strcmp(made->cursor, "New Folder 2"),
	   "New Folder again: the keyboard opens on a name that is free");
	/* A name that is taken, typed, and START is done. The keyboard says
	 * why under its keys and stays; SELECT leaves it. */
	before = entries_in(C("From My Computer"));
	begin();
	go("From My Computer");
	tap(START);
	tap(A);
	type("New Folder");
	tap(START);
	after(6);
	typed(SELECT);
	made = look();
	play();
	CK(!strcmp(made->why, "This name is here already") && entries_in(C("From My Computer")) == before,
	   "New Folder with a name that is taken: the keyboard says so and stays, and nothing is made");
	begin();
	go("From My Computer");
	cursor_to("New Folder 2");
	more(2);
	type("New Folder");
	tap(START);
	after(6);
	typed(SELECT);
	made = look();
	play();
	CK(!strcmp(made->why, "This name is here already") && is_dir(C("From My Computer/New Folder 2")) &&
	   entries_in(C("From My Computer")) == before,
	   "Rename to a name that is taken: the keyboard says so and stays, and nothing is renamed");
}

static void delete_with_the_question(void)
{
	struct seen *after;

	/* The cursor starts on Cancel */
	begin();
	go("From My Computer");
	cursor_to("New Folder 2");
	more_delete();
	answer(A);
	play();
	CK(is_dir(C("From My Computer/New Folder 2")), "Delete, then Cancel: nothing is deleted");
	begin();
	go("From My Computer");
	cursor_to("New Folder 2");
	more_delete();
	tap(RIGHT);
	answer(A);
	done();
	play();
	CK(!there(C("From My Computer/New Folder 2")) && is_dir(C("From My Computer/New Folder")), "Delete, then Delete: it is gone, and nothing else");
	begin();
	go("From My Computer");
	cursor_to("Old Saves");
	more_delete();
	tap(RIGHT);
	answer(A);
	done();
	after = look();
	play();
	CK(!there(C("From My Computer/Old Saves")), "Delete on a folder: it is gone with what was in it");
	CK(!strcmp(after->where, C("From My Computer")) && parts_left() == 0, "after a delete: the same folder, no part left");
}

static void open_the_gate(void)
{
	atomic_store(&gate_open, 1);
}

static void stop_a_long_copy(void)
{
	struct seen *held;

	/* The job is held at its third piece of 24, and B is pressed there */
	begin();
	go("Videos");
	cursor_to("ZyperOS Tour.mp4");
	more(0);
	go("Books");
	gate_set(3);
	tap(START);
	after(20);
	held = look();
	tap(B);
	tap(RIGHT);
	answer(A);
	done();
	play();
	CK(atomic_load(&ticks) >= 3 && held->busy, "a long copy: it runs on its own thread while the screen goes on");
	gate_set(0);
	CK(!there(C("Books/ZyperOS Tour.mp4")) && is(C("Videos/ZyperOS Tour.mp4"), 22, 6 * MB) && entries_in(C("Books")) == 4,
	   "Stop in the middle of a copy: the file in hand is as if never started, the original whole");
	CK(parts_left() == 0 && !files_busy(app) && !strncmp(files_said(app), "Stopped.", 8), "after a stop: no part left, nothing runs, and the pop-up line says it stopped");

	/* Keep Going is the answer under the cursor: the copy goes on to its end */
	begin();
	go("Videos");
	cursor_to("ZyperOS Tour.mp4");
	more(0);
	go("Books");
	gate_set(3);
	tap(START);
	after(20);
	tap(B);
	/* The gate opens in the frame after the answer: the wait under it
	 * holds the frames, and the copy has to go on for it to end */
	tap(A);
	then(open_the_gate);
	done();
	play();
	gate_set(0);
	CK(is(C("Books/ZyperOS Tour.mp4"), 22, 6 * MB) && parts_left() == 0, "B, then Keep Going: the copy goes on to its end");
}

/* A card that stops taking what is written, in the middle of a copy: said
 * in a notice that is read and answered, and nothing half is left */
static void a_card_that_fails(void)
{
	struct seen *answered;
	int before = entries_in(C("Saves"));

	begin();
	go("Videos");
	cursor_to("ZyperOS Tour.mp4");
	more(0);
	go("Saves");
	fail_at = 3;
	atomic_store(&writes, 0);
	tap(START);
	done();
	/* The notice is up: B is its answer, and not the list's Back */
	after(8);
	answer(B);
	answered = look();
	play();
	fail_at = 0;
	CK(!strncmp(answered->said, "The card did not take it.", 25) && !strcmp(answered->where, C("Saves")) && !answered->busy,
	   "a card that stops taking a copy: said in a notice, which takes the next press as its answer");
	CK(entries_in(C("Saves")) == before && is(C("Videos/ZyperOS Tour.mp4"), 22, 6 * MB) && parts_left() == 0,
	   "and the file in hand is as if never started: nothing new on the card, the original whole, no part left");
}

static void a_full_card(void)
{
	struct seen *full, *down;

	/* 34 MB free: 2 MB of it are a job's, the rest is kept for the system */
	begin();
	go("Videos");
	cursor_to("ZyperOS Tour.mp4");
	more(0);
	go("Saves");
	full = look();
	tap(START);
	after(6);
	tap(Y);
	down = look();
	fake_room = 34 * MB;
	play();
	fake_room = -1;
	CK(!strcmp(full->why, "Not enough room. 6 MB needed, 2 MB free."),
	   "a full card: said in the tray before anything starts, with what is needed and what is free");
	CK(entries_in(C("Saves")) == 1 && parts_left() == 0, "a full card: START on the dead button writes nothing");
	CK(!*down->why, "Y puts down what is carried, and nothing was changed");

	/* The same from the system's own word on the card's room (zy_card_room,
	 * which ZY_CARD_ROOM sets for a check), with no hook in its place */
	card_room = "2000000000,35651584";
	begin();
	go("Videos");
	cursor_to("ZyperOS Tour.mp4");
	more(0);
	go("Saves");
	full = look();
	tap(START);
	after(6);
	play();
	card_room = NULL;
	CK(!strcmp(full->why, "Not enough room. 6 MB needed, 2 MB free.") && entries_in(C("Saves")) == 1,
	   "a card the system says has 34 MB free: the same line in the tray, and nothing written");

	/* A size is written as the player's language writes it: French has
	 * octets for bytes, and a comma before the tenths */
	setenv("ZY_LANG", "fr", 1);
	begin();
	go("Videos");
	cursor_to("ZyperOS Tour.mp4");
	more(0);
	go("Saves");
	full = look();
	fake_room = 34 * MB;
	play();
	fake_room = -1;
	setenv("ZY_LANG", "en", 1);
	{
		char large[32];

		zy_size_text(app->app, 7945689497ull, large, sizeof large);
		CK(strstr(full->why, "6 Mo") && strstr(full->why, "2 Mo") && !strcmp(large, "7,9 Go"),
		   "a size in French, as the system writes one: its unit's own word, and the language's mark before the tenths");
	}
}

static void hidden_files(void)
{
	struct seen *off, *on, *again;

	begin();
	go("From My Computer");
	off = look();
	cursor_to("Read Me.txt");
	tap(START);
	taps(DOWN, 3);
	tap(A);
	tap(B);
	on = look();
	tap(START);
	taps(DOWN, 3);
	tap(A);
	tap(B);
	again = look();
	play();
	CK(!has(off, ".DS_Store") && !has(off, "._Moss Quest.gba"), "Hidden Files off: no dot file in the list");
	CK(has(on, ".DS_Store") && has(on, "._Moss Quest.gba") && !strcmp(on->cursor, "Read Me.txt"),
	   "Hidden Files on: the dot files are in the list, and the cursor is on the item it was on");
	CK(!has(again, ".DS_Store"), "Hidden Files off again: they are not");
}

static void sort_by_size(void)
{
	struct seen *sized, *kept, *named;

	/* Options, Sort By, its list, Size */
	begin();
	go("Roms/GBA");
	tap(START);
	taps(DOWN, 2);
	tap(A);
	tap(DOWN);
	tap(A);
	tap(B);
	sized = look();
	play();
	CK(!strcmp(row(sized, 0), "Rom Hacks") && !strcmp(row(sized, 1), "Night Drive.gba") && !strcmp(row(sized, 2), "Lap Timer GP.gba"),
	   "Sort By Size: the folder first, then the largest file, then the next");
	/* Kept between two starts: the next run opens with it */
	sort_now = SORT_SIZE;
	begin();
	go("Roms/GBA");
	kept = look();
	tap(START);
	taps(DOWN, 2);
	tap(A);
	tap(UP);
	tap(A);
	tap(B);
	named = look();
	play();
	sort_now = SORT_NAME;
	CK(!strcmp(row(kept, 1), "Night Drive.gba"), "Sort By is kept between two starts");
	CK(!strcmp(row(named, 1), "Block Drop Advance.gba"), "Sort By Name again: A to Z");
}

static void search(void)
{
	struct seen *found, *shown;

	/* Options, Search, "moss" on the keyboard, START */
	begin();
	tap(START);
	tap(DOWN);
	tap(A);
	type("moss");
	typed(START);
	found = look();
	taps(DOWN, found_row("moss", "Moss Quest 2.gba"));
	tap(A);
	shown = look();
	play();
	CK(found->count == 4 && has(found, "Moss Quest.gba") && has(found, "Moss Quest 2.gba") && has(found, "Moss Quest Port.sh") &&
	   has(found, "Moss Quest 2026-12-20 19.32.png"),
	   "Search \"moss\" from the card's top: every name with it, in every folder, capitals aside");
	CK(!strcmp(shown->where, C("Roms/GBA")) && !strcmp(shown->cursor, "Moss Quest 2.gba"), "A on a result shows the item in its folder");
}

static void a_kept_folder(void)
{
	struct seen *roms;

	begin();
	cursor_to("Roms");
	more_seen();
	roms = look();
	play();
	CK(!strcmp(roms->menu, "copy info"), "Details on Roms: Copy and Information, and no Move, Rename or Delete");
	CK(!strcmp(roms->note, KEPT) && is_dir(C("Roms")), "and the note under the rows says why");
}

/* A folder the system keeps from being written: one it runs files from */
static void a_read_only_folder(void)
{
	struct seen *tray, *folder, *file;

	if (!geteuid()) {
		printf("skip a folder the system keeps: root writes anywhere\n");
		return;
	}
	begin();
	go("From My Computer");
	cursor_to("Read Me.txt");
	more(EDIT_FIRST);
	go("Roms/Ports");
	tray = look();
	tap(START);
	after(6);
	tap(Y);
	tap(START);
	folder = look();
	tap(B);
	cursor_to("Moss Quest Port.sh");
	more_seen();
	file = look();
	/* Copy is there: a copy out of it works */
	more(0);
	go("Books");
	tap(START);
	done();
	play();
	CK(!strcmp(tray->why, PORTS), "carrying into Ports: the tray's button is dead, with the line that says how its files are changed");
	CK(entries_in(C("Roms/Ports")) == 1 && parts_left() == 0, "START on it writes nothing there");
	CK(!strcmp(folder->why, PORTS), "New Folder in it: dead, with that line");
	CK(!strcmp(file->menu, "copy info"), "Details on a file in it: Copy and Information, and no Move, Rename or Delete");
	CK(!strcmp(file->note, PORTS), "and the note under the rows is that line");
	CK(is(C("Books/Moss Quest Port.sh"), 20, 2 * KB) && is(C("Roms/Ports/Moss Quest Port.sh"), 20, 2 * KB),
	   "a copy out of a folder the system keeps works");
}

static void every_language(void)
{
	struct seen *names;
	int copied = 0;

	/* Options, Select All; Details, Copy */
	begin();
	go("Names");
	names = look();
	tap(START);
	taps(DOWN, 4);
	tap(A);
	more(0);
	go("Saves/GBA");
	tap(START);
	done();
	play();
	CK(names->count == LANGUAGES_N, "names in the ten languages and an emoji: each is in the list");
	for (int i = 0; i < LANGUAGES_N; i++)
		copied += is(C("Saves/GBA/%s", LANGUAGES[i]), 300 + (unsigned)i, 3000) && is(C("Names/%s", LANGUAGES[i]), 300 + (unsigned)i, 3000);
	CK(copied == LANGUAGES_N && parts_left() == 0, "Select All, Copy, START: each name reads back byte for byte where it was put down");
}

static void a_zip_file(void)
{
	struct seen *inside, *move, *made;
	char outside[PATH_MAX];

	/* A looks inside; Copy takes a file out. Its name is in the folder
	 * already: Keep Both. */
	begin();
	go("From My Computer");
	cursor_to("Homebrew Pack.zip");
	enter();
	inside = look();
	cursor_to("Read Me.txt");
	more_seen();
	move = look();
	more(0);
	back();
	tap(START);
	answer(A);
	done();
	play();
	CK(!strcmp(inside->where, C("From My Computer/Homebrew Pack.zip")) && inside->count == 4 && has(inside, "Extras") &&
	   has(inside, "Read Me.txt") && !strcmp(row(inside, 0), "Extras"),
	   "A on a zip file looks inside: its folder and its files, and none of the names that would leave it");
	CK(!strcmp(move->menu, "copy info") && !strcmp(move->note, "A zip file cannot be changed here."),
	   "inside a zip file: Copy and Information, no Move, Rename or Delete, and the note says why");
	CK(has_text(C("From My Computer/Read Me 2.txt"), README) && has_text(C("From My Computer/Read Me.txt"), README),
	   "Copy out of a zip file: the file unpacked, kept beside the one of its name");
	CK(parts_left() == 0, "after a copy out of a zip file: no part folder left");

	begin();
	go("From My Computer");
	cursor_to("Homebrew Pack.zip");
	more(0);
	done();
	/* What it leaves out is said in a notice, which waits for its player */
	after(8);
	answer(B);
	made = look();
	play();
	CK(is(C("From My Computer/Homebrew Pack/Gem Cave.gba"), 40, 90 * KB) &&
	   is(C("From My Computer/Homebrew Pack/Hop Frog Advance.gba"), 41, 50 * KB) &&
	   has_text(C("From My Computer/Homebrew Pack/Read Me.txt"), README) &&
	   is(C("From My Computer/Homebrew Pack/Extras/Star Map DX.gba"), 42, 70 * KB) &&
	   is(C("From My Computer/Homebrew Pack/Extras/Maps/World.png"), 43, 3 * KB),
	   "Extract Here: a folder of the zip's name with every file in it, a packed one too");
	CK(entries_in(C("From My Computer/Homebrew Pack")) == 4 && entries_in(C("From My Computer/Homebrew Pack/Extras")) == 2,
	   "Extract Here: and nothing else in it: no link, no name a card does not take");
	snprintf(outside, sizeof outside, "%s/outside.txt", root);
	CK(!there(C("outside.txt")) && !there(C("outside too.txt")) && !there(outside) && !there(C("From My Computer/outside.txt")) &&
	   !there(C("From My Computer/rooted.txt")),
	   "Extract Here: a path that leaves the folder is never unpacked, anywhere");
	CK(!strcmp(made->cursor, "Homebrew Pack") && parts_left() == 0, "after it the cursor is on the folder, no part left");
	begin();
	go("From My Computer");
	cursor_to("Homebrew Pack.zip");
	more(0);
	done();
	after(8);
	answer(B);
	play();
	CK(is_dir(C("From My Computer/Homebrew Pack 2")) && is(C("From My Computer/Homebrew Pack 2/Gem Cave.gba"), 40, 90 * KB),
	   "Extract Here again: beside the folder that is there, never into it");
}

/* A zip file is somebody's file: a damaged one is an answer, never a crash,
 * and never a file outside the folder it is unpacked into. A small zip,
 * changed a byte or two at a time and cut short, opened and unpacked each
 * time, under the sanitizers the check is built with. */
static void damaged_zips(void)
{
	char path[PATH_MAX], into[PATH_MAX], good[PATH_MAX];
	unsigned char *bytes, *copy;
	struct zipper z;
	int opened = 0, unpacked = 0, entries = 0, parts = 0;
	unsigned x = 20261222u;
	atomic_llong done;
	struct stat st;
	FILE *in = NULL;
	size_t n;

	snprintf(path, sizeof path, "%s/damaged.zip", root);
	snprintf(good, sizeof good, "%s/good.zip", root);
	snprintf(into, sizeof into, "%s/damaged", root);
	zip_begin(&z, good);
	zip_add(&z, "Read Me.txt", README_PACKED, sizeof README_PACKED, 8, sizeof README - 1,
	        crc_of(0, (const unsigned char *)README, sizeof README - 1), false);
	zip_seeded(&z, "Saves/one.srm", 60, 700);
	zip_file(&z, "../outside.txt", "out", 3);
	zip_end(&z);
	if (stat(good, &st) || !(in = fopen(good, "rb"))) die("read", good);
	n = (size_t)st.st_size;
	bytes = malloc(n);
	copy = malloc(n);
	if (!bytes || !copy || fread(bytes, 1, n, in) != n) die("read", good);
	fclose(in);
	for (int round = 0; round < 600; round++) {
		size_t len = n;
		zip *zf;

		memcpy(copy, bytes, n);
		for (int k = 0; k <= round % 3; k++) {
			x = x * 1664525u + 1013904223u;
			copy[(x >> 8) % n] ^= (unsigned char)(1u << (x % 8));
		}
		if (round % 5 == 4) len = (x >> 4) % n;
		unlink(path);
		write_all(path, copy, len);
		if (!(zf = zip_open(path))) continue;
		opened++;
		mkd(into);
		atomic_store(&done, 0);
		unpacked += !zip_unpack(zf, "", into, &done, NULL, NULL);
		zip_close(zf);
		clear(into);
	}
	walk(root, &entries, &parts);
	snprintf(into, sizeof into, "%s/outside.txt", root);
	CK(opened > 0 && unpacked > 0, "600 damaged copies of a zip file: some still open and unpack, the rest are refused");
	CK(!there(into) && !there(C("outside.txt")), "600 damaged copies of a zip file: none wrote outside the folder it was unpacked into");
	free(bytes);
	free(copy);
	unlink(path);
	unlink(good);
}

/* ---- A zip file that lies ----
 *
 * Every number in a zip file is its maker's, not a fact. What it claims is
 * held to a limit before it is believed, what it unpacks to is counted as
 * it is written, and the card's room is looked at again as it fills. */

/* The room the card of the test says it has: what it started with, less
 * what was written, less what another program takes once 4 MB are written */
static long long lie_start, lie_taken;
static atomic_llong lie_written;

static long long lie_room(void *ctx, const char *dir)
{
	const long long written = atomic_load(&lie_written);

	(void)ctx;
	(void)dir;
	return lie_start - written - (written > 4 * MB ? lie_taken : 0);
}

/* A zip file of the scratch folder, with what `fill` puts in it: opened */
static zip *lie_zip(const char *name, void (*fill)(struct zipper *z))
{
	static char path[PATH_MAX];
	struct zipper z;

	snprintf(path, sizeof path, "%s/%s", root, name);
	unlink(path);
	zip_begin(&z, path);
	fill(&z);
	zip_end(&z);
	return zip_open(path);
}

static void fill_half(struct zipper *z) { zip_claims(z, "half.txt", 1ull << 63); }
static void fill_all(struct zipper *z) { zip_claims(z, "all.txt", ~0ull); }
static void fill_wrap(struct zipper *z)
{
	zip_claims(z, "one.txt", 1ull << 62);
	zip_claims(z, "two.txt", 1ull << 62);
	zip_claims(z, "three.txt", (1ull << 62) + 475);
	zip_claims(z, "four.txt", 1ull << 62);
}
static void fill_short(struct zipper *z)
{
	zip_file(z, "first.txt", "whole", 5);
	zip_claims(z, "more than it says.txt", 100);
}
static void fill_true(struct zipper *z) { zip_claims(z, "as it says.txt", sizeof README - 1); }
static void fill_names(struct zipper *z)
{
	zip_file(z, "good.txt", "good", 4);
	zip_file(z, "../up.txt", "out", 3);
	zip_file(z, "a/../../up too.txt", "out", 3);
	zip_file(z, "/rooted.txt", "out", 3);
	zip_file(z, "C:\\drive.txt", "out", 3);
	zip_file(z, "back\\..\\..\\slash.txt", "out", 3);
	zip_file(z, "empty//part.txt", "out", 3);
	zip_add(z, "a link", "/", 1, 0, 1, crc_of(0, (const unsigned char *)"/", 1), true);
}
static void fill_capitals(struct zipper *z)
{
	zip_file(z, "Read Me.txt", "first", 5);
	zip_file(z, "READ ME.TXT", "second", 6);
	zip_file(z, "Read Me.txt", "third", 5);
}
static void fill_short_name(struct zipper *z)
{
	zip_file(z, "A Folder With A Name/in.txt", "in", 2);
	zip_file(z, "a", "short", 5);
}
static void fill_three(struct zipper *z)
{
	zip_seeded(z, "one.bin", 70, 1 * MB);
	zip_seeded(z, "two.bin", 71, 1 * MB);
	zip_seeded(z, "three.bin", 72, 1 * MB);
}
static void fill_large(struct zipper *z) { zip_seeded(z, "large.bin", 73, 12 * MB); }

static int lie_unpack(zip *z, const char *into, bool counted)
{
	static const fop_hooks room = { .free_bytes = lie_room };
	int sys;

	clear(into);
	mkd(into);
	atomic_store(&lie_written, 0);
	sys = z ? zip_unpack(z, "", into, &lie_written, NULL, counted ? &room : NULL) : -1;
	zip_close(z);
	return sys;
}

static void zips_that_lie(void)
{
	char into[PATH_MAX], out1[PATH_MAX], out2[PATH_MAX], out3[PATH_MAX];
	long long bytes = 0;
	long count = 0;
	struct seen *less, *much;
	int sys, held;
	zip *z;

	snprintf(into, sizeof into, "%s/unpacked", root);
	snprintf(out1, sizeof out1, "%s/up.txt", root);
	snprintf(out2, sizeof out2, "%s/up too.txt", root);
	snprintf(out3, sizeof out3, "%s/slash.txt", root);

	/* What it claims */
	z = lie_zip("half.zip", fill_half);
	CK(!z, "a zip file that claims 2^63 bytes for an entry: refused as it is opened, never believed");
	zip_close(z);
	z = lie_zip("all.zip", fill_all);
	CK(!z, "a zip file that claims 2^64 - 1 bytes for an entry: refused as it is opened");
	zip_close(z);
	z = lie_zip("wrap.zip", fill_wrap);
	if (z) zip_sum(z, "", &count, &bytes, NULL);
	CK(!z || bytes == LLONG_MAX, "a zip file whose claimed sizes add up past what a number holds: refused, or too much, never little");
	zip_close(z);

	/* What it unpacks to */
	z = lie_zip("short.zip", fill_short);
	CK(z != NULL, "a zip file whose entry unpacks to more than it claims: opened, since its list reads");
	sys = lie_unpack(z, into, false);
	CK(sys == EILSEQ && atomic_load(&lie_written) <= 5 + 100 && !there(C("more than it says.txt")) && entries_in(into) == 1,
	   "an entry that unpacks to more than it claims: stopped as it passes its size, and nothing of it is left");
	sys = lie_unpack(lie_zip("true.zip", fill_true), into, false);
	snprintf(out1, sizeof out1, "%s/as it says.txt", into);
	CK(!sys && has_text(out1, README), "an entry that unpacks to what it claims: unpacked, whole");

	/* Where its names lead */
	snprintf(out1, sizeof out1, "%s/up.txt", root);
	z = lie_zip("names.zip", fill_names);
	CK(z && zip_refused(z, "") == 7, "names that leave the folder, start at the root or a drive, have an empty part, and a link: each refused by name");
	sys = lie_unpack(z, into, false);
	CK(!sys && entries_in(into) == 1 && !there(out1) && !there(out2) && !there(out3) && !there(C("up.txt")),
	   "the rest of that zip file is unpacked, and nothing is anywhere outside the folder");
	sys = lie_unpack(lie_zip("capitals.zip", fill_capitals), into, false);
	CK(!sys && entries_in(into) == 3, "two entries of one name, and one that differs in capitals only: each kept, none over another");

	/* A file taken out of a folder, beside an entry whose whole path is
	 * shorter than that folder's name: its path is not read past its end
	 * (the address sanitizer's to see, where the check has it) */
	clear(into);
	mkd(into);
	z = lie_zip("short names.zip", fill_short_name);
	sys = z ? zip_unpack(z, "A Folder With A Name/in.txt", into, &lie_written, NULL, NULL) : -1;
	zip_close(z);
	snprintf(out1, sizeof out1, "%s/in.txt", into);
	CK(!sys && has_text(out1, "in") && entries_in(into) == 1, "a file out of a folder in a zip file that has a name shorter than the folder's too: that file alone");

	/* The card's room, looked at again as it fills */
	lie_start = FOP_ROOM_KEPT + 5 * MB / 2;
	lie_taken = 0;
	sys = lie_unpack(lie_zip("three.zip", fill_three), into, true);
	CK(sys == ENOSPC && atomic_load(&lie_written) == 2 * MB && lie_room(NULL, into) >= FOP_ROOM_KEPT,
	   "a card with room for two of three entries: the third is not started, and the kept room is whole");
	lie_start = FOP_ROOM_KEPT + 13 * MB;
	lie_taken = 12 * MB;
	sys = lie_unpack(lie_zip("large.zip", fill_large), into, true);
	CK(sys == ENOSPC && atomic_load(&lie_written) < 12 * MB && !entries_in(into),
	   "a card that fills from elsewhere while a large entry unpacks: seen at the next look, the entry stopped and removed");
	clear(into);


	/* And through the app: the same answers, in the player's words. What
	 * did not work is a notice, read and answered with A. */
	{
		struct zipper liar;

		zip_begin(&liar, C("Books/Says Less.zip"));
		fill_short(&liar);
		zip_end(&liar);
		zip_begin(&liar, C("Books/Says Too Much.zip"));
		fill_half(&liar);
		zip_end(&liar);
	}
	held = entries_in(C("Books"));
	begin();
	go("Books");
	cursor_to("Says Less.zip");
	more(0);
	done();
	after(6);
	answer(A);
	less = look();
	cursor_to("Says Too Much.zip");
	tap(A);
	after(4);
	answer(A);
	much = look();
	more(0);
	done();
	after(4);
	answer(A);
	play();
	CK(!there(C("Books/Says Less")) && entries_in(C("Books")) == held && !strcmp(less->where, C("Books")) &&
	   !strncmp(less->said, DAMAGED, strlen(DAMAGED)),
	   "Extract Here on a zip file whose entry unpacks to more than it claims: said in a notice, and nothing of it is left on the card");
	CK(!strcmp(much->where, C("Books")) && !strcmp(much->said, DAMAGED) && !strcmp(much->cursor, "Says Too Much.zip"),
	   "A on a zip file that claims 2^63 bytes: said in a notice, which takes the next press, and it is not opened");
	CK(!there(C("Books/Says Too Much")) && entries_in(C("Books")) == held, "Extract Here on it: nothing is written");
	CK(parts_left() == 0, "after the zip files that lie: no part left");
}

/* The system stops the app, and tells it to leave, while a job runs (the
 * script's own `pause`, `resume` and `quit`): the job is stopped and waited
 * for in that frame, and every file is whole in one place */
/* Details opened on a file's Information page has every row the list gives
 * it but Information: that row would open the page the player is on. */
static void details_on_information(void)
{
	struct seen *listed, *paged;

	put(C("From My Computer/Plain File.bin"), 33, 4 * KB);

	begin();
	go("From My Computer");
	cursor_to("Plain File.bin");
	more_seen();
	listed = look();
	/* A file Files has no page for opens its Information */
	tap(A);
	more_seen();
	paged = look();
	play();
	CK(!strcmp(listed->menu, "copy move rename info delete"),
	   "Details on a file in the list: Copy, Move, Rename, Information and Delete");
	CK(!strcmp(paged->menu, "copy move rename delete"),
	   "Details on that file's Information page: the same rows without Information, which is the page it is on");
}

/* Send to a Handheld: Details' last row over Delete, where the system can
 * send. The app asks with the paths and says nothing but a refusal: the
 * pages are the system's. */
#define SEND_ONE  4   /* its row for a file: under Copy, Move, Rename and Information */
#define SEND_MANY 2   /* ...and for several: under Copy and Move */
static void send_to_a_handheld(void)
{
	struct seen *no, *file, *folder, *zipped, *inside, *kept;
	struct seen *asked, *other, *refused, *again, *none, *part, *not_sent, *sent, *many, *most, *zero;
	char words[96];

	mkd(C("From My Computer/To Send"));
	mkd(C("From My Computer/To Send/Inner"));
	put(C("From My Computer/To Send/a.bin"), 110, KB);
	put(C("From My Computer/To Send/b.bin"), 111, KB);
	put(C("From My Computer/To Send/c.bin"), 112, KB);
	mkd(C("From My Computer/Too Many"));
	for (int i = 0; i <= ZY_SEND_MOST; i++) put(C("From My Computer/Too Many/%02d.bin", i), 120 + (unsigned)i, 100);

	send_can = false;
	begin();
	go("From My Computer/To Send");
	cursor_to("a.bin");
	more_seen();
	no = look();
	play();
	CK(!strcmp(no->menu, "copy move rename info delete"), "where the system cannot send: no row Send to a Handheld in Details");

	send_can = true;
	begin();
	cursor_to("Roms");
	more_seen();
	kept = look();
	go("From My Computer/To Send");
	cursor_to("Inner");
	more_seen();
	folder = look();
	cursor_to("a.bin");
	more_seen();
	file = look();
	back();
	cursor_to("Homebrew Pack.zip");
	more_seen();
	zipped = look();
	enter();
	cursor_to("Read Me.txt");
	more_seen();
	inside = look();
	play();
	CK(!strcmp(file->menu, "copy move rename info send delete") && !strcmp(folder->menu, "copy move rename info send delete"),
	   "where it can: Send to a Handheld after Information, over Delete, on a file and on a folder");
	CK(!strcmp(zipped->menu, "extract copy move rename info send delete"), "and on a zip file, under its Extract Here");
	CK(!strcmp(kept->menu, "copy info send"), "and on a folder the system keeps, which a send does not change");
	CK(!strcmp(inside->menu, "copy info"), "inside a zip file: no Send to a Handheld");
	/* With no such row, the presses under this would take Delete */
	if (strcmp(file->menu, "copy move rename info send delete")) {
		send_can = false;
		return;
	}

	/* One item: its answer to another number first, then its own */
	send_asks = 0;
	begin();
	go("From My Computer/To Send");
	cursor_to("a.bin");
	more(SEND_ONE);
	more_seen();
	asked = look();
	then(send_other);
	more_seen();
	other = look();
	then(send_refused);
	after(8);
	answer(B);
	refused = look();
	more_seen();
	again = look();
	play();
	CK(send_asks == 1 && send_n == 1 && !strcmp(send_path[0], C("From My Computer/To Send/a.bin")),
	   "Send to a Handheld on one file: the system is asked once, for exactly its whole path");
	CK(!strcmp(asked->menu, "copy move rename info delete"), "while the system has not answered: the row is not there");
	CK(!*other->said && !strcmp(other->menu, "copy move rename info delete"),
	   "an answer with another number: nothing is said, and the app still waits for its own");
	CK(!strcmp(refused->said, "The system could not send it."), "the system refused it: a notice says so");
	CK(!strcmp(again->menu, "copy move rename info send delete"), "and after an answer the row is there again");

	/* Three selected, asked for four times: each answer in turn */
	send_asks = 0;
	begin();
	go("From My Computer/To Send");
	cursor_to("Inner");
	pick();
	cursor_to("a.bin");
	pick();
	cursor_to("c.bin");
	pick();
	more(SEND_MANY);
	then(send_none);
	none = look();
	more(SEND_MANY);
	then(send_part);
	part = look();
	more(SEND_MANY);
	then(send_refused);
	after(8);
	answer(B);
	not_sent = look();
	more(SEND_MANY);
	then(send_sent);
	sent = look();
	play();
	CK(send_asks == 4 && send_n == 3 && sent_path(C("From My Computer/To Send/Inner")) &&
	   sent_path(C("From My Computer/To Send/a.bin")) && sent_path(C("From My Computer/To Send/c.bin")),
	   "Send to a Handheld on two files and a folder selected with Y: the system is asked for the three paths");
	CK(!*none->said && none->nsel == 3, "nothing was sent: nothing is said, and the three are still selected");
	CK(!*part->said && part->nsel == 3, "some of it was sent: nothing is said, and the three are still selected");
	CK(!strcmp(not_sent->said, "The system could not send them.") && not_sent->nsel == 3,
	   "the system refused them: a notice says so, and the three are still selected");
	CK(!strcmp(sent->said, not_sent->said) && sent->nsel == 0, "all of it was sent: nothing more is said, and nothing is selected");

	/* One more than a request takes; then one of them left out with Y */
	send_asks = 0;
	begin();
	go("From My Computer/Too Many");
	tap(START);
	taps(DOWN, 4);
	tap(A);
	more(SEND_MANY);
	after(DETAILS_LEAVES + 8);
	answer(B);
	many = look();
	tap(Y);
	more(SEND_MANY);
	most = look();
	play();
	snprintf(words, sizeof words, "One send takes %d items at most.", ZY_SEND_MOST);
	CK(!strcmp(many->said, words) && many->nsel == ZY_SEND_MOST + 1,
	   "one item more than a send takes: a notice with the number, and all of them still selected");
	CK(send_asks == 1 && send_n == ZY_SEND_MOST && most->nsel == ZY_SEND_MOST,
	   "and the system was not asked for them: only for as many as it takes, once one was left out");

	/* The system takes no request */
	send_asks = 0;
	send_no = true;
	begin();
	go("From My Computer/To Send");
	cursor_to("a.bin");
	more(SEND_ONE);
	after(DETAILS_LEAVES + 8);
	answer(B);
	more_seen();
	zero = look();
	play();
	CK(!send_asks && !strcmp(zero->said, "The system could not send it.") && !strcmp(zero->menu, "copy move rename info send delete"),
	   "the system takes no request: a notice says so, and the row is still there");
	send_can = send_no = false;
}

/* What a job leaves out is said in a notice, with how many: a link in a
 * folder that is copied, or moved to another card (never followed, and never
 * taken from where it is), and the entries of a zip file that are refused by name. And a
 * folder at the card's top that cannot be read fails the copy of it: it is
 * not an empty folder that was copied. */
static void items_left_out(void)
{
	struct seen *copied, *moved, *near, *unpacked, *unread;
	struct zipper z;
	struct stat st;

	mkd(C("From My Computer/Into A"));
	mkd(C("From My Computer/Into B"));
	mkd(C("From My Computer/Mixed"));
	put(C("From My Computer/Mixed/a.bin"), 31, 4 * KB);
	if (symlink("a.bin", C("From My Computer/Mixed/a link"))) die("symlink", "a link");
	zip_begin(&z, C("From My Computer/Into A/odd names.zip"));
	fill_names(&z);
	zip_end(&z);

	begin();
	go("From My Computer");
	cursor_to("Mixed");
	more(0);
	go("From My Computer/Into A");
	tap(START);
	done();
	after(8);
	answer(B);
	copied = look();
	play();
	CK(strstr(copied->said, "1 item was left out and stays where it was") != NULL,
	   "a folder with a link in it, copied: the notice says that 1 item was left out and stays where it was");
	CK(is(C("From My Computer/Into A/Mixed/a.bin"), 31, 4 * KB) && lstat(C("From My Computer/Into A/Mixed/a link"), &st) &&
	   !lstat(C("From My Computer/Mixed/a link"), &st) && S_ISLNK(st.st_mode),
	   "and the copy has the file and not the link, which is where it was");

	begin();
	go("From My Computer");
	cursor_to("Mixed");
	more(1);
	go("From My Computer/Into B");
	tap(START);
	done();
	after(8);
	answer(B);
	moved = look();
	two_places = true;
	play();
	two_places = false;
	CK(strstr(moved->said, "1 item was left out and stays where it was") != NULL,
	   "the same folder moved to another card: the notice says that 1 item was left out and stays where it was");
	CK(is(C("From My Computer/Into B/Mixed/a.bin"), 31, 4 * KB) && !there(C("From My Computer/Mixed/a.bin")) &&
	   !lstat(C("From My Computer/Mixed/a link"), &st) && S_ISLNK(st.st_mode) && parts_left() == 0,
	   "and the file moved, the link is still in the folder it was in, and that folder stays for it");

	/* In one card the folder is moved by one rename, with all that is in it */
	mkd(C("From My Computer/Near"));
	put(C("From My Computer/Near/a.bin"), 33, 4 * KB);
	if (symlink("a.bin", C("From My Computer/Near/a link"))) die("symlink", "a link");
	begin();
	go("From My Computer");
	cursor_to("Near");
	more(1);
	go("From My Computer/Into B");
	tap(START);
	done();
	near = look();
	play();
	CK(!strstr(near->said, "left out") && is(C("From My Computer/Into B/Near/a.bin"), 33, 4 * KB) &&
	   !lstat(C("From My Computer/Into B/Near/a link"), &st) && S_ISLNK(st.st_mode) && lstat(C("From My Computer/Near"), &st),
	   "a folder with a link in it moved in one card: all of it went, nothing is said to be left out");

	begin();
	go("From My Computer/Into A");
	cursor_to("odd names.zip");
	more(0);
	done();
	after(8);
	answer(B);
	unpacked = look();
	play();
	CK(strstr(unpacked->said, "7 items were left out and stay where they were") != NULL,
	   "a zip file with seven names that are refused, unpacked: the notice says that 7 items were left out");
	CK(has_text(C("From My Computer/Into A/odd names/good.txt"), "good") && there(C("From My Computer/Into A/odd names.zip")),
	   "and the entry with a good name is unpacked, the zip file where it was");

	/* The same out of a zip file by Copy: what is refused in the folder that
	 * is copied is said, and no more. The rest of the zip was not asked for. */
	zip_begin(&z, C("From My Computer/Into A/odd pack.zip"));
	zip_file(&z, "Odd Pack/good.txt", "good", 4);
	zip_file(&z, "Odd Pack/bad:name.txt", "out", 3);
	zip_file(&z, "Odd Pack/Deep/bad?.txt", "out", 3);
	zip_add(&z, "Odd Pack/a link", "/", 1, 0, 1, crc_of(0, (const unsigned char *)"/", 1), true);
	zip_file(&z, "Plain/good.txt", "good", 4);
	zip_file(&z, "bad*.txt", "out", 3);
	zip_end(&z);
	for (int pass = 0; pass < 3; pass++) {
		/* Into a folder, to the card's top, and the folder with nothing
		 * refused in it */
		const char *folder = pass < 2 ? "Odd Pack" : "Plain", *to = pass == 1 ? "" : "From My Computer/Into B";

		begin();
		go("From My Computer/Into A");
		cursor_to("odd pack.zip");
		enter();
		cursor_to(folder);
		more(0);
		go(to);
		tap(START);
		done();
		if (pass < 2) {
			after(8);
			answer(B);
		}
		unpacked = look();
		play();
		if (pass < 2) {
			CK(!strcmp(unpacked->said, "Copied \u201cOdd Pack\u201d. 3 items were left out and stay where they were."),
			   pass ? "a folder copied out of a zip file to the card's top: the notice says how many of its entries were left out"
			        : "a folder copied out of a zip file: the notice says how many of its entries were left out, and not the zip's others");
		} else {
			CK(!strcmp(unpacked->said, "Copied \u201cPlain\u201d"), "a folder of that zip file with nothing refused in it: copied, and no word of the rest");
		}
	}
	CK(has_text(C("From My Computer/Into B/Odd Pack/good.txt"), "good") && has_text(C("Odd Pack/good.txt"), "good") &&
	   entries_in(C("Odd Pack")) == 1 && parts_left() == 0, "and the entries with good names are there, no part left");

	/* Root reads every folder: nothing to try as root */
	if (geteuid() != 0) {
		/* The run before is over: with it the card's top takes a folder again */
		end();
		mkd(C("Locked"));
		put(C("Locked/in.bin"), 32, KB);
		if (chmod(C("Locked"), 0)) die("chmod", "Locked");
		begin();
		cursor_to("Locked");
		more(0);
		go("From My Computer/Into B");
		tap(START);
		done();
		after(8);
		answer(B);
		unread = look();
		play();
		if (chmod(C("Locked"), 0755)) die("chmod", "Locked");
		CK(!strstr(unread->said, "Copied") && !there(C("From My Computer/Into B/Locked")),
		   "a folder at the card's top that cannot be read: its copy fails and says so, and no empty folder of its name is made");
	}
}

/* What was unpacked is in a part folder, and is moved from there by what a
 * reading of that folder finds; then the part folder goes with all in it. A
 * reading that stops before the end is no list of it: nothing is said to be
 * copied, and nothing of it is left under a real name. */
static void a_part_folder_not_read_whole(void)
{
	struct seen *some, *none;
	struct zipper z;

	mkd(C("From My Computer/Into C"));
	mkd(C("From My Computer/Into D"));
	zip_begin(&z, C("From My Computer/Into C/three.zip"));
	zip_seeded(&z, "one.bin", 34, 4 * KB);
	zip_seeded(&z, "two.bin", 35, 4 * KB);
	zip_seeded(&z, "Inner Pack/in.bin", 36, 4 * KB);
	zip_end(&z);

	/* Two files: "." and ".." and one of them are read, and then no more */
	begin();
	go("From My Computer/Into C");
	cursor_to("three.zip");
	enter();
	cursor_to("one.bin");
	pick();
	pick();
	more(0);
	go("From My Computer/Into D");
	tap(START);
	done();
	after(8);
	answer(B);
	some = look();
	unread_at = 4;
	atomic_store(&reads, 0);
	play();
	unread_at = 0;
	CK(atomic_load(&reads) >= 4 && !strncmp(some->said, "The card did not take it.", 25),
	   "two files out of a zip file, and a card that stops while what was unpacked is read: said in a notice, and not as copied");
	CK(entries_in(C("From My Computer/Into D")) == 0 && there(C("From My Computer/Into C/three.zip")) && parts_left() == 0,
	   "and none of the two is there alone, no part is left, and the zip file is where it was");

	/* A folder to the card's top, with none of it read */
	begin();
	go("From My Computer/Into C");
	cursor_to("three.zip");
	enter();
	cursor_to("Inner Pack");
	more(0);
	go("");
	tap(START);
	done();
	after(8);
	answer(B);
	none = look();
	unread_at = 1;
	atomic_store(&reads, 0);
	play();
	unread_at = 0;
	CK(atomic_load(&reads) >= 1 && !strncmp(none->said, "The card did not take it.", 25) && !there(C("Inner Pack")) && parts_left() == 0,
	   "a folder out of a zip file to the card's top, and nothing of what was unpacked can be read: said in a notice, and no empty folder of its name is left");
}

/* The part folder of an unpack that the power stopped, and what the next
 * listing does with it. Where the power went between the sync of a moved
 * entry and the sync of the part folder, the card has the entry under both
 * names, over the same clusters: to remove the one is to damage the other
 * (fops-check.c, One file under two names). A link stands for that here. */
static void a_part_folder_left(void)
{
#define INTO(rest) "From My Computer/Into F/" rest
#define LEFT(rest) INTO(FOP_PART_PREFIX rest)
#define ASIDE_OF(name) "." name ".zyperos-kept"
#define STAYS "A damaged file stays, and its folder with it. Deleting it could harm your other files."
	struct seen *deleted;
	place at = { .n = 2, .zip = -1 };
	entries l;
	bool whole, hidden = true;

	mkd(C("From My Computer/Into F"));
	put(C(INTO("landed.bin")), 38, 4 * KB);
	mkd(C(INTO("Pack 2")));
	put(C(INTO("Pack 2/in.bin")), 39, 4 * KB);
	mkd(C(INTO("Merged")));
	put(C(INTO("Merged/deep.bin")), 40, 4 * KB);
	put(C(INTO("Merged/more.bin")), 44, 4 * KB);
	put(C(INTO("kid.bin")), 41, 4 * KB);

	/* A file; a folder that went whole, beside one of its name; a file in a
	 * folder that was put into the one there; and one of a folder that was
	 * unpacked into the folder made for it */
	mkd(C(LEFT("aa0001")));
	if (link(C(INTO("landed.bin")), C(LEFT("aa0001/landed.bin")))) die("link", "landed.bin");
	mkd(C(LEFT("aa0002")));
	mkd(C(LEFT("aa0002/Pack")));
	if (link(C(INTO("Pack 2/in.bin")), C(LEFT("aa0002/Pack/in.bin")))) die("link", "in.bin");
	mkd(C(LEFT("aa0003")));
	mkd(C(LEFT("aa0003/Merged")));
	if (link(C(INTO("Merged/deep.bin")), C(LEFT("aa0003/Merged/deep.bin")))) die("link", "deep.bin");
	put(C(LEFT("aa0003/Merged/rest.bin")), 45, 4 * KB);
	mkd(C(LEFT("aa0004")));
	mkd(C(LEFT("aa0004/Inner")));
	if (link(C(INTO("kid.bin")), C(LEFT("aa0004/Inner/kid.bin")))) die("link", "kid.bin");
	/* And one that got nothing to its place, with a name that is there */
	mkd(C(LEFT("aa0005")));
	put(C(LEFT("aa0005/landed.bin")), 42, 2 * KB);
	mkd(C(LEFT("aa0005/Pack 2")));
	put(C(LEFT("aa0005/Pack 2/other.bin")), 43, 2 * KB);

	begin();
	go("From My Computer/Into F");
	play();
	whole = is(C(INTO("landed.bin")), 38, 4 * KB) && is(C(INTO("Pack 2/in.bin")), 39, 4 * KB) && is(C(INTO("Merged/deep.bin")), 40, 4 * KB) &&
	        is(C(INTO("kid.bin")), 41, 4 * KB);
	CK(whole && is(C(INTO(ASIDE_OF("landed.bin"))), 38, 4 * KB) && is(C(INTO(ASIDE_OF("kid.bin"))), 41, 4 * KB) &&
	   is(C(INTO("Merged/" ASIDE_OF("deep.bin"))), 40, 4 * KB),
	   "a part folder with files that can be the folder's under a second name: the listing puts each aside, hidden, beside the file it is of");
	CK(is(C(INTO(ASIDE_OF("Pack 2") "/in.bin")), 39, 4 * KB), "and a folder that went whole as one, with what is in it as it was");
	CK(entries_in(C("From My Computer/Into F")) == 7 && parts_left() == 0, "and what is left of the part folders is removed, also where a name in one is there");

	/* Never listed, with Hidden Files on too */
	if (!dir_read(NULL, C("From My Computer/Into F"), &at, true, &l)) die("list", "Into F");
	for (int i = 0; i < l.n; i++) hidden = hidden && !strstr(l.e[i].name, "zyperos-kept");
	CK(hidden && l.n == 4, "a name put aside is not listed, whatever Hidden Files says");
	entries_free(&l);

	/* The folder deleted: what is put aside stays, and what it is the second
	 * name of is put aside beside it */
	begin();
	go("From My Computer");
	cursor_to("Into F");
	more_delete();
	tap(RIGHT);
	answer(A);
	done();
	after(8);
	answer(B);
	deleted = look();
	play();
	CK(noticed(deleted, "more.delete", STAYS) && has(deleted, "Into F"), "that folder deleted: a notice says why it is still there");
	CK(entries_in(C("From My Computer/Into F")) == 7 && entries_in(C(INTO("Merged"))) == 2 && is(C(INTO(ASIDE_OF("landed.bin"))), 38, 4 * KB) &&
	   is(C(INTO("Merged/" ASIDE_OF("deep.bin"))), 40, 4 * KB) && is(C(INTO(ASIDE_OF("Pack 2") "/in.bin")), 39, 4 * KB),
	   "and all that could go is gone, and nothing that was put aside");
	CK(is(C(INTO(ASIDE_OF("landed.bin") "2")), 38, 4 * KB) && is(C(INTO(ASIDE_OF("kid.bin") "2")), 41, 4 * KB) &&
	   is(C(INTO("Merged/" ASIDE_OF("deep.bin") "2")), 40, 4 * KB) && is(C(INTO(ASIDE_OF("Pack 2") "2/in.bin")), 39, 4 * KB) &&
	   !there(C(INTO("landed.bin"))) && !there(C(INTO("Pack 2"))),
	   "and each entry that had a second name put aside is hidden beside it, its data not freed");
	clear(C("From My Computer/Into F"));
#undef INTO
#undef LEFT
#undef ASIDE_OF
#undef STAYS
}

/* A job that fails after a name was given: the card has it, so the notice
 * does not say that nothing was changed. The card takes the rename and does
 * not confirm the folder. */
static void a_name_not_confirmed(void)
{
	struct seen *unzipped, *moved;
	struct zipper z;

	mkd(C("From My Computer/Into E"));
	put(C("From My Computer/Into E/moved.bin"), 37, 4 * KB);
	write_all(C("From My Computer/over.txt"), "was here", 8);
	zip_begin(&z, C("From My Computer/Into E/over.zip"));
	zip_file(&z, "over.txt", "out of the zip", 14);
	zip_end(&z);

	begin();
	go("From My Computer/Into E");
	cursor_to("over.zip");
	enter();
	cursor_to("over.txt");
	more(0);
	go("From My Computer");
	tap(START);
	tap(RIGHT);
	answer(A);
	done();
	after(8);
	answer(B);
	unzipped = look();
	unconfirmed_at = 1;
	atomic_store(&syncs, 0);
	play();
	CK(has_text(C("From My Computer/over.txt"), "out of the zip") && parts_left() == 0 &&
	   !strcmp(unzipped->said, "The card did not take it. Check the card and try again. Some of it was copied. The rest is where it was."),
	   "a file out of a zip file over one that is there, not confirmed by the card: the notice does not say that nothing was changed");

	begin();
	go("From My Computer/Into E");
	cursor_to("moved.bin");
	more(1);
	go("From My Computer");
	tap(START);
	done();
	after(8);
	answer(B);
	moved = look();
	atomic_store(&syncs, 0);
	play();
	unconfirmed_at = 0;
	CK(is(C("From My Computer/moved.bin"), 37, 4 * KB) &&
	   !strcmp(moved->said, "The card did not take it. Check the card and try again. Some of it was moved. The rest is where it was."),
	   "one file moved, and its new folder not confirmed: the notice does not say that nothing was changed");
}

/* What the page says where there is no card to list, on the screen where it
 * has the least room: the square one */
static void no_card_to_list(void)
{
	static const struct { const char *words, *what, *fits; } SAYS[] = {
		{ "Files is not allowed to open the card. Remove Files and install it again.",
		  "Files put on without the card in what it may use: the page says that it is not allowed, and what to do",
		  "and it fits its place on two lines, on the square screen" },
		{ "No card found. Put the card in, or restart the handheld.", "Files allowed the card and none there: the page says that no card was found, and what to do",
		  "and it fits its place on two lines there too" },
	};
	char facts[PATH_MAX];

	if (snprintf(facts, sizeof facts, "%s/../../sdk/facts/r36splus.txt", getenv("ZY_APP_DIR")) >= (int)sizeof facts) die("path", "facts");
	if (!there(facts)) die("no such", facts);
	for (int i = 0; i < 2; i++) {
		struct seen *s;
		int w, lines;

		not_allowed = !i;
		no_card = i;
		setenv("ZY_FACTS", facts, 1);
		begin();
		s = look();
		play();
		CK(!s->count && !strcmp(files_none(app), SAYS[i].words), SAYS[i].what);
		w = zy_screen_of(app->app)->units_w - 2 * ZY_MARGIN;
		{
			const zy_text_role role = files_none_role(app, w);
			const zy_color ink = { 0, 0, 0, 255 };
			const int one = zy_text_box(app->app, role, ZY_MARGIN, 380, w, ZY_TEXT_CENTER | ZY_TEXT_MEASURE, ink, "A");

			lines = zy_text_box(app->app, role, ZY_MARGIN, 380, w, ZY_TEXT_CENTER | ZY_TEXT_MEASURE, ink, files_none(app)) / (one ? one : 1);
		}
		CK(w == 768 - 2 * ZY_MARGIN && lines >= 1 && lines <= 2, SAYS[i].fits);
	}
	unsetenv("ZY_FACTS");
	not_allowed = no_card = false;
}

#define CFG     "# Moss Quest\r\nfullscreen = true\r\nvolume = 80\r\nname = \"moss\"\r\n"

/* From the folder's list, with the cursor on the file: its text page, then its lines */
static void edit_it(void)
{
	tap(A);
	tap(A);
}

/* Whether the foot names a key, with this word where one is given */
static bool foot_has(const struct seen *s, const char *key, const char *word)
{
	char part[64];

	snprintf(part, sizeof part, "|%s=%s", key, word ? word : "");
	return strstr(s->foot, part) != NULL;
}

/* X, Y and START each pressed once where the script is: those that have
 * nothing to do there say no, and none is silent */
struct deny {
	const char *page;
	struct seen *s[3];
	int n;
};
static struct deny denies[8];
static int ndenies;

static void say_no(const char *page, int one, int two, int three)
{
	const int b[3] = { one, two, three };
	struct deny *d = &denies[ndenies++];

	d->page = page;
	d->n = 0;
	for (int i = 0; i < 3 && b[i] >= 0; i++) {
		tap(b[i]);
		d->s[d->n++] = look();
	}
}

static void said_no(void)
{
	char what[160];

	for (int i = 0; i < ndenies; i++) {
		bool all = true;

		for (int k = 0; k < denies[i].n; k++) all = all && denies[i].s[k]->sound == ZY_SOUND_DENY;
		snprintf(what, sizeof what, "%s: X, Y and START say no where they have nothing to do, and none is silent", denies[i].page);
		CK(all, what);
	}
	ndenies = 0;
}

static void keys_say_what_they_do(void)
{
	struct seen *file, *folder, *none, *list, *opened, *shut, *edit_opened, *edit_shut, *found;

	/* The run before is over: with it the card's top takes a folder again */
	end();
	/* What is carried is put down in a folder: A opens one, and nothing
	 * else, and the foot says so */
	mkd(C("Keys Here"));
	mkd(C("Keys Here/Below"));
	mkd(C("Keys Here/Below/Empty"));
	put(C("Keys Here/game.gba"), 140, 4 * KB);
	write_all(C("Keys Here/lines.cfg"), CFG, strlen(CFG));
	put_png(C("Keys Here/shot.png"), 64, 48, 7);
	begin();
	go("Keys Here");
	cursor_to("game.gba");
	list = look();
	more(0);
	file = look();
	cursor_to("Below");
	folder = look();
	enter();
	cursor_to("Empty");
	enter();
	none = look();
	play();
	CK(foot_has(list, "X", NULL) && foot_has(list, "START", NULL), "a list: the foot names its keys");
	CK(!foot_has(file, "A", NULL) && !foot_has(none, "A", NULL) && foot_has(file, "Y", "Cancel"),
	   "with something carried the foot has no A on a file, nor in an empty folder: A says no there");
	CK(foot_has(folder, "A", "Open"), "and has it on a folder, which A opens");

	begin();
	go("Keys Here");
	tap(START);
	opened = look();
	say_no("Options", X, Y, -1);
	tap(START);
	shut = look();
	tap(START);
	taps(DOWN, 2);
	tap(A);
	say_no("Sort By", X, Y, START);
	tap(B);
	tap(B);
	cursor_to("game.gba");
	tap(A);
	say_no("Information", Y, START, -1);
	play();
	CK(opened->panel == P_OPTS && shut->panel == P_NONE, "START opens Options and closes it");
	said_no();

	begin();
	go("Keys Here");
	cursor_to("lines.cfg");
	tap(A);
	say_no("a text page", Y, START, -1);
	tap(B);
	cursor_to("shot.png");
	tap(A);
	say_no("a picture", Y, START, -1);
	play();
	said_no();

	begin();
	go("Keys Here");
	cursor_to("lines.cfg");
	edit_it();
	tap(START);
	edit_opened = look();
	say_no("the editor's Options", X, Y, -1);
	tap(START);
	edit_shut = look();
	/* Closed by B where START did not */
	tap(B);
	play();
	CK(edit_opened->panel == P_EDIT && edit_shut->panel == P_NONE && edit_shut->edit == 1, "START opens the editor's Options and closes it, as the list's");
	said_no();
	begin();
	go("Keys Here");
	cursor_to("lines.cfg");
	edit_it();
	tap(START);
	tap(DOWN);
	tap(A);
	type("volume");
	typed(START);
	say_no("the editor with Find's matches marked", Y, -1, -1);
	found = look();
	play();
	CK(!foot_has(found, "Y", NULL), "and the foot has no Y there");
	said_no();
}

/* X on a search's result is Details for that result, where it is */
static void details_on_a_result(void)
{
	struct seen *on, *kept, *picked, *named, *info, *back_, *edited, *pic, *gone_;

	/* The run before is over: with it the card's top takes a folder again */
	end();
	mkd(C("From My Computer/Into G"));
	mkd(C("Put Here"));
	write_all(C("From My Computer/Into G/zebra note.txt"), CFG, strlen(CFG));
	put(C("From My Computer/Into G/zebra.gba"), 130, 4 * KB);
	put_png(C("From My Computer/Into G/zebra.png"), 64, 48, 5);
	put_png(C("From My Computer/zebra other.png"), 64, 48, 6);
	put(C("Roms/Ports/zebra.sh"), 131, KB);
	/* The row is looked for anew each time: a run before it changed the card */
#define FOUND(name) do { begin(); tap(START); tap(DOWN); tap(A); type("zebra"); typed(START); taps(DOWN, found_row("zebra", name)); } while (0)
	FOUND("zebra.gba");
	more_seen();
	on = look();
	play();
	CK(!strcmp(on->menu, "copy move rename info delete") && on->view == V_SEARCH && foot_has(on, "X", NULL) && !strcmp(on->cursor, "zebra.gba"),
	   "X on a search's result opens Details for it, with the rows its folder's list gives it, and the foot names X");
	/* The rest is about a panel that opens */
	if (!*on->menu) return;
	FOUND("zebra.sh");
	more_seen();
	kept = look();
	play();
	if (geteuid())
		CK(!strcmp(kept->menu, "copy info") && !strcmp(kept->note, PORTS), "a result in a folder the system keeps: Copy and Information, with the reason of the folder it is in");

	/* Copy: picked up from where it is, and the player back where the
	 * search was asked */
	FOUND("zebra.gba");
	more(0);
	picked = look();
	go("Put Here");
	tap(START);
	done();
	play();
	CK(!strcmp(picked->where, card) && picked->view == V_LIST && is(C("Put Here/zebra.gba"), 130, 4 * KB) && is(C("From My Computer/Into G/zebra.gba"), 130, 4 * KB),
	   "Copy on a result: it is carried from its folder, and the list is the one the search was asked in");
	/* One result of each name in the runs under this one */
	if (unlink(C("Put Here/zebra.gba"))) die("unlink", "zebra.gba");

	/* Rename: done in its folder, which is then the list */
	FOUND("zebra.gba");
	more(2);
	type("zebra two");
	typed(START);
	done();
	named = look();
	play();
	CK(is(C("From My Computer/Into G/zebra two.gba"), 130, 4 * KB) && !there(C("From My Computer/Into G/zebra.gba")) &&
	   !strcmp(named->where, C("From My Computer/Into G")) && !strcmp(named->cursor, "zebra two.gba"),
	   "Rename on a result: its own folder's file has the new name, and that folder is the list, with the cursor on it");

	/* Information, and B back to the results */
	FOUND("zebra two.gba");
	more(3);
	info = look();
	tap(B);
	back_ = look();
	play();
	CK(info->view == V_INFO && back_->view == V_SEARCH && back_->count == 5 && !strcmp(back_->cursor, "zebra two.gba"),
	   "Information on a result, and B: the results again, the cursor where it was");
	/* A picture's page is of that one picture: the others are elsewhere */
	FOUND("zebra.png");
	more(3);
	tap(A);
	tap(RIGHT);
	pic = look();
	tap(B);
	back_ = look();
	play();
	CK(pic->view == V_PIC && pic->sound == ZY_SOUND_EDGE && back_->view == V_SEARCH, "a result's picture shown from its Information: that one, with none beside it");

	/* Edit, a save, and back: the save read its folder anew under the page */
	FOUND("zebra note.txt");
	more(0);
	taps(DOWN, 1);
	tap(A);
	tap(START);
	tap(A);
	done();
	edited = look();
	tap(B);
	tap(B);
	back_ = look();
	play();
	CK(edited->edit == 2 && has_text(C("From My Computer/Into G/zebra note.txt"), "# Moss Quest\r\nfullscreen = false\r\nvolume = 80\r\nname = \"moss\"\r\n"),
	   "Edit on a result: its lines, and Save puts them in its file");
	CK(back_->view == V_SEARCH && has(back_, "zebra note.txt") && has(back_, "zebra.sh") && !strcmp(back_->cursor, "zebra note.txt"),
	   "and B from its page is the results, searched again");

	/* Delete, with its question */
	FOUND("zebra two.gba");
	more_delete();
	tap(RIGHT);
	answer(A);
	done();
	gone_ = look();
	play();
	CK(!there(C("From My Computer/Into G/zebra two.gba")) && there(C("From My Computer/Into G/zebra.png")) && !strcmp(gone_->where, C("From My Computer/Into G")),
	   "Delete on a result: that file goes and no other, and its folder is the list");
#undef FOUND
}

static void ask_here_by_another(void)
{
	if (unlink(C("Ask Here/lines.cfg"))) die("unlink", "lines.cfg");
	write_all(C("Ask Here/lines.cfg"), "theirs\r\n", 8);
}

/* The questions whose two answers both do something: B goes back to where
 * they were asked, and nothing starts */
static void b_is_no_answer(void)
{
	struct seen *carried, *open_, *stale;

	/* The run before is over: with it the card's top takes a folder again */
	end();
	mkd(C("Ask Here"));
	mkd(C("Ask Here/In"));
	put(C("Ask Here/one.sav"), 150, 4 * KB);
	put(C("Ask Here/In/one.sav"), 151, 4 * KB);
	write_all(C("Ask Here/lines.cfg"), CFG, strlen(CFG));

	begin();
	go("Ask Here");
	cursor_to("one.sav");
	more(1);
	go("Ask Here/In");
	tap(START);
	answer(B);
	carried = look();
	play();
	CK(entries_in(C("Ask Here/In")) == 1 && is(C("Ask Here/In/one.sav"), 151, 4 * KB) && is(C("Ask Here/one.sav"), 150, 4 * KB) &&
	   foot_has(carried, "Y", "Cancel") && !carried->busy && !strcmp(carried->where, C("Ask Here/In")) && parts_left() == 0,
	   "Name Already Here, and B: nothing is put down or replaced, and what is carried is still carried");

	begin();
	go("Ask Here");
	cursor_to("lines.cfg");
	edit_it();
	tap(DOWN);
	tap(A);
	tap(B);
	answer(B);
	open_ = look();
	play();
	CK(has_text(C("Ask Here/lines.cfg"), CFG) && !there(C("Ask Here/lines.cfg.old")) && open_->edit == 2 && foot_has(open_, "Y", NULL),
	   "leaving a changed text, and B: nothing is saved, and the lines are open with their change");

	/* As it was, whatever the run before did */
	if (unlink(C("Ask Here/lines.cfg"))) die("unlink", "lines.cfg");
	write_all(C("Ask Here/lines.cfg"), CFG, strlen(CFG));
	begin();
	go("Ask Here");
	cursor_to("lines.cfg");
	edit_it();
	tap(DOWN);
	tap(A);
	then(ask_here_by_another);
	tap(START);
	tap(A);
	answer(B);
	stale = look();
	play();
	CK(has_text(C("Ask Here/lines.cfg"), "theirs\r\n") && !there(C("Ask Here/lines 2.cfg")) && stale->edit == 2 && foot_has(stale, "Y", NULL),
	   "File Changed, and B: no copy is saved and nothing is replaced, and the lines are open with their change");
}

/* With something carried START puts it down, and X, which is Details
 * everywhere, does nothing */
static void start_puts_down(void)
{
	struct seen *set, *no, *dead, *down, *free_;

	/* The run before is over: with it the card's top takes a folder again */
	end();
	mkd(C("Put Down"));
	mkd(C("Put Down/In"));
	put(C("Put Down/one.sav"), 160, 4 * KB);

	begin();
	go("Put Down");
	cursor_to("one.sav");
	more(0);
	go("Put Down/In");
	tap(START);
	set = look();
	play();
	CK(is(C("Put Down/In/one.sav"), 160, 4 * KB) && is(C("Put Down/one.sav"), 160, 4 * KB) && parts_left() == 0,
	   "with something carried START puts it down");
	CK(set->panel == P_NONE, "with something carried START does not open Options");

	/* X, and START where the tray's button is dead; Y, and the hands are free */
	begin();
	go("Put Down");
	cursor_to("one.sav");
	more(0);
	go("Put Down/In");
	tap(X);
	no = look();
	go("");
	tap(START);
	dead = look();
	tap(Y);
	down = look();
	tap(START);
	free_ = look();
	play();
	CK(no->sound == ZY_SOUND_DENY && !no->busy && !foot_has(no, "X", NULL) && !foot_has(no, "START", NULL) &&
	   entries_in(C("Put Down/In")) == 1,
	   "with something carried X says no and the foot names no X, nor START for Options");
	CK(dead->sound == ZY_SOUND_DENY && dead->panel == P_NONE && *dead->why && !there(C("one.sav")),
	   "START where the tray's button is dead says no, with the reason in the tray, and does not open Options either");
	CK(foot_has(down, "START", "Options") && free_->panel == P_OPTS, "with the hands free START opens Options as before");
}

static void pause_and_quit(void)
{
	struct seen *paused;
	bool whole;

	begin();
	go("Videos");
	cursor_to("ZyperOS Tour.mp4");
	more(0);
	go("Saves");
	gate_set(3);
	tap(START);
	after(10);
	line("pause");
	paused = look();
	line("resume");
	play();
	gate_set(0);
	whole = !there(C("Saves/ZyperOS Tour.mp4")) || is(C("Saves/ZyperOS Tour.mp4"), 22, 6 * MB);
	CK(!paused->busy && whole && is(C("Videos/ZyperOS Tour.mp4"), 22, 6 * MB) && parts_left() == 0,
	   "a pause while a copy runs: the job is stopped and waited for before the app is, whole files only, no part");

	if (there(C("Saves/ZyperOS Tour.mp4"))) unlink(C("Saves/ZyperOS Tour.mp4"));
	begin();
	go("Videos");
	cursor_to("ZyperOS Tour.mp4");
	more(0);
	go("Saves");
	gate_set(3);
	tap(START);
	after(10);
	line("quit");
	after(30);
	tap(B);
	play();
	gate_set(0);
	CK(left, "a quit while a copy runs: the app leaves in that frame");
	whole = !there(C("Saves/ZyperOS Tour.mp4")) || is(C("Saves/ZyperOS Tour.mp4"), 22, 6 * MB);
	CK(whole && is(C("Videos/ZyperOS Tour.mp4"), 22, 6 * MB) && parts_left() == 0,
	   "and the job was stopped and waited for first: whole files only, no part");
}

static int one_card(void)
{
	cards_as = ONE_CARD;
	browse();
	games_wear_their_system();
	pictures_on_cells();
	move_a_file();
	a_name_that_is_there();
	copy_two_selected();
	rename_one();
	new_folder();
	delete_with_the_question();
	stop_a_long_copy();
	a_card_that_fails();
	a_full_card();
	hidden_files();
	sort_by_size();
	search();
	a_kept_folder();
	a_read_only_folder();
	every_language();
	a_zip_file();
	damaged_zips();
	zips_that_lie();
	items_left_out();
	details_on_information();
	a_part_folder_not_read_whole();
	a_name_not_confirmed();
	a_part_folder_left();
	send_to_a_handheld();
	no_card_to_list();
	keys_say_what_they_do();
	details_on_a_result();
	b_is_no_answer();
	start_puts_down();
	pause_and_quit();
	end();
	return fails;
}

/* ---- Two cards ---- */

#define TAKEN_OUT "The second card was taken out. Your changes are still here."
static const char SECOND_WAS[] = "music = on\nvolume = 80\n", SECOND_NEW[] = "music = off\nvolume = 80\n";
static bool second_was;

/* A path in the second card's folder Backup */
static const char *second_at(const char *name)
{
	static char ring[4][PATH_MAX];
	static int at;
	char *out = ring[at++ % 4];

	if (snprintf(out, PATH_MAX, "%s/Backup/%s", card2, name) >= PATH_MAX) die("path", name);
	return out;
}

/* The stand-in's card that is out is still a folder here, so what a save
 * does to it meanwhile can be seen */
static void second_look(void)
{
	second_was = has_text(second_at("notes.cfg"), SECOND_WAS) && !there(second_at("notes.cfg.old"));
}

static void second_written_by_another(void)
{
	if (unlink(second_at("notes.cfg"))) die("unlink", "notes.cfg");
	write_all(second_at("notes.cfg"), "theirs\n", 7);
}

static void second_as_it_was(void)
{
	if (unlink(second_at("notes.cfg"))) die("unlink", "notes.cfg");
	write_all(second_at("notes.cfg"), SECOND_WAS, strlen(SECOND_WAS));
}

/* The second card out under changed lines, and the notice that says so
 * answered */
static void out_and_read(void)
{
	line("card2 out");
	after(8);
	answer(B);
}

/* From the cards page: the file on the second card open in the editor, its
 * first line turned */
static void second_edited(void)
{
	begin();
	card_open(1);
	go("Backup");
	cursor_to("notes.cfg");
	edit_it();
	tap(A);
}

/* The second card goes out while a file on it is edited: the lines are
 * nowhere else, so they stay open, and Save waits for the card */
static void card_out_under_the_editor(void)
{
	struct seen *out, *in, *refused, *saved, *stale, *left_, *clean;
	bool stays;

	write_all(second_at("notes.cfg"), SECOND_WAS, strlen(SECOND_WAS));
	second_edited();
	out_and_read();
	out = look();
	line("card2 in");
	in = look();
	/* Left with Don't Save: the run ends too where B was not a notice's
	 * answer and asked whether to save */
	tap(B);
	tap(RIGHT);
	answer(A);
	play();
	stays = out->edit == 1 && in->edit == 1;
	CK(stays && noticed(out, "more.edit", TAKEN_OUT),
	   "the second card taken out while a file on it has a changed line: a notice says so, and B on it leaves the lines open");
	/* The rest is about lines that are open */
	if (!stays) return;
	CK(!strcmp(in->said, "A second card is in."), "and in again: said, the lines still open");

	second_edited();
	out_and_read();
	tap(START);
	tap(A);
	done();
	after(8);
	answer(B);
	refused = look();
	then(second_look);
	line("card2 in");
	tap(START);
	tap(A);
	done();
	saved = look();
	play();
	CK(noticed(refused, "edit.save", TAKEN_OUT) && refused->edit == 1 && second_was, "Save while the card is out: a notice says it, nothing is written, the lines stay");
	CK(!strcmp(saved->said, "Saved. The old file is notes.cfg.old") && has_text(second_at("notes.cfg"), SECOND_NEW) &&
	   has_text(second_at("notes.cfg.old"), SECOND_WAS) && parts_left() == 0, "Save once it is in again: saved, with the old file beside it");

	/* The app told to leave while the card is out */
	second_as_it_was();
	second_edited();
	out_and_read();
	line("quit");
	play();
	CK(left && copies_left(NULL, false) == 1 && has_text(second_at("notes.cfg"), SECOND_WAS),
	   "a quit while the card is out: the lines are kept in the app's own folder, on the other card");

	/* Another program wrote the file while the card was away */
	second_as_it_was();
	second_edited();
	out_and_read();
	then(second_written_by_another);
	line("card2 in");
	tap(START);
	tap(A);
	answer(A);
	done();
	stale = look();
	play();
	CK(!strcmp(stale->said, "Saved as notes 2.cfg") && has_text(second_at("notes.cfg"), "theirs\n") && has_text(second_at("notes 2.cfg"), SECOND_NEW),
	   "a card that came back with another file of that name: Save asks, and the answer under the cursor keeps both");

	/* Left without a save: there is no page of that card to go back to */
	second_as_it_was();
	second_edited();
	out_and_read();
	tap(B);
	tap(RIGHT);
	answer(A);
	left_ = look();
	play();
	CK(!left_->edit && !strcmp(left_->where, card) && has(left_, "Roms") && has_text(second_at("notes.cfg"), SECOND_WAS),
	   "B and Don't Save while the card is out: the first card's top, and the file as it was");
	begin();
	card_open(1);
	go("Backup");
	cursor_to("notes.cfg");
	edit_it();
	line("card2 out");
	clean = look();
	play();
	CK(!clean->edit && !strcmp(clean->where, card) && !strcmp(clean->said, "The second card was taken out."),
	   "the card taken out with no line changed: the first card's top, as from any page of it");
}

/* B at the top of the one card: a selection, a search, a folder and what is
 * carried first, one a press, and then the app closes */
static void b_at_the_top(void)
{
	struct seen *picked, *plain, *found, *list, *in, *up, *carried, *put;

	begin();
	pick();
	picked = look();
	tap(B);
	plain = look();
	go("Books");
	in = look();
	cursor_to("Frankenstein.epub");
	more(0);
	back();
	carried = look();
	tap(B);
	put = look();
	play();
	CK(!left && picked->nsel == 1 && plain->nsel == 0 && !strcmp(plain->where, card),
	   "B at the card's top with an item selected: it is no longer selected, and the app stays");
	CK(!left && !strcmp(in->where, C("Books")) && !strcmp(carried->where, card) && !strcmp(put->where, card) &&
	   !strcmp(put->said, "Nothing was changed"),
	   "B in a folder goes up with what is carried, and at the top puts it back, and the app stays");

	begin();
	tap(START);
	list = look();
	tap(B);
	after(20);
	up = look();
	tap(START);
	tap(DOWN);
	tap(A);
	type("Frank");
	typed(START);
	found = look();
	tap(B);
	plain = look();
	play();
	CK(!left && list->view == V_LIST && up->view == V_LIST && found->view == V_SEARCH && plain->view == V_LIST && !strcmp(plain->where, card),
	   "B on Options and on a search opened at the card's top: the list again, and the app stays");

	begin();
	plain = look();
	after(10);
	tap(B);
	after(30);
	tap(DOWN);
	play();
	CK(left && plain->done && !strcmp(plain->where, card), "B at the card's top with nothing open: the app closes");
}

/* Moving is a separate choice in Details. Back must leave the original
 * in place even when the next press closes Files. */
static void cancel_move_at_top(bool two)
{
	struct seen *cancelled;

	begin();
	if (two) card_open(0);
	go("Books");
	cursor_to("Frankenstein.epub");
	more(1);
	back();
	if (two) tap(B);
	tap(B);
	cancelled = look();
	play();
	CK(!left && cancelled->view == (two ? V_PLACES : V_LIST) &&
	   !strcmp(cancelled->said, "Nothing was changed") &&
	   is(C("Books/Frankenstein.epub"), 3, 48 * KB) && parts_left() == 0,
	   two ? "B cancels a move in Places and leaves the original intact" :
	         "B cancels a move at the first folder and leaves the original intact");
}

static int two_cards(void)
{
	struct seen *page, *second, *out, *back_, *in;
	char to[PATH_MAX];

	cards_as = TWO_CARDS;
	begin();
	look();
	play();
	each_card_its_picture();
	begin();
	say_no("the cards page", X, Y, START);
	play();
	said_no();
	begin();
	page = look();
	card_open(0);
	go("Books");
	cursor_to("Frankenstein.epub");
	more(0);
	/* B at a card's top is the cards page; Right is the second card */
	back();
	tap(B);
	card_open(1);
	second = look();
	cursor_to("Backup");
	enter();
	tap(START);
	done();
	play();
	CK(page->count > 0 && !strcmp(page->where, card), "two cards: the app opens on the cards page, the system card first");
	CK(!strcmp(second->where, card2), "B at a card's top, Right, A: the second card's top");
	snprintf(to, sizeof to, "%s/Backup/Frankenstein.epub", card2);
	CK(is(to, 3, 48 * KB) && is(C("Books/Frankenstein.epub"), 3, 48 * KB) && parts_left() == 0,
	   "a copy to the other card: put down there, its original as it was, no part left");

	/* The second card is taken out while the app is on it: the script's
	 * own step for the stand-in's card, which the app hears of from the
	 * system as on a handheld (ZY_EV_CARD) */
	begin();
	card_open(1);
	line("card2 out");
	out = look();
	/* ...and put in again: said, and B at the top is the cards page again */
	line("card2 in");
	in = look();
	tap(B);
	card_open(1);
	second = look();
	play();
	CK(!strcmp(out->where, card) && has(out, "Roms") && !strcmp(out->said, "The second card was taken out."),
	   "the second card taken out while the app is on it: the first card's top, and the pop-up line says so");
	CK(!strcmp(in->said, "A second card is in.") && !strcmp(second->where, card2),
	   "the second card put in again: said, and B, Right, A opens it");
	card_out_under_the_editor();

	/* B with nothing above it. On the cards page what is carried is put
	 * back first, and the next B closes the app */
	begin();
	card_open(0);
	go("Books");
	cursor_to("Frankenstein.epub");
	more(0);
	back();
	tap(B);
	page = look();
	tap(B);
	back_ = look();
	play();
	CK(!left && page->view == V_PLACES && back_->view == V_PLACES && !strcmp(back_->said, "Nothing was changed"),
	   "B on the cards page with something carried: it is put back, and the app stays");
	begin();
	card_open(0);
	tap(B);
	page = look();
	after(10);
	tap(B);
	after(30);
	tap(DOWN);
	play();
	CK(left && page->done && page->view == V_PLACES, "B at a card's top is the cards page, and B on the cards page closes the app");
	cancel_move_at_top(true);
	cards_as = ONE_CARD;
	b_at_the_top();
	cancel_move_at_top(false);
	end();
	return fails;
}

/* ---- A card's top ----
 *
 * The top of a card is the system's: an app that is allowed the card asks
 * the system to make, rename and remove a folder there (zy_card_top_make,
 * _rename, _remove), and never writes a loose file to it. Each call's
 * answer comes later, as an event, and the app's frames go on meanwhile:
 * in the stand-in the answer is there a frame after it was asked. */

static int the_top(void)
{
	struct seen *made, *refused, *own, *named, *live, *moved, *file, *unpacked, *saves;
	struct zipper z;
	int before;

	cards_as = ONE_CARD;
	mkd(C("My Things"));
	put(C("My Things/one.sav"), 90, 3000);
	mkd(C("My Things/Deeper"));
	put(C("My Things/Deeper/two.sav"), 91, 4000);
	zip_begin(&z, C("Top Pack.zip"));
	zip_seeded(&z, "Gem Cave.gba", 40, 9 * KB);
	zip_seeded(&z, "Extras/Star Map DX.gba", 42, 7 * KB);
	zip_end(&z);

	/* A new folder at the top */
	begin();
	tap(START);
	tap(A);
	typed(START);
	done();
	made = look();
	play();
	CK(is_dir(C("New Folder")) && !strcmp(made->cursor, "New Folder") && !strcmp(made->where, card),
	   "New Folder at a card's top: made, the cursor on it");

	/* A name of ZyperOS's is refused, however it is written */
	before = entries_in(card);
	CK(cards_top_make(app, CARD_SYSTEM, "cheats") == CARD_KEPT && cards_top_make(app, CARD_SYSTEM, "ZYPEROS.next") == CARD_KEPT &&
	   cards_top_make(app, CARD_SYSTEM, "Developer") == CARD_KEPT && cards_top_make(app, CARD_SYSTEM, ".hidden") == CARD_KEPT &&
	   cards_top_make(app, CARD_SYSTEM, "Mine.") == CARD_NAME && cards_top_make(app, CARD_SYSTEM, "Mine ") == CARD_NAME &&
	   cards_top_make(app, CARD_SYSTEM, "DEVELO~1") == CARD_NAME && cards_top_make(app, CARD_SYSTEM, "new folder") == CARD_EXISTS &&
	   entries_in(card) == before,
	   "a name of ZyperOS's in three spellings, a dot name, a name that ends in a dot or a space, the short name a card keeps "
	   "beside a long one, and a name that is taken in other capitals: refused, nothing made");
	CK(cards_top_rename(app, CARD_SYSTEM, "New Folder", "emulators") == CARD_KEPT &&
	   cards_top_rename(app, CARD_SYSTEM, "Roms", "My Roms") == CARD_KEPT &&
	   cards_top_rename(app, CARD_SYSTEM, "New Folder", "My Things") == CARD_EXISTS &&
	   cards_top_remove(app, CARD_SYSTEM, "Saves") == CARD_KEPT &&
	   cards_top_remove(app, CARD_SYSTEM, "My Things") == CARD_NOT_EMPTY && cards_top_remove(app, CARD_SYSTEM, "No Such") == CARD_GONE &&
	   is_dir(C("New Folder")) && is_dir(C("Roms")) &&
	   is(C("My Things/one.sav"), 90, 3000),
	   "a rename to or from a name of ZyperOS's, onto a name that is taken, and a remove of a folder with something in it: refused");
	/* And through the keyboard: the name typed is "apps". The keyboard
	 * says why under its keys and stays; SELECT leaves it. */
	begin();
	tap(START);
	tap(A);
	type("apps");
	tap(START);
	after(6);
	typed(SELECT);
	refused = look();
	play();
	CK(!strcmp(refused->why, "ZyperOS uses this name") && entries_in(card) == before,
	   "New Folder with a name of ZyperOS's typed: the keyboard says why and stays, and nothing is made");
	/* A name that is there in other capitals is taken: "books", with Books
	 * at the top */
	begin();
	tap(START);
	tap(A);
	type("books");
	tap(START);
	after(6);
	typed(SELECT);
	refused = look();
	play();
	CK(!strcmp(refused->why, "This name is here already") && entries_in(card) == before,
	   "New Folder with a name that is there in other capitals: the keyboard says it is taken, and nothing is made");
	/* A rename that changes capitals only is no taken name: the keyboard
	 * takes it, and the system does it */
	begin();
	cursor_to("New Folder");
	more(2);
	type("NEW FOLDER");
	typed(START);
	done();
	refused = look();
	play();
	CK(!strcmp(refused->cursor, "NEW FOLDER") && !*refused->why && entries_in(card) == before &&
	   cards_top_rename(app, CARD_SYSTEM, "NEW FOLDER", "New Folder") == CARD_OK,
	   "a rename that changes capitals only: taken by the keyboard and done, since the name is the entry's own");

	/* A folder of the player's own: renamed, then deleted with what is in it */
	begin();
	cursor_to("My Things");
	own = look();
	more(2);
	type("My Things2");
	typed(START);
	done();
	named = look();
	play();
	CK(!locked(own, "My Things") && locked(own, "Roms") && !strcmp(own->cursor, "My Things"),
	   "a folder of the player's own at the top has no lock, and one of ZyperOS's has");
	CK(is_dir(C("My Things2")) && !there(C("My Things")) && is(C("My Things2/Deeper/two.sav"), 91, 4000) &&
	   !strcmp(named->cursor, "My Things2"),
	   "Rename on a folder of the player's own at the top: renamed, with all in it");
	begin();
	cursor_to("New Folder");
	more_delete();
	tap(RIGHT);
	answer(A);
	done();
	play();
	CK(!there(C("New Folder")), "Delete on an empty folder at the top: gone");
	begin();
	cursor_to("My Things2");
	more_delete();
	tap(RIGHT);
	answer(A);
	done();
	play();
	CK(!there(C("My Things2")) && is_dir(C("Roms")) && parts_left() == 0, "Delete on a folder at the top with files in it: emptied, then gone");

	/* A folder moved from inside a system's folder to the top, and back */
	begin();
	go("Roms/GBA");
	cursor_to("Rom Hacks");
	more(1);
	go("");
	live = look();
	/* The system makes the folder, and says so a frame later: then the
	 * engine fills it */
	tap(START);
	done();
	moved = look();
	play();
	CK(!*live->why, "carrying a folder to a card's top: the tray's button is live");
	CK(is(C("Rom Hacks/Gem Cave - Randomizer.gba"), 15, 80 * KB) && !there(C("Roms/GBA/Rom Hacks")) &&
	   !strcmp(moved->cursor, "Rom Hacks") && !strcmp(moved->where, card),
	   "a folder moved to a card's top: made there, its files in it, and no longer where it was");
	begin();
	cursor_to("Rom Hacks");
	more(1);
	go("Roms/GBA");
	tap(START);
	done();
	play();
	CK(is(C("Roms/GBA/Rom Hacks/Gem Cave - Randomizer.gba"), 15, 80 * KB) && !there(C("Rom Hacks")) && parts_left() == 0,
	   "and moved back from the top: its files where it went, and the folder gone from the top");
	/* A copy of a folder to the top, twice: the second is kept beside */
	begin();
	go("Roms/GBA");
	cursor_to("Rom Hacks");
	more(0);
	go("");
	tap(START);
	done();
	play();
	begin();
	go("Roms/GBA");
	cursor_to("Rom Hacks");
	more(0);
	go("");
	tap(START);
	answer(A);
	done();
	play();
	CK(is(C("Rom Hacks/Gem Cave - Randomizer.gba"), 15, 80 * KB) && is(C("Rom Hacks 2/Gem Cave - Randomizer.gba"), 15, 80 * KB) &&
	   is(C("Roms/GBA/Rom Hacks/Gem Cave - Randomizer.gba"), 15, 80 * KB),
	   "a folder copied to the top twice, Keep Both: the second is beside the first");
	/* A folder of the top copied at that top: into the place it is in, so
	 * it is kept beside with no question, as the engine does in any other
	 * folder. The presses under START are Replace, for a question that is asked
	 * all the same: with none, the job hears neither or the list does, and
	 * they write nothing. */
	/* The run before is over: with it the card's top takes a folder again */
	end();
	mkd(C("Twin"));
	put(C("Twin/one.sav"), 92, 3000);
	mkd(C("Twin/In"));
	put(C("Twin/In/two.sav"), 93, 4000);
	begin();
	cursor_to("Twin");
	more(0);
	tap(START);
	tap(RIGHT);
	answer(A);
	done();
	play();
	CK(is(C("Twin/one.sav"), 92, 3000) && is(C("Twin/In/two.sav"), 93, 4000) && entries_in(C("Twin")) == 2 && entries_in(C("Twin/In")) == 1,
	   "a folder at the top copied at that top: what is in it is as it was, and nothing of it is doubled in it");
	CK(is(C("Twin 2/one.sav"), 92, 3000) && is(C("Twin 2/In/two.sav"), 93, 4000) && entries_in(C("Twin 2")) == 2 && parts_left() == 0,
	   "and the copy is beside it, with all of it, as a copy into its own folder is anywhere else");

	/* A loose file is never put down at the top */
	before = entries_in(card);
	begin();
	go("From My Computer");
	cursor_to("Read Me.txt");
	more(EDIT_FIRST);
	go("");
	file = look();
	tap(START);
	after(6);
	tap(Y);
	play();
	CK(!strcmp(file->why, TOP_FILE), "carrying a file to a card's top: the button is dead, with a line that says what to do");
	CK(entries_in(card) == before && !there(C("Read Me.txt")) && parts_left() == 0, "START on it writes nothing at the top");

	/* A zip file that sits at the top: unpacked into a folder made for it */
	begin();
	cursor_to("Top Pack.zip");
	more(0);
	done();
	unpacked = look();
	play();
	CK(is(C("Top Pack/Gem Cave.gba"), 40, 9 * KB) && is(C("Top Pack/Extras/Star Map DX.gba"), 42, 7 * KB) &&
	   entries_in(C("Top Pack")) == 2 && !strcmp(unpacked->cursor, "Top Pack") && parts_left() == 0,
	   "Extract Here on a zip file at the top: a folder of its name made there, and unpacked into it");

	/* A folder out of a zip file goes to the top too: the system makes its
	 * folder, and the zip's folder is unpacked into it. A file out of a zip
	 * is a loose file there, and is not put down. */
	before = entries_in(card);
	begin();
	cursor_to("Top Pack.zip");
	enter();
	cursor_to("Gem Cave.gba");
	more(0);
	back();
	file = look();
	tap(Y);
	enter();
	cursor_to("Extras");
	more(0);
	back();
	live = look();
	tap(START);
	done();
	unpacked = look();
	play();
	CK(!strcmp(file->why, TOP_FILE), "carrying a file out of a zip to a card's top: dead, as any loose file is there");
	CK(!*live->why, "carrying a folder out of a zip to a card's top: the tray's button is live");
	CK(is(C("Extras/Star Map DX.gba"), 42, 7 * KB) && entries_in(C("Extras")) == 1 && entries_in(card) == before + 1 &&
	   !strcmp(unpacked->cursor, "Extras") && !strcmp(unpacked->where, card) && parts_left() == 0,
	   "START puts it there: its folder made by the system, what is in it unpacked into that, no part left");
	/* A second time: the name is there. Keep Both is under the cursor. */
	begin();
	cursor_to("Top Pack.zip");
	enter();
	cursor_to("Extras");
	more(0);
	back();
	tap(START);
	answer(A);
	done();
	unpacked = look();
	play();
	CK(is(C("Extras 2/Star Map DX.gba"), 42, 7 * KB) && is(C("Extras/Star Map DX.gba"), 42, 7 * KB) &&
	   !strcmp(unpacked->cursor, "Extras 2") && parts_left() == 0,
	   "the same folder again, Keep Both: beside the first, under a name that is free");

	/* A folder of ZyperOS's keeps its lock, and Details has no row that
	 * would change it */
	begin();
	cursor_to("Saves");
	more_seen();
	saves = look();
	play();
	CK(!strcmp(saves->menu, "copy info") && !strcmp(saves->note, KEPT),
	   "Details on a folder of ZyperOS's at the top: no Move, Rename or Delete, with the kept line under the rows");
	end();
	return fails;
}

/* ---- What Files moved, said to the system ---- */

/* `name` in the folder `in` moved to the folder `to`, by the buttons */
static void carry_to(const char *in, const char *name, const char *to)
{
	go(in);
	cursor_to(name);
	more(1);
	go(to);
	tap(START);
}

static void renamed_to(const char *in, const char *name, const char *new_name)
{
	go(in);
	cursor_to(name);
	more(2);
	type(new_name);
	typed(START);
	done();
}

static void say_from_here(void)
{
	begin();
	ntold = 0;
}

static int the_moves(void)
{
	bool one;

	cards_as = ONE_CARD;
	say_from_here();
	renamed_to("Music", "Night Drive OST", "Night Drive Score");
	play();
	CK(ntold == 1 && told_of(C("Music/Night Drive OST"), C("Music/Night Drive Score"), true), "a folder renamed: said, once");
	say_from_here();
	carry_to("Music", "Night Drive Score", "Videos");
	done();
	play();
	CK(ntold == 1 && told_of(C("Music/Night Drive Score"), C("Videos/Night Drive Score"), true),
	   "a folder moved: said once, for all that is in it");
	say_from_here();
	renamed_to("Books", "Frankenstein.epub", "Modern Prometheus");
	play();
	CK(ntold == 1 && told_of(C("Books/Frankenstein.epub"), C("Books/Modern Prometheus.epub"), false), "a file renamed: said, with its ending");

	/* A rename to its own name, a copy and an unpack move nothing */
	say_from_here();
	go("Books");
	cursor_to("The Time Machine.epub");
	more(2);
	typed(START);
	done();
	play();
	CK(!ntold, "a rename to its own name: nothing is said");
	say_from_here();
	go("Books");
	cursor_to("The Time Machine.epub");
	more(0);
	go("Videos");
	tap(START);
	done();
	play();
	CK(!ntold && there(C("Videos/The Time Machine.epub")), "a copy: nothing is said");
	say_from_here();
	go("From My Computer");
	cursor_to("Homebrew Pack.zip");
	more(0);
	done();
	after(8);
	answer(B);
	play();
	CK(!ntold && is_dir(C("From My Computer/Homebrew Pack")), "an unpack: nothing is said, though it moves out of a hidden folder");

	/* Into the folder of its name, with a hidden file among the others: a
	 * hidden name said to the system would void all that is said */
	put(C("From My Computer/Old Saves/.DS_Store"), 94, 300);
	mkd(C("Books/Old Saves"));
	say_from_here();
	carry_to("From My Computer", "Old Saves", "Books");
	tap(RIGHT);
	answer(A);
	done();
	play();
	CK(ntold == 2 && told_of(C("From My Computer/Old Saves/Gem Cave.srm"), C("Books/Old Saves/Gem Cave.srm"), false) &&
	   told_of(C("From My Computer/Old Saves/Moss Quest.srm"), C("Books/Old Saves/Moss Quest.srm"), false) &&
	   there(C("Books/Old Saves/.DS_Store")),
	   "a folder into the one of its name: each file is said, and the hidden one went with no word");

	/* To a card's top and back, where the system makes and removes the
	 * folder, and a loose file from there */
	say_from_here();
	carry_to("Roms/GBA", "Rom Hacks", "");
	done();
	play();
	CK(ntold == 1 && told_of(C("Roms/GBA/Rom Hacks"), C("Rom Hacks"), true), "a folder moved to a card's top: said once");
	say_from_here();
	carry_to("", "Rom Hacks", "Roms/GBA");
	done();
	play();
	CK(ntold == 1 && told_of(C("Rom Hacks"), C("Roms/GBA/Rom Hacks"), true), "and back from there: said once");
	/* The run before is over: with it the card's top takes a file again */
	end();
	put(C("Loose.epub"), 95, 5000);
	say_from_here();
	carry_to("", "Loose.epub", "Books");
	done();
	play();
	CK(ntold == 1 && told_of(C("Loose.epub"), C("Books/Loose.epub"), false) && !there(C("Loose.epub")), "a loose file from a card's top: said");

	/* A move whose new folder the card did not confirm has failed */
	put(C("Books/moved.bin"), 96, 4 * KB);
	say_from_here();
	unconfirmed_at = 1;
	atomic_store(&syncs, 0);
	carry_to("Books", "moved.bin", "From My Computer");
	done();
	after(8);
	answer(B);
	play();
	unconfirmed_at = 0;
	CK(!ntold, "a move that failed: nothing is said");

	/* As between two cards: whole, and with a card that fails in the second
	 * of two files */
	hooks.other_card = true;
	say_from_here();
	carry_to("Books", "Old Saves", "Videos");
	done();
	play();
	CK(ntold == 1 && told_of(C("Books/Old Saves"), C("Videos/Old Saves"), true) && !there(C("Books/Old Saves")),
	   "a folder moved by a copy: said once");
	unlink(C("Videos/Old Saves/.DS_Store"));
	say_from_here();
	carry_to("Videos", "Old Saves", "Books");
	fail_at = 2;
	atomic_store(&writes, 0);
	done();
	after(8);
	answer(B);
	play();
	fail_at = 0;
	hooks.other_card = false;
	one = there(C("Books/Old Saves/Gem Cave.srm"));
	CK(ntold == 1 && one != there(C("Books/Old Saves/Moss Quest.srm")) &&
	   told_of(C("Videos/Old Saves/%s", one ? "Gem Cave.srm" : "Moss Quest.srm"),
	           C("Books/Old Saves/%s", one ? "Gem Cave.srm" : "Moss Quest.srm"), false),
	   "a card that fails in the middle of a folder: the file that went is said, and neither the other nor the folder");
	end();
	return fails;
}

/* An album on the card in `dir`, which somebody else made and reads after:
 * moved to another artist, then renamed. What was said goes to moves.txt
 * there, a line each: f or d, the old place, the new one. */
static int the_album(const char *dir)
{
	char path[PATH_MAX];
	FILE *out;

	if (!realpath(dir, root)) die("realpath", dir);
	snprintf(card, sizeof card, "%.*s/card", (int)(sizeof card - 8), root);
	snprintf(card2, sizeof card2, "%.*s/card2", (int)(sizeof card2 - 8), root);
	cards_as = ONE_CARD;
	say_from_here();
	carry_to("Music/Low Tide", "First Light", "Music/High Tide");
	done();
	play();
	begin();
	renamed_to("Music/High Tide", "First Light", "Second Light");
	play();
	end();
	snprintf(path, sizeof path, "%.*s/moves.txt", (int)(sizeof path - 16), root);
	if (!(out = fopen(path, "w"))) die("write", path);
	for (int i = 0; i < ntold && i < (int)(sizeof told / sizeof *told); i++)
		if (told[i].taken) fprintf(out, "%c\t%s\t%s\n", told[i].folder ? 'd' : 'f', told[i].from, told[i].to);
	if (fclose(out)) die("write", path);
	return 0;
}

/* ---- The Bios folder ----
 *
 * Bios is the system's: some files in it are programs the system runs. An
 * app adds and removes one thing there, through the system: a BIOS file a
 * system's own list names (zy_card_bios_put, _remove, _known, _list). The
 * SDK does the system's part in its stand-in, by the system's rules. */

static long long size_of(const char *path)
{
	struct stat st;

	return lstat(path, &st) ? -1 : (long long)st.st_size;
}

/* The folder a file was picked up in takes no change from here on: what is
 * in it can be read and not removed */
static void held_from(void)
{
	if (chmod(C("From My Computer/Held"), 0555)) die("chmod", "Held");
}

static int the_bios(void)
{
	struct seen *live, *placed, *unknown, *folder, *other, *still, *notes, *known, *make;
	int before;

	cards_as = ONE_CARD;
	put(C("From My Computer/bios7.bin"), 100, 5000);
	put(C("From My Computer/SCPH5501.BIN"), 101, 3000);
	put(C("From My Computer/homebrew.bin"), 102, 2000);
	if (symlink("Read Me.txt", C("From My Computer/bios9.bin"))) die("symlink", "bios9.bin");
	put_large(C("From My Computer/firmware.bin"), 65 * MB);
	write_all(C("Bios/notes.txt"), "mine", 4);

	/* A known name arrives */
	begin();
	go("From My Computer");
	cursor_to("bios7.bin");
	more(0);
	go("Bios");
	live = look();
	tap(START);
	done();
	placed = look();
	play();
	CK(!*live->why, "carrying a BIOS file the system knows into Bios: the tray's button is live");
	CK(is(C("Bios/bios7.bin"), 100, 5000) && is(C("From My Computer/bios7.bin"), 100, 5000) && parts_left() == 0 &&
	   !strcmp(placed->cursor, "bios7.bin"),
	   "START puts it there, through the system: the same bytes, no part left, the cursor on it");

	/* Anything else is refused, and nothing is written */
	before = entries_in(C("Bios"));
	begin();
	go("From My Computer");
	cursor_to("homebrew.bin");
	more(0);
	go("Bios");
	unknown = look();
	tap(START);
	after(6);
	tap(Y);
	play();
	CK(!strcmp(unknown->why, BIOS_ONLY), "carrying a file the list does not know into Bios: dead, with the line that says what Bios takes");
	CK(entries_in(C("Bios")) == before && !there(C("Bios/homebrew.bin")), "START on it writes nothing");
	begin();
	go("From My Computer");
	cursor_to("Old Saves");
	more(0);
	go("Bios");
	folder = look();
	play();
	CK(!strcmp(folder->why, BIOS_ONLY), "carrying a folder into Bios: dead, with the same line");

	/* A known name in other capitals is taken; one that is there is
	 * replaced only by the answer, and Cancel is under the cursor */
	begin();
	go("From My Computer");
	cursor_to("SCPH5501.BIN");
	more(0);
	go("Bios");
	other = look();
	tap(START);
	answer(A);
	still = look();
	play();
	CK(!*other->why, "a known name written in other capitals: the tray's button is live");
	CK(size_of(C("Bios/scph5501.bin")) == 512 * KB && entries_in(C("Bios")) == before && !*still->why,
	   "a BIOS file that is there, then Cancel: nothing is replaced, and it is still carried");
	begin();
	go("From My Computer");
	cursor_to("SCPH5501.BIN");
	more(0);
	go("Bios");
	tap(START);
	tap(RIGHT);
	answer(A);
	done();
	play();
	CK((is(C("Bios/SCPH5501.BIN"), 101, 3000) || is(C("Bios/scph5501.bin"), 101, 3000)) && entries_in(C("Bios")) == before &&
	   parts_left() == 0,
	   "then Replace: the new file is the one in Bios, under one name");

	/* A BIOS file its system runs without is taken as any listed one is:
	 * the Game Boy Advance's, which Bios has here already, so the answer
	 * replaces it */
	put(C("From My Computer/gba_bios.bin"), 103, 20 * KB);
	begin();
	go("From My Computer");
	cursor_to("gba_bios.bin");
	more(0);
	go("Bios");
	tap(START);
	tap(RIGHT);
	answer(A);
	done();
	play();
	CK(zy_card_bios_optional(app->app, "GBA_BIOS.BIN") && !zy_card_bios_optional(app->app, "scph5501.bin") &&
	   !zy_card_bios_optional(app->app, "notes.txt") && is(C("Bios/gba_bios.bin"), 103, 20 * KB) && entries_in(C("Bios")) == before,
	   "a BIOS file its system runs without (the Game Boy Advance's): put into Bios as any listed one");

	/* A large one is copied a piece a frame, and the app's frames go on
	 * with the copy's share in the ring: it is whole at its end */
	put(C("From My Computer/saturn_bios.bin"), 104, 5 * MB);
	begin();
	go("From My Computer");
	cursor_to("saturn_bios.bin");
	more(0);
	go("Bios");
	tap(START);
	done();
	placed = look();
	play();
	CK(is(C("Bios/saturn_bios.bin"), 104, 5 * MB) && !strcmp(placed->cursor, "saturn_bios.bin") && parts_left() == 0,
	   "a BIOS file of 5 MB: copied by the system over many frames, whole at its end, the cursor on it");
	before = entries_in(C("Bios"));

	/* A link named as a BIOS file is not taken: said, and answered */
	begin();
	go("From My Computer");
	cursor_to("bios9.bin");
	more(0);
	go("Bios");
	tap(START);
	done();
	after(4);
	answer(A);
	play();
	CK(!there(C("Bios/bios9.bin")) && entries_in(C("Bios")) == before, "a link named as a BIOS file: refused, nothing written");

	/* A BIOS file the system knows is moved out of Bios: copied where it
	 * goes by the engine, and then removed from Bios by the system */
	begin();
	go("Bios");
	cursor_to("saturn_bios.bin");
	more(1);
	go("Books");
	tap(START);
	done();
	placed = look();
	play();
	CK(is(C("Books/saturn_bios.bin"), 104, 5 * MB) && !there(C("Bios/saturn_bios.bin")) && entries_in(C("Bios")) == before - 1 &&
	   !strcmp(placed->cursor, "saturn_bios.bin") && !strncmp(placed->said, "Moved", 5) && parts_left() == 0,
	   "Move on a known BIOS file, to another folder: whole where it went, gone from Bios, and said");

	/* A move into Bios whose original cannot be removed. Root removes it
	 * all the same: nothing to try as root. */
	if (geteuid() != 0) {
		mkd(C("From My Computer/Held"));
		put(C("From My Computer/Held/saturn_bios.bin"), 105, 4000);
		begin();
		go("From My Computer/Held");
		cursor_to("saturn_bios.bin");
		more(1);
		then(held_from);
		go("Bios");
		tap(START);
		done();
		/* The notice is up: B is its answer, and not the list's Back */
		after(8);
		answer(B);
		still = look();
		play();
		if (chmod(C("From My Computer/Held"), 0755)) die("chmod", "Held");
		CK(!strcmp(still->said, KEPT) && !strcmp(still->where, C("Bios")),
		   "a move into Bios that cannot remove the file it came from: not said to be moved, and why is in a notice");
		CK(is(C("Bios/saturn_bios.bin"), 105, 4000) && is(C("From My Computer/Held/saturn_bios.bin"), 105, 4000) && parts_left() == 0,
		   "and both files stay, each whole");
	}
	before = entries_in(C("Bios"));

	/* Delete works on a known BIOS file, and on nothing else in Bios */
	begin();
	go("Bios");
	cursor_to("notes.txt");
	more_seen();
	notes = look();
	tap(START);
	make = look();
	tap(B);
	cursor_to("bios7.bin");
	more_seen();
	known = look();
	more_delete();
	answer(A);
	play();
	CK(!strcmp(notes->menu, "copy info") && !strcmp(notes->note, KEPT),
	   "Details on a file in Bios the list does not know: no Move, Rename or Delete, with the kept line under the rows");
	CK(!strcmp(known->menu, "copy move info delete") && !strcmp(known->note, KEPT),
	   "Details on a known BIOS file: Move and Delete are there, which the system does; Rename is not, and the kept line says why");
	CK(!strcmp(make->why, KEPT), "New Folder in Bios: dead, with the kept line");
	CK(is(C("Bios/bios7.bin"), 100, 5000), "Delete on a known BIOS file, then Cancel: it is still there");
	begin();
	go("Bios");
	cursor_to("bios7.bin");
	more_delete();
	tap(RIGHT);
	answer(A);
	done();
	play();
	CK(!there(C("Bios/bios7.bin")) && entries_in(C("Bios")) == before - 1 && has_text(C("Bios/notes.txt"), "mine"),
	   "Delete, then Delete: the BIOS file is removed through the system, and nothing else");
	CK(cards_bios_put(app, C("From My Computer/homebrew.bin"), "homebrew.bin", true) == CARD_UNKNOWN &&
	   cards_bios_remove(app, "notes.txt") == CARD_UNKNOWN &&
	   cards_bios_put(app, C("From My Computer/bios9.bin"), "bios9.bin", true) == CARD_SOURCE &&
	   cards_bios_put(app, C("From My Computer/firmware.bin"), "firmware.bin", true) == CARD_LARGE &&
	   cards_bios_put(app, C("From My Computer/bios7.bin"), "bios7.bin", false) == CARD_OK &&
	   cards_bios_put(app, C("From My Computer/bios7.bin"), "BIOS7.BIN", false) == CARD_EXISTS &&
	   cards_bios_remove(app, "dc/dc_boot.bin") == CARD_GONE && !there(C("Bios/firmware.bin")) &&
	   has_text(C("Bios/notes.txt"), "mine"),
	   "the system's own answers: a name it does not know, a link, a file larger than any BIOS, a name that is there and one "
	   "that is not, each with its reason");
	end();
	return fails;
}

/* ---- The folders the system keeps ----
 *
 * Not all of a card is an app's to write: Roms' own top and the folders
 * the system runs programs from are read only to it. The SDK's stand-in
 * for the card keeps them so itself for as long as the app is open, with
 * no help from here (a computer has no more than modes to do it with, and
 * root writes anywhere, so as root this is not run). Which folder is kept
 * is asked of the system, each time, and is no list of names in the app.
 * The card's top and Bios are the system's too, and are changed through it
 * (the two parts over this one). */

/* The card with the folders the system keeps */
static void box_cards(void)
{
	make_cards();
	mkd(C("My Things"));
	put(C("My Things/note.sav"), 80, 2000);
	mkd(C("Emulators"));
	put(C("Emulators/core.so"), 81, 3000);
	mkd(C("ZyperOS.old"));
	mkd(C("Developer"));
	mkd(C("Roms/Ports/Moss Quest"));
	put(C("Roms/Ports/Moss Quest/run.sh"), 82, 900);
	/* The folder of a system whose games are programs, and its folder in Saves */
	mkd(C("Roms/J2ME"));
	put(C("Roms/J2ME/Snake Run.jar"), 83, 4 * KB);
	mkd(C("Saves/openbor"));
	put(C("Saves/openbor/Street Brawl.sav"), 84, 600);
	cards_as = ONE_CARD;
}

static int the_box(void)
{
	struct seen *top, *own, *roms_row, *inside, *tray, *roms, *gba, *system, *ports, *emulators, *bios;
	struct seen *java_row, *java, *jar, *java_make, *java_tray, *bor;

	if (!geteuid()) {
		printf("skip the folders the system keeps: root writes anywhere\n");
		return 0;
	}
	box_cards();

	begin();
	top = look();
	cursor_to("My Things");
	more_seen();
	own = look();
	cursor_to("Roms");
	more_seen();
	roms_row = look();
	/* Inside a folder of the player's own it is the player's to write */
	cursor_to("My Things");
	enter();
	tap(START);
	tap(A);
	typed(START);
	done();
	inside = look();
	play();
	CK(!strcmp(top->where, card), "an app that is allowed the card opens on the card the SDK gives it");
	CK(!has(top, "ZyperOS") && !has(top, "ZyperOS.old") && !has(top, "Apps") && !has(top, "Developer") && !has(top, ".userdata") &&
	   has(top, "Roms") && has(top, "My Things") && has(top, "Emulators"),
	   "the card's top: never ZyperOS, ZyperOS.old, Apps, Developer or a dot folder");
	CK(locked(top, "Roms") && locked(top, "Emulators") && locked(top, "Saves") && locked(top, "Bios") && !locked(top, "My Things") &&
	   !locked(top, "Books"),
	   "the names the system says are ZyperOS's have the lock (Roms, Emulators, Saves, Bios); a folder of the player's own has none");
	CK(!strcmp(own->menu, "copy move rename info delete") && !*own->note,
	   "Details on a folder of the player's own at the top: Move, Rename and Delete are there, since the system does them");
	CK(!strcmp(roms_row->menu, "copy info") && !strcmp(roms_row->note, KEPT), "Details on Roms: no Move, Rename or Delete, with the kept line");
	CK(!strcmp(inside->where, C("My Things")) && is_dir(C("My Things/New Folder")), "inside a folder of the player's own at the top: New Folder works");

	/* Roms' own top is kept, and each system's folder is the player's inside */
	begin();
	go("My Things");
	cursor_to("note.sav");
	more(0);
	go("");
	tray = look();
	tap(START);
	after(6);
	go("Roms");
	roms = look();
	go("Roms/GBA");
	gba = look();
	tap(START);
	done();
	play();
	CK(!strcmp(tray->why, TOP_FILE), "carrying a file to the card's top: the tray's button is dead, with the line that says what to do");
	CK(!there(C("note.sav")) && parts_left() == 0, "START on it writes nothing at the top");
	CK(!strcmp(roms->why, KEPT) && all_locked(roms), "Roms' own top: the tray's button is dead, and every system's folder has the lock");
	CK(!*gba->why, "inside a system's folder: the tray's button is live");
	CK(is(C("Roms/GBA/note.sav"), 80, 2000) && is(C("My Things/note.sav"), 80, 2000), "and what is carried is put down there");

	/* Where programs are run from: read only all the way down */
	begin();
	go("Roms");
	cursor_to("GBA");
	more_seen();
	system = look();
	tap(START);
	roms_row = look();
	tap(B);
	go("My Things");
	cursor_to("note.sav");
	more(0);
	go("Roms/Ports/Moss Quest");
	ports = look();
	go("Emulators");
	emulators = look();
	go("Bios");
	bios = look();
	tap(START);
	after(6);
	tap(Y);
	/* A copy out of a kept place works */
	cursor_to("gba_bios.bin");
	more(0);
	go("My Things");
	tap(START);
	done();
	play();
	CK(!strcmp(system->menu, "copy info") && !strcmp(system->note, KEPT),
	   "Details on a system's folder: no Move, Rename or Delete, with the kept line");
	CK(!strcmp(roms_row->why, KEPT), "New Folder directly in Roms: dead, with the kept line");
	CK(!strcmp(ports->why, PORTS), "in a folder of Ports, however deep: the tray's button is dead, with the line that says how its files are changed");
	CK(!strcmp(emulators->why, KEPT), "in Emulators: the tray's button is dead");
	CK(!strcmp(bios->why, BIOS_ONLY), "in Bios, with a file that is no BIOS: the tray's button is dead, with the line that says what Bios takes");
	CK(entries_in(C("Bios")) == 2 && parts_left() == 0, "and START writes nothing there");
	CK(is(C("My Things/gba_bios.bin"), 2, 16 * KB) && is(C("Bios/gba_bios.bin"), 2, 16 * KB), "a copy out of Bios works");

	/* A system whose games are programs (Java games), and its folder in
	 * Saves (OpenBOR's): shown with their files, never written by an app,
	 * and Files says how the player changes them. Which folders those are
	 * is the system's word (zy_card_in_kind): no name of one is in the app. */
	begin();
	go("Roms");
	cursor_to("J2ME");
	more_seen();
	java_row = look();
	go("Roms/J2ME");
	java = look();
	cursor_to("Snake Run.jar");
	more_seen();
	jar = look();
	tap(START);
	java_make = look();
	tap(B);
	/* A copy out of it works */
	more(0);
	go("My Things");
	tap(START);
	done();
	/* And nothing is put down in it, or in its folder in Saves */
	cursor_to("note.sav");
	more(0);
	go("Roms/J2ME");
	java_tray = look();
	tap(START);
	after(6);
	go("Saves/openbor");
	bor = look();
	tap(START);
	after(6);
	tap(Y);
	play();
	CK(has(java, "Snake Run.jar") && java->count == 1, "the folder of a system whose games are programs: shown, with its files");
	CK(!strcmp(java_row->menu, "copy info") && !strcmp(java_row->note, PROGRAMS_FOLDER),
	   "Details on that folder: no Move, Rename or Delete, and the note says how it is changed");
	CK(!strcmp(jar->menu, "copy info") && !strcmp(jar->note, PROGRAMS),
	   "Details on a game in it: no Move, Rename or Delete, and the note names the folder's games");
	CK(!strcmp(java_make->why, PROGRAMS), "New Folder in it: dead, with that line");
	CK(!strcmp(java_tray->why, PROGRAMS), "carrying into it: the tray's button is dead, with that line");
	CK(!strcmp(bor->why, PROGRAMS_FOLDER), "carrying into such a system's folder in Saves: dead, with the line for a folder");
	CK(entries_in(C("Roms/J2ME")) == 1 && entries_in(C("Saves/openbor")) == 1 && parts_left() == 0, "and START writes nothing in either");
	CK(is(C("My Things/Snake Run.jar"), 83, 4 * KB) && is(C("Roms/J2ME/Snake Run.jar"), 83, 4 * KB), "a copy out of it works");
	end();
	return fails;
}

/* ---- A picture of one screen ----
 *
 * The script's own step (`shot NAME`): the frame as the library shows it,
 * a question, the keyboard and the pop-up line in it. */

/* The motion of the last step over (a panel, a glide, the box reading its
 * file), then the picture */
static void picture(const char *file)
{
	after(40);
	line("shot %s", file);
}

/* The text editor's pictures are with its runs, under this */
static bool editor_shot(const char *name, char *file);

static int shot(const char *name, const char *dir, const char *prefix)
{
	const bool box = !strncmp(name, "box-", 4);
	char file[96], out[PATH_MAX];

	snprintf(file, sizeof file, "%s%s", prefix, name);
	snprintf(out, sizeof out, "%s/%s.bmp", dir, file);
	unlink(out);
	shots_dir = dir;
	if (box) {
		box_cards();
	} else {
		make_cards();
		put(C("From My Computer/scph5501.bin"), 101, 3000);
		put(C("From My Computer/homebrew.bin"), 102, 2000);
		put_large(C("From My Computer/Long Log.txt"), 3 * MB);
		mkd(C("My Things"));
		mkd(C("My Things/saves"));
		put(C("My Things/one.sav"), 90, 3000);
		/* An empty folder the system keeps */
		mkd(C("Roms/Ports/Empty"));
		cards_as = !strncmp(name, "cards", 5) || !strncmp(name, "pop-card-", 9) ? TWO_CARDS : ONE_CARD;
	}

	begin();
	if (editor_shot(name, file)) {
		/* The text editor's */
	} else if (!strcmp(name, "nocard")) {
		/* The page of an app that was not allowed the card */
		not_allowed = true;
	} else if (!strcmp(name, "nocard-out")) {
		/* ...and of one that was, with no card there */
		no_card = true;
	} else if (!strcmp(name, "list-systems") || !strcmp(name, "list-systems-end")) {
		/* Files of several systems in one system's folder, for the design
		 * each wears: ten entries, so the second picture has the end of the
		 * list. The locked folder is one that may not be written into, which
		 * is what the app asks of any folder. */
		mkd(C("Roms/Saturn"));
		mkd(C("Roms/Saturn/Extras"));
		mkd(C("Roms/Saturn/Kept"));
		put(C("Roms/Saturn/Gem Cave.gba"), 110, 90 * KB);
		put(C("Roms/Saturn/Hop Frog.gbc"), 111, 60 * KB);
		put(C("Roms/Saturn/Lap Timer.nes"), 112, 40 * KB);
		put(C("Roms/Saturn/Moss Quest.sfc"), 113, 80 * KB);
		put_large(C("Roms/Saturn/Night Drive.chd"), 412 * MB);
		put_large(C("Roms/Saturn/Pixel Paint.nds"), 64 * MB);
		put(C("Roms/Saturn/Star Map.sms"), 114, 32 * KB);
		write_all(C("Roms/Saturn/Tiny Tactics.txt"), README, sizeof README - 1);
		if (chmod(C("Roms/Saturn/Kept"), 0555)) die("chmod", "Kept");
		go("Roms/Saturn");
		cursor_to(!strcmp(name, "list-systems") ? "Gem Cave.gba" : "Tiny Tactics.txt");
	} else if (!strcmp(name, "cards")) {
		/* The cards page as the app opens on it */
	} else if (!strcmp(name, "cards-carry")) {
		card_open(0);
		go("Books");
		cursor_to("Frankenstein.epub");
		more(0);
		back();
		tap(B);
	} else if (!strcmp(name, "pop-card-out") || !strcmp(name, "pop-card-in")) {
		card_open(1);
		line("card2 out");
		if (!strcmp(name, "pop-card-in")) {
			/* The first line's time over, then the card is in again */
			after(200);
			line("card2 in");
		}
		after(10);
		line("shot %s", file);
		file[0] = '\0';
	} else if (!strcmp(name, "box-top")) {
		cursor_to("My Things");
	} else if (!strcmp(name, "box-details")) {
		cursor_to("My Things");
		tap(X);
	} else if (!strcmp(name, "box-tray")) {
		go("My Things");
		cursor_to("note.sav");
		more(0);
		go("");
	} else if (!strcmp(name, "box-roms")) {
		go("My Things");
		cursor_to("note.sav");
		more(0);
		go("Roms");
	} else if (!strcmp(name, "top-folder")) {
		go("Roms/GBA");
		cursor_to("Rom Hacks");
		more(1);
		go("");
	} else if (!strcmp(name, "top-file")) {
		go("From My Computer");
		cursor_to("Read Me.txt");
		more(EDIT_FIRST);
		go("");
	} else if (!strcmp(name, "bios")) {
		go("Bios");
		cursor_to("scph5501.bin");
	} else if (!strcmp(name, "bios-tray")) {
		go("From My Computer");
		cursor_to("homebrew.bin");
		more(0);
		go("Bios");
	} else if (!strcmp(name, "bios-put")) {
		/* A BIOS file of 12 MB on its way into Bios: the system copies a
		 * piece a frame, and the ring has its share */
		put(C("From My Computer/saturn_bios.bin"), 104, 12 * MB);
		go("From My Computer");
		cursor_to("saturn_bios.bin");
		more(0);
		go("Bios");
		tap(START);
		after(30);
		line("shot %s", file);
		file[0] = '\0';
		after(40);
	} else if (!strcmp(name, "bios-ask")) {
		go("From My Computer");
		cursor_to("scph5501.bin");
		more(0);
		go("Bios");
		tap(START);
	} else if (!strcmp(name, "kept-empty")) {
		go("Roms/Ports/Empty");
	} else if (!strcmp(name, "list")) {
		go("From My Computer");
		cursor_to("Sky Garden (Rev 1) (Homebrew) (2026).gba");
	} else if (!strcmp(name, "top")) {
		cursor_to("Roms");
	} else if (!strcmp(name, "picture")) {
		go("Screenshots");
		cursor_to("Moss Quest 2026-12-20 19.32.png");
	} else if (!strcmp(name, "text")) {
		go("From My Computer");
		cursor_to("Read Me.txt");
	} else if (!strcmp(name, "tray")) {
		go("From My Computer");
		cursor_to("Sky Garden (Rev 1) (Homebrew) (2026).gba");
		more(1);
		go("Roms/GBA");
	} else if (!strcmp(name, "tray-many")) {
		go("Roms/GBA");
		cursor_to("Gem Cave.gba");
		pick();
		pick();
		pick();
		more(0);
		go("Books");
	} else if (!strcmp(name, "tray-full")) {
		go("Videos");
		cursor_to("ZyperOS Tour.mp4");
		more(0);
		go("Saves");
		fake_room = 34 * MB;
	} else if (!strcmp(name, "tray-kept")) {
		go("From My Computer");
		cursor_to("Read Me.txt");
		more(EDIT_FIRST);
		go("Roms/Ports");
	} else if (!strcmp(name, "details")) {
		go("From My Computer");
		cursor_to("Homebrew Pack.zip");
		tap(X);
	} else if (!strcmp(name, "details-send")) {
		send_can = true;
		go("From My Computer");
		cursor_to("Moss Quest.gba");
		tap(X);
	} else if (!strcmp(name, "details-kept")) {
		cursor_to("Roms");
		tap(X);
	} else if (!strcmp(name, "options")) {
		go("Roms/GBA");
		tap(START);
	} else if (!strcmp(name, "sort")) {
		go("Roms/GBA");
		tap(START);
		taps(DOWN, 2);
		tap(A);
	} else if (!strcmp(name, "question")) {
		go("From My Computer");
		cursor_to("Hop Frog.gb");
		more_delete();
	} else if (!strcmp(name, "clash")) {
		go("From My Computer");
		cursor_to("Moss Quest.gba");
		more(1);
		go("Roms/GBA");
		tap(START);
	} else if (!strcmp(name, "keyboard")) {
		go("From My Computer");
		cursor_to("Hop Frog.gb");
		more(2);
	} else if (!strcmp(name, "roms")) {
		/* The shelves' folders, each in its system's art */
		go("Roms");
		cursor_to("GBA");
	} else if (!strcmp(name, "keyboard-top")) {
		/* New Folder at the card's top with a name of ZyperOS's */
		tap(START);
		tap(A);
		type("apps");
		tap(START);
	} else if (!strcmp(name, "keyboard-taken")) {
		/* New Folder with the name of a folder that is there */
		go("My Things");
		tap(START);
		tap(A);
		type("saves");
		tap(START);
	} else if (!strcmp(name, "progress") || !strcmp(name, "stop")) {
		go("Videos");
		cursor_to("ZyperOS Tour.mp4");
		more(0);
		go("Books");
		gate_set(9);
		tap(START);
		if (!strcmp(name, "stop")) {
			after(30);
			tap(B);
		}
		picture(file);
		file[0] = '\0';
		after(4);
		if (!strcmp(name, "stop")) answer(A);
		then(open_the_gate);
	} else if (!strcmp(name, "information")) {
		go("Roms/GBA");
		cursor_to("Moss Quest.gba");
		tap(A);
	} else if (!strcmp(name, "information-folder")) {
		cursor_to("Roms");
		/* Information, under Copy: Roms has no other row */
		more(1);
		/* The folder's size and count are there */
		line("until counted");
	} else if (!strcmp(name, "read")) {
		go("From My Computer");
		cursor_to("Read Me.txt");
		tap(A);
	} else if (!strcmp(name, "read-large")) {
		go("From My Computer");
		cursor_to("Long Log.txt");
		tap(A);
	} else if (!strcmp(name, "view")) {
		go("Screenshots");
		cursor_to("Moss Quest 2026-12-20 19.32.png");
		tap(A);
	} else if (!strcmp(name, "zip")) {
		go("From My Computer");
		cursor_to("Homebrew Pack.zip");
		tap(A);
	} else if (!strcmp(name, "search") || !strcmp(name, "search-none")) {
		tap(START);
		tap(DOWN);
		tap(A);
		type(!strcmp(name, "search") ? "moss" : "zebra");
		typed(START);
	} else if (!strcmp(name, "empty")) {
		go("From My Computer");
		tap(START);
		tap(A);
		typed(START);
		done();
		tap(A);
	} else if (!strcmp(name, "pop-copied") || !strcmp(name, "pop-moved")) {
		go("From My Computer");
		cursor_to("Hop Frog.gb");
		more(!strcmp(name, "pop-moved"));
		go("Books");
		tap(START);
		done();
		after(12);
		line("shot %s", file);
		file[0] = '\0';
	} else if (!strcmp(name, "pop-copied-many")) {
		go("Roms/GBA");
		cursor_to("Gem Cave.gba");
		pick();
		pick();
		pick();
		more(0);
		go("Books");
		tap(START);
		done();
		after(12);
		line("shot %s", file);
		file[0] = '\0';
	} else if (!strcmp(name, "pop-deleted")) {
		go("From My Computer");
		cursor_to("Hop Frog.gb");
		more_delete();
		tap(RIGHT);
		answer(A);
		done();
		/* The frames went on while the question left: the picture a
		 * while after the pop-up line came */
		after(30);
		line("shot %s", file);
		file[0] = '\0';
	} else if (!strcmp(name, "pop-extracted")) {
		go("From My Computer");
		cursor_to("Homebrew Pack.zip");
		more(0);
		done();
		after(12);
		line("shot %s", file);
		file[0] = '\0';
	} else if (!strcmp(name, "pop-stopped")) {
		go("Roms/GBA");
		tap(START);
		taps(DOWN, 4);
		tap(A);
		more(0);
		go("Books");
		gate_set(4);
		tap(START);
		after(30);
		tap(B);
		tap(RIGHT);
		answer(A);
		done();
		/* The frames went on while the question left: the picture a
		 * while after the pop-up line came */
		after(30);
		line("shot %s", file);
		file[0] = '\0';
	} else if (!strcmp(name, "pop-nothing")) {
		/* What is carried is put down again */
		go("From My Computer");
		cursor_to("Hop Frog.gb");
		more(0);
		tap(Y);
		after(12);
		line("shot %s", file);
		file[0] = '\0';
	} else if (!strcmp(name, "notice-zip")) {
		struct zipper liar;

		zip_begin(&liar, C("Books/Says Too Much.zip"));
		fill_half(&liar);
		zip_end(&liar);
		go("Books");
		cursor_to("Says Too Much.zip");
		tap(A);
	} else if (!strcmp(name, "notice-failed")) {
		/* A copy the card stops taking at its third piece */
		go("Roms/GBA");
		tap(START);
		taps(DOWN, 4);
		tap(A);
		more(0);
		go("Books");
		fail_at = 3;
		tap(START);
		done();
	} else {
		printf("no picture called \"%s\"\n", name);
		return 2;
	}
	if (*file) picture(file);
	/* A question, a notice and the keyboard wait for their player: the run
	 * ends once they have their answer */
	if (!strncmp(name, "keyboard", 8) || !strncmp(name, "edit-keyboard", 13)) {
		typed(SELECT);
	} else if (!strcmp(name, "question") || !strcmp(name, "clash") || !strcmp(name, "bios-ask") || !strncmp(name, "notice-", 7) ||
	           !strcmp(name, "edit-leave") || !strcmp(name, "edit-restore") || !strcmp(name, "edit-full") || !strcmp(name, "edit-stale") ||
	           !strcmp(name, "edit-game")) {
		after(4);
		answer(B);
	} else if (!strncmp(name, "details", 7) || !strcmp(name, "box-details") || !strcmp(name, "edit-details") || !strncmp(name, "edit-last", 9) ||
	           !strcmp(name, "edit-not-text") || !strcmp(name, "edit-kept")) {
		/* Details waits for its player as a question does */
		after(4);
		answer(B);
	}
	play();
	fake_room = data_room = -1;
	fail_at = 0;
	gate_set(0);
	end();
	return access(out, F_OK) ? 1 : 0;
}

/* ---- The text editor ----
 *
 * A text file's lines with a cursor, from the text page: a line changed
 * with the keyboard, a value turned, lines added and taken out, Find, Save
 * with the old file kept, Restore, leaving with changes, a card with no
 * room, and the files that are read and not edited. Each run is the
 * buttons' and the card is read back: the file's bytes are what the
 * player's changes make of it and nothing else, its line ends as they were.
 * The engine's own promises (the power at every step of a save) are
 * check-files-edit's. */

#define VOLUME_60 "# Moss Quest\r\nfullscreen = true\r\nvolume = 60\r\nname = \"moss\"\r\n"
#define GAME    "A game reads this file. Saving keeps the old one."
#define GONE    "The card or the file is not there any more. Check the card and try again."
#define UNFINISHED "A save did not finish. The file is as it was."

/* A row of a line's Details taken: the panel leaves as a file's does */
static void line_row(int row)
{
	tap(X);
	taps(DOWN, row);
	tap(A);
	after(DETAILS_LEAVES);
}

/* The files the editor's runs and pictures are about */
static void editor_files(void)
{
	static const char LAYOUT[] = "# Moss Quest: the buttons\nrumble = on\n"
	                             "layout = \"A:jump B:run X:map Y:item L1:previous R1:next START:pause SELECT:quick-save\"\nstick = off\n";
	char log[4096];
	size_t at = 0;

	write_all(C("From My Computer/settings.cfg"), CFG, strlen(CFG));
	write_all(C("From My Computer/layout.cfg"), LAYOUT, strlen(LAYOUT));
	for (int i = 1; i <= 40; i++)
		at += (size_t)snprintf(log + at, sizeof log - at, i == 17 || i == 33 ? "%02d error: frog %d is missing\n" : "%02d room loaded, %d frogs\n", i, i);
	write_all(C("From My Computer/game.log"), log, at);
	write_all(C("From My Computer/odd.txt"), "one\0two\n", 8);
	write_all(C("Roms/Ports/notes.txt"), "a port's notes\n", 15);
	write_all(C("Roms/GBA/discs.m3u"), "Disc 1.chd\n", 11);
}

/* What File Transfer does while the file is open in the editor: another
 * file in its place */
static void written_by_another(void)
{
	if (unlink(C("From My Computer/settings.cfg"))) die("unlink", "settings.cfg");
	write_all(C("From My Computer/settings.cfg"), "theirs\r\n", 8);
}

/* ...and the file taken away while its text page is open */
static void taken_by_another(void)
{
	if (unlink(C("From My Computer/going.cfg"))) die("unlink", "going.cfg");
}

/* The lines of a file a game reads, its notice answered: a line copied,
 * pasted under it and changed; a line added and its keyboard left; one
 * taken out */
static void lines_in_and_out(void)
{
	struct seen *pasted;

	begin();
	go("Roms/GBA");
	cursor_to("discs.m3u");
	edit_it();
	after(8);
	answer(B);
	line_row(2);
	line_row(3);
	pasted = look();
	tap(A);
	type("Disc 2.chd");
	typed(START);
	line_row(0);
	typed(SELECT);
	line_row(0);
	type("Disc 3.chd");
	typed(START);
	tap(UP);
	line_row(4);
	tap(START);
	tap(A);
	done();
	play();
	CK(pasted->edit == 2 && pasted->lines == 2, "Copy Line, then Paste Below: the copy is under the cursor's line, and the cursor on it");
	CK(has_text(C("Roms/GBA/discs.m3u"), "Disc 1.chd\nDisc 3.chd\n") && has_text(C("Roms/GBA/discs.m3u.old"), "Disc 1.chd\n"),
	   "a line pasted and changed, one added and left with nothing typed (never there), one added and typed, one taken out: saved as just that");
}

#define LAST          "Some changes were not saved last time."
#define LAST_CHANGED  "Some changes were not saved last time. The file has changed since then."
#define NOT_KEPT      "Files cannot keep these changes if it closes. Save them before you leave."
#define CFG_45        "# Moss Quest\r\nfullscreen = true\r\nvolume = 45\r\nname = \"moss\"\r\n"

static int copies_seen;

/* The copy is written on a thread of its own after a change: waited for here,
 * and for no longer than a second where none comes */
static void a_copy_comes(void)
{
	for (int i = 0; i < 1000 && !(copies_seen = copies_left(NULL, false)); i++) SDL_Delay(1);
}

/* last.cfg as CFG has it, open in the editor with its third line changed */
static void last_changed(void)
{
	unlink(C("From My Computer/last.cfg"));
	unlink(C("From My Computer/last.cfg.old"));
	write_all(C("From My Computer/last.cfg"), CFG, strlen(CFG));
	begin();
	go("From My Computer");
	cursor_to("last.cfg");
	edit_it();
	taps(DOWN, 2);
	tap(A);
	type("volume = 45");
	typed(START);
}

/* The app started again, with what the run before left in its folder, and
 * the file opened in the editor */
static void last_again(void)
{
	with_copies = true;
	begin();
	go("From My Computer");
	cursor_to("last.cfg");
	edit_it();
	after(DETAILS_LEAVES);
}

static bool last_as_it_was(void)
{
	return has_text(C("From My Computer/last.cfg"), CFG) && !there(C("From My Computer/last.cfg.old"));
}

/* Changed lines that no save took: a copy of them in the app's own folder,
 * asked about once the file is opened again */
static void lines_kept(void)
{
	struct seen *asked, *in, *opts, *saved, *none, *copied, *told;
	char path[PATH_MAX];
	struct stat st;

	/* A pause and the end after it, as a lock and then the power are. The
	 * question closed with B: neither answer, so it comes again. */
	last_changed();
	line("pause");
	after(6);
	line("quit");
	play();
	CK(left && copies_left(NULL, false) == 1 && last_as_it_was() && parts_left() == 0,
	   "a pause and a quit with a changed line: a copy of the lines is in the app's own folder, and the file on the card is as it was");
	last_again();
	tap(B);
	after(DETAILS_LEAVES);
	asked = look();
	play();
	CK(!strcmp(asked->note, LAST) && !strcmp(asked->menu, "back drop"), "the app started again and the file opened: asked about the unsaved changes, with Bring Back and Delete Changes");
	CK(!strcmp(zy_tr(app->app, "edit.last.back"), "Bring Back") && !strcmp(zy_tr(app->app, "edit.last.delete"), "Delete Changes"),
	   "the row that lets them go is called by what it deletes: the heading over it is the file's name");
	CK(!asked->edit && asked->reading && copies_left(NULL, false) == 1 && last_as_it_was(), "B on it leaves the file closed, and the copy where it is");
	/* The rest is about a question that is asked */
	if (strcmp(asked->note, LAST)) return;

	/* Bring Back, and the app ended with the lines still not saved */
	last_again();
	tap(A);
	after(DETAILS_LEAVES);
	in = look();
	tap(START);
	opts = look();
	tap(B);
	line("quit");
	play();
	CK(!strcmp(in->note, LAST) && in->edit == 3 && in->lines == 4 && !*opts->why && last_as_it_was(),
	   "asked again; Bring Back, the row under the cursor: the lines are open and still to be saved, the cursor where it was, the file on the card not touched");
	CK(copies_left(NULL, false) == 1, "and the app ended there: they are kept again");

	/* Bring Back, and Save */
	last_again();
	tap(A);
	after(DETAILS_LEAVES);
	tap(START);
	tap(A);
	done();
	saved = look();
	play();
	CK(!strcmp(saved->said, "Saved. The old file is last.cfg.old") && has_text(C("From My Computer/last.cfg"), CFG_45) &&
	   has_text(C("From My Computer/last.cfg.old"), CFG) && !copies_left(NULL, false) && parts_left() == 0,
	   "Bring Back and Save: the file has the line, with the ends its lines had, and the copy is gone");
	last_again();
	none = look();
	play();
	CK(none->edit == 1 && !*none->note, "and the next opening asks nothing");

	/* Delete */
	last_changed();
	line("quit");
	play();
	last_again();
	tap(DOWN);
	tap(A);
	after(DETAILS_LEAVES);
	in = look();
	tap(START);
	opts = look();
	tap(B);
	play();
	CK(!strcmp(in->note, LAST) && in->edit == 1 && !strcmp(opts->why, "Nothing is changed yet.") && !copies_left(NULL, false) && last_as_it_was(),
	   "Delete Changes: the file is open as the card has it, and the copy is gone");
	last_again();
	none = look();
	play();
	CK(none->edit == 1 && !*none->note, "and the next opening asks nothing");

	/* Another program wrote the file meanwhile */
	last_changed();
	line("quit");
	play();
	if (unlink(C("From My Computer/last.cfg"))) die("unlink", "last.cfg");
	write_all(C("From My Computer/last.cfg"), "theirs\r\n", 8);
	last_again();
	tap(A);
	after(DETAILS_LEAVES);
	in = look();
	tap(START);
	tap(A);
	answer(A);
	done();
	copied = look();
	play();
	CK(!strcmp(in->note, LAST_CHANGED) && in->edit == 3, "a file that another program wrote since: the question says so, and Bring Back has the lines");
	CK(!strcmp(copied->said, "Saved as last 2.cfg") && has_text(C("From My Computer/last.cfg"), "theirs\r\n") &&
	   has_text(C("From My Computer/last 2.cfg"), CFG_45) && !copies_left(NULL, false),
	   "and Save asks first, as over any such file: a copy beside it keeps both, and nothing is left to ask about");

	/* The copy is there with no pause, and goes with the changes */
	last_changed();
	copies_seen = 0;
	then(a_copy_comes);
	tap(B);
	tap(RIGHT);
	answer(A);
	play();
	CK(copies_seen == 1, "a line changed: its copy is written with no pause, for the power that goes without one");
	CK(!copies_left(NULL, false) && last_as_it_was(), "Don't Save: the copy goes with the changes");
	last_changed();
	copies_seen = 0;
	then(a_copy_comes);
	tap(Y);
	play();
	CK(copies_seen == 1 && !copies_left(NULL, false), "the change taken back: the copy goes too");

	/* One that is not whole */
	last_changed();
	line("quit");
	play();
	if (copies_left(path, false) != 1 || stat(path, &st) || truncate(path, st.st_size - 5)) die("cut", "the copy");
	last_again();
	none = look();
	play();
	CK(none->edit == 1 && !*none->note && !copies_left(NULL, false), "a copy that is cut short: removed, and nothing is asked");

	/* No room for one */
	last_changed();
	after(8);
	answer(B);
	told = look();
	data_room = 16;
	play();
	data_room = -1;
	CK(noticed(told, "more.edit", NOT_KEPT) && told->edit == 3 && !copies_left(NULL, false) && parts_left() == 0,
	   "no room for a copy: said once in a notice, and the lines stay open");
}

/* The row `row` of the text in the picture `plate`: the color of the
 * theme's plate at its left, its middle and its right, from near its top
 * edge to near its bottom, where no letter is */
static bool plate_whole(int row)
{
	const zy_screen *s = zy_screen_of(app->app);
	const zy_theme *t = zy_theme_of(app->app);
	const int x[3] = { ZY_MARGIN - 4, s->units_w * 3 / 4, s->units_w - ZY_MARGIN + 6 };
	char path[PATH_MAX];
	SDL_Surface *bmp, *flat;
	bool whole = true;

	snprintf(path, sizeof path, "%s/plate.bmp", root);
	if (!(bmp = SDL_LoadBMP(path)) || !(flat = SDL_ConvertSurfaceFormat(bmp, SDL_PIXELFORMAT_ARGB8888, 0))) die("the picture", path);
	for (int i = 0; i < 3; i++) {
		for (int y = 192 + 48 * row + 6; y < 192 + 48 * (row + 1) - 6; y += 4) {
			const Uint32 *at = (const Uint32 *)(void *)((const char *)flat->pixels + (y * flat->h / s->units_h) * flat->pitch);
			const Uint32 is = at[x[i] * flat->w / s->units_w] & 0xffffff;

			if (is != ((Uint32)t->surface.r << 16 | (Uint32)t->surface.g << 8 | t->surface.b)) whole = false;
		}
	}
	SDL_FreeSurface(flat);
	SDL_FreeSurface(bmp);
	unlink(path);
	return whole;
}

static int the_editor(void)
{
	struct seen *read, *in, *out, *typed_, *turned, *undone, *saved, *left_, *kept, *found, *next, *round, *cleared;
	struct seen *game, *gone, *full, *not_text, *ports, *list, *power, *restored, *opts, *copied, *unsure, *finished;

	cards_as = ONE_CARD;
	editor_files();

	/* The way in, and out again with nothing changed */
	begin();
	go("From My Computer");
	cursor_to("settings.cfg");
	more_seen();
	list = look();
	tap(A);
	read = look();
	tap(A);
	in = look();
	taps(DOWN, 2);
	tap(B);
	out = look();
	play();
	CK(!strncmp(list->menu, "edit ", 5), "Details of a text file in the list: Edit is its first row");
	CK(!read->edit && in->edit == 1 && in->lines == 4, "A on the text page gives the lines a cursor, on the first of the file's four");
	CK(!out->edit && has_text(C("From My Computer/settings.cfg"), CFG) && !there(C("From My Computer/settings.cfg.old")),
	   "B with nothing changed goes back to reading: no question, and nothing on the card is touched");

	begin();
	go("From My Computer");
	cursor_to("settings.cfg");
	edit_it();
	tap(DOWN);
	after(40);
	shots_dir = root;
	line("shot plate");
	play();
	shots_dir = NULL;
	unsetenv("ZY_SHOTS");
	CK(plate_whole(1), "the line under the cursor is a plate of one color over its shadow, as the list's row is");

	/* A line changed with the keyboard, then Save in Options: the file's
	 * Windows line ends stay, and the file as it was is beside it */
	begin();
	go("From My Computer");
	cursor_to("settings.cfg");
	edit_it();
	taps(DOWN, 2);
	tap(A);
	type("volume = 60");
	typed(START);
	typed_ = look();
	tap(START);
	opts = look();
	tap(A);
	done();
	saved = look();
	play();
	CK(typed_->edit == 3, "the keyboard's Done leaves the cursor on the line that was changed");
	CK(!*opts->why, "Options opens on Save, which is live once a line is changed");
	CK(has_text(C("From My Computer/settings.cfg"), "# Moss Quest\r\nfullscreen = true\r\nvolume = 60\r\nname = \"moss\"\r\n"),
	   "Save: the line typed is the file's, and every line ends as the file's lines did");
	CK(has_text(C("From My Computer/settings.cfg.old"), CFG) && !strcmp(saved->said, "Saved. The old file is settings.cfg.old") && saved->edit == 3 &&
	   parts_left() == 0, "the file as it was is beside it as settings.cfg.old, the pop-up line names it, the lines are still open, no part left");

	/* A value with two states: A turns it with no keyboard, Y takes it
	 * back; turned again, B asks, and Save is the answer under the cursor.
	 * A question is the system's (zy_ask) and the app stands still under
	 * it, so what is looked at is what its answer left: Save here, and
	 * Don't Save, the other answer, in the run under this one. */
	begin();
	go("From My Computer");
	cursor_to("settings.cfg");
	edit_it();
	tap(DOWN);
	tap(A);
	turned = look();
	tap(Y);
	undone = look();
	tap(A);
	tap(B);
	answer(A);
	done();
	left_ = look();
	play();
	CK(turned->edit == 2 && !strcmp(undone->said, "Undone"), "A on fullscreen = true turns it where the cursor is, and Y takes it back and says so");
	CK(has_text(C("From My Computer/settings.cfg"), "# Moss Quest\r\nfullscreen = false\r\nvolume = 60\r\nname = \"moss\"\r\n"),
	   "B with a change asks, and its answer under the cursor saves: only the value is another, in the file's own letters");
	CK(!left_->edit && !strcmp(left_->said, "Saved. The old file is settings.cfg.old") &&
	   has_text(C("From My Computer/settings.cfg.old"), "# Moss Quest\r\nfullscreen = true\r\nvolume = 60\r\nname = \"moss\"\r\n") &&
	   !there(C("From My Computer/settings.cfg.2.old")) && parts_left() == 0,
	   "and leaves to the text page; the old file is the file as this opening found it, in the place of the one this editor left there before");

	/* Don't Save: the card has what it had */
	begin();
	go("From My Computer");
	cursor_to("settings.cfg");
	edit_it();
	tap(DOWN);
	tap(A);
	tap(B);
	tap(RIGHT);
	answer(A);
	kept = look();
	play();
	CK(!kept->edit && !strcmp(kept->said, "Nothing was changed") &&
	   has_text(C("From My Computer/settings.cfg"), "# Moss Quest\r\nfullscreen = false\r\nvolume = 60\r\nname = \"moss\"\r\n"),
	   "Don't Save leaves with the file as the card had it, and says that nothing was changed");

	/* Restore the Old File: the third row of Options once there is one */
	begin();
	go("From My Computer");
	cursor_to("settings.cfg");
	edit_it();
	tap(START);
	taps(DOWN, 2);
	tap(A);
	tap(RIGHT);
	answer(A);
	done();
	restored = look();
	play();
	CK(has_text(C("From My Computer/settings.cfg"), "# Moss Quest\r\nfullscreen = true\r\nvolume = 60\r\nname = \"moss\"\r\n") &&
	   has_text(C("From My Computer/settings.cfg.old"), "# Moss Quest\r\nfullscreen = false\r\nvolume = 60\r\nname = \"moss\"\r\n") &&
	   !strcmp(restored->said, "The old file is back") && restored->edit && parts_left() == 0,
	   "Restore the Old File, then Restore: the old file is the file, the file of then is the old one, and the lines are the old file's");

	/* The same row with a line changed: Restore takes the place of the
	 * lines, so it is dead until they are saved or taken back */
	begin();
	go("From My Computer");
	cursor_to("settings.cfg");
	edit_it();
	taps(DOWN, 2);
	tap(A);
	type("volume = 45");
	typed(START);
	tap(START);
	taps(DOWN, 2);
	opts = look();
	tap(A);
	tap(RIGHT);
	answer(A);
	tap(B);
	tap(START);
	tap(A);
	done();
	play();
	CK(!strcmp(opts->why, "Save your changes or undo them first."), "Restore the Old File with a line changed: the row is dead, and says what to do first");
	CK(has_text(C("From My Computer/settings.cfg"), "# Moss Quest\r\nfullscreen = true\r\nvolume = 45\r\nname = \"moss\"\r\n"),
	   "and the changed line is still there after A on it: Save puts it in the file");
	/* The file of the runs under this one, as it was */
	if (unlink(C("From My Computer/settings.cfg"))) die("unlink", "settings.cfg");
	write_all(C("From My Computer/settings.cfg"), VOLUME_60, strlen(VOLUME_60));

	/* Find: the first match from the cursor, Right to the next and round, B clears */
	begin();
	go("From My Computer");
	cursor_to("game.log");
	edit_it();
	tap(START);
	tap(DOWN);
	tap(A);
	type("ERROR");
	typed(START);
	found = look();
	tap(RIGHT);
	next = look();
	tap(RIGHT);
	round = look();
	tap(B);
	cleared = look();
	tap(B);
	play();
	CK(found->edit == 17 && found->lines == 40 && !strcmp(found->said, "1 of 2"), "Find, capitals aside: the cursor on the first line that has the text, and which match it is");
	CK(next->edit == 33 && !strcmp(next->said, "2 of 2") && round->edit == 17, "Right goes to the next match, and round to the first");
	CK(cleared->edit == 17, "B clears the matches first, and the lines stay open");

	/* A file a game reads says so once, in a notice over its lines. The
	 * rest with that file is about lines that are open. */
	begin();
	go("Roms/GBA");
	cursor_to("discs.m3u");
	edit_it();
	after(8);
	answer(B);
	game = look();
	play();
	CK(noticed(game, "more.edit", GAME) && game->edit == 1,
	   "a text file in a games folder: a notice says once that a game reads it, and B on it leaves the lines open");
	if (game->edit == 1) lines_in_and_out();

	/* The file gone between its text page and its lines */
	write_all(C("From My Computer/going.cfg"), CFG, strlen(CFG));
	begin();
	go("From My Computer");
	cursor_to("going.cfg");
	tap(A);
	then(taken_by_another);
	tap(A);
	after(8);
	answer(B);
	gone = look();
	play();
	CK(noticed(gone, "more.edit", GONE) && !gone->edit && gone->reading && !there(C("From My Computer/going.cfg")),
	   "A on the text page of a file that is not there any more: a notice says so, and B on it leaves the text page open");

	/* A card with no room: said in a notice, nothing written, and the changes stay */
	begin();
	go("From My Computer");
	cursor_to("settings.cfg");
	edit_it();
	tap(DOWN);
	tap(A);
	tap(START);
	tap(A);
	done();
	after(8);
	answer(B);
	full = look();
	fake_room = 16;
	play();
	fake_room = -1;
	CK(!strncmp(full->said, "The card has no room for this save.", 35) && full->edit == 2 &&
	   has_text(C("From My Computer/settings.cfg"), "# Moss Quest\r\nfullscreen = true\r\nvolume = 60\r\nname = \"moss\"\r\n") && parts_left() == 0,
	   "a card with no room for the save: said in a notice before the first byte, the file as it was, the lines and their change still there");

	/* A card that does not confirm the folder once the file has its new
	 * text: read and answered, and Save is there to take again. The first
	 * sync is the old file's. */
	write_all(C("From My Computer/unsure.cfg"), CFG, strlen(CFG));
	begin();
	go("From My Computer");
	cursor_to("unsure.cfg");
	edit_it();
	tap(DOWN);
	tap(A);
	tap(START);
	tap(A);
	done();
	after(8);
	answer(B);
	unsure = look();
	/* A save is over in the frame of its press */
	tap(START);
	tap(A);
	after(12);
	saved = look();
	unconfirmed_at = 2;
	atomic_store(&syncs, 0);
	play();
	CK(!strncmp(unsure->said, "The card did not confirm the save.", 34) && unsure->edit == 2 &&
	   has_text(C("From My Computer/unsure.cfg.old"), CFG) && parts_left() == 0,
	   "a save the card does not confirm: said in a notice and not as saved, the lines still open, the file as it was beside it");
	CK(!strcmp(saved->said, "Saved") && has_text(C("From My Computer/unsure.cfg"), "# Moss Quest\r\nfullscreen = false\r\nvolume = 80\r\nname = \"moss\"\r\n") &&
	   !there(C("From My Computer/unsure.cfg.2.old")),
	   "and Save again, with a card that confirms it: Saved, with one old file");
	begin();
	go("From My Computer");
	cursor_to("unsure.cfg");
	edit_it();
	tap(START);
	taps(DOWN, 2);
	tap(A);
	tap(RIGHT);
	answer(A);
	done();
	after(8);
	answer(B);
	restored = look();
	atomic_store(&syncs, 0);
	play();
	unconfirmed_at = 0;
	CK(!strncmp(restored->said, "The old file is back. The card did not confirm it", 49) && restored->edit && has_text(C("From My Computer/unsure.cfg"), CFG) &&
	   parts_left() == 0, "a restore the card does not confirm: the lines are the old file's, and a notice says that it is not confirmed");

	/* What is read and not edited: not text, and a folder ZyperOS keeps */
	begin();
	go("From My Computer");
	cursor_to("odd.txt");
	tap(A);
	tap(A);
	more_seen();
	not_text = look();
	/* B leaves the text page for its list */
	tap(B);
	go("Roms/Ports");
	cursor_to("notes.txt");
	tap(A);
	tap(A);
	more_seen();
	ports = look();
	play();
	CK(!not_text->edit && !strstr(not_text->menu, "edit") && !strcmp(not_text->note, "Files changes plain text only."),
	   "a file with a zero byte in it: A gives no cursor, Details has no Edit, and its note says why");
	if (geteuid())
		CK(!ports->edit && !strstr(ports->menu, "edit") && !strcmp(ports->note, PORTS), "a text file in Ports: read, not edited, with the line that says how its files are changed");

	/* The file written by another way while it is open: Save asks, and
	 * the answer under the cursor saves the lines as a copy beside it */
	begin();
	go("From My Computer");
	cursor_to("settings.cfg");
	edit_it();
	tap(DOWN);
	tap(A);
	then(written_by_another);
	tap(START);
	tap(A);
	answer(A);
	done();
	copied = look();
	play();
	CK(has_text(C("From My Computer/settings.cfg"), "theirs\r\n"),
	   "a file that another program wrote while it was open: Save asks first, and nothing is written over it");
	CK(has_text(C("From My Computer/settings 2.cfg"), "# Moss Quest\r\nfullscreen = false\r\nvolume = 60\r\nname = \"moss\"\r\n") &&
	   has_text(C("From My Computer/settings.cfg"), "theirs\r\n") && !strcmp(copied->said, "Saved as settings 2.cfg") && copied->edit == 2 && parts_left() == 0,
	   "Save a Copy, the answer under the cursor: the lines are a new file beside it, the other program's file is as it wrote it, and the copy is the file that is open");

	/* A save the power stopped is said once, as the file is opened again,
	 * and only where the file is the one it was. What the save writes of
	 * itself before it begins is kept while it runs, and put back as the
	 * power would have left it. */
	write_all(C("From My Computer/power.cfg"), CFG, strlen(CFG));
	begin();
	go("From My Computer");
	cursor_to("power.cfg");
	edit_it();
	tap(DOWN);
	tap(A);
	tap(START);
	tap(A);
	done();
	keep_mark = true;
	play();
	keep_mark = false;
	CK(has_text(C("From My Computer/power.cfg"), "# Moss Quest\r\nfullscreen = false\r\nvolume = 80\r\nname = \"moss\"\r\n") && !there(mark_at("saving")) &&
	   there(mark_at("saving.kept")), "a save has a mark in the app's folder while it runs, and none after it");
	/* Stopped after the new file has its name and before the mark is gone */
	mark_copy("saving.kept", "saving");
	begin();
	go("From My Computer");
	cursor_to("power.cfg");
	edit_it();
	finished = look();
	play();
	CK(finished->edit && !*finished->said && !there(mark_at("saving")),
	   "a save that the power stopped after the file had its new text: the file is opened, and nothing is said of a save that did not finish");
	/* Stopped before that: the file is the one it was */
	mark_copy("saving.kept", "saving");
	if (unlink(C("From My Computer/power.cfg"))) die("unlink", "power.cfg");
	write_all(C("From My Computer/power.cfg"), CFG, strlen(CFG));
	begin();
	go("From My Computer");
	cursor_to("power.cfg");
	edit_it();
	after(8);
	answer(B);
	power = look();
	play();
	CK(noticed(power, "more.edit", UNFINISHED) && power->edit == 1 && !there(mark_at("saving")),
	   "a save that the power stopped before that: said once, in a notice as the file's lines are opened again, and B on it leaves them open");
	lines_kept();
	end();
	return fails;
}

/* A picture of the editor: the steps to its screen written, and true. The
 * picture is taken by the caller but where `file` is emptied here. */
static bool editor_shot(const char *name, char *file)
{
	const bool log = !strcmp(name, "edit-find"), game = !strcmp(name, "edit-game"), wide = strstr(name, "long") != NULL;

	if (strncmp(name, "edit", 4) && strcmp(name, "notice-notkept")) return false;
	editor_files();
	if (!strncmp(name, "edit-last", 9)) {
		/* A run that ends with a line changed, and then the one the
		 * picture is of, which finds the copy the first one left */
		go("From My Computer");
		cursor_to("settings.cfg");
		edit_it();
		tap(DOWN);
		tap(A);
		line("quit");
		play();
		if (!strcmp(name, "edit-last-changed")) {
			if (unlink(C("From My Computer/settings.cfg"))) die("unlink", "settings.cfg");
			write_all(C("From My Computer/settings.cfg"), CFG_45, strlen(CFG_45));
		}
		with_copies = true;
		begin();
		go("From My Computer");
		cursor_to("settings.cfg");
		edit_it();
		return true;
	}
	if (!strcmp(name, "edit-not-text") || !strcmp(name, "edit-kept")) {
		go(name[5] == 'n' ? "From My Computer" : "Roms/Ports");
		cursor_to(name[5] == 'n' ? "odd.txt" : "notes.txt");
		tap(A);
		tap(X);
		return true;
	}
	go(game ? "Roms/GBA" : "From My Computer");
	cursor_to(game ? "discs.m3u" : log ? "game.log" : wide ? "layout.cfg" : "settings.cfg");
	edit_it();
	if (game) {
		/* The notice over the lines, as they get their cursor */
	} else if (log) {
		tap(START);
		tap(DOWN);
		tap(A);
		type("error");
		typed(START);
		/* The line that says which match it is has gone */
		after(200);
	} else if (wide) {
		taps(DOWN, 2);
		if (!strcmp(name, "edit-keyboard-long")) tap(A);
	} else if (!strcmp(name, "edit")) {
		taps(DOWN, 2);
	} else if (!strcmp(name, "edit-quick")) {
		tap(DOWN);
	} else if (!strcmp(name, "edit-keyboard")) {
		taps(DOWN, 2);
		tap(A);
	} else if (!strcmp(name, "edit-details")) {
		tap(DOWN);
		tap(X);
	} else {
		/* The rest have a change made: the value of the second line turned */
		tap(DOWN);
		tap(A);
		if (!strcmp(name, "edit-options")) {
			tap(START);
		} else if (!strcmp(name, "edit-leave")) {
			tap(B);
		} else if (!strcmp(name, "edit-stale")) {
			then(written_by_another);
			tap(START);
			tap(A);
		} else if (!strcmp(name, "notice-notkept")) {
			/* No room for a copy of the line in the app's own folder */
			data_room = 16;
		} else if (!strcmp(name, "edit-full")) {
			fake_room = 16;
			tap(START);
			tap(A);
			done();
		} else if (strcmp(name, "edit-changed")) {
			/* Saved: the pop-up line; then Options with Restore, and its question */
			tap(START);
			tap(A);
			done();
			if (!strcmp(name, "edit-saved")) {
				after(12);
				line("shot %s", file);
				file[0] = '\0';
			} else {
				after(200);
				tap(START);
				if (!strcmp(name, "edit-restore")) {
					taps(DOWN, 2);
					tap(A);
				}
			}
		}
	}
	return true;
}

static time_t began;

static int said(int rc, const char *phase)
{
	clear(root);
	if (rc) {
		printf("check-files-app: %d failed\n", rc);
		return 1;
	}
	printf("check-files-app%s: passed in %ld s\n", phase, (long)(time(NULL) - began));
	return 0;
}

static void hung(int sig)
{
	static const char said_[] = "FAILED the check itself: hung: no end in " PART_SECONDS " seconds, and no row after the last one above was judged\n";

	(void)sig;
	if (write(STDOUT_FILENO, said_, sizeof said_ - 1) < 0) _exit(4);
	_exit(3);
}

int main(int argc, char **argv)
{
	const char *tmp = getenv("TMPDIR"), *phase = argc >= 2 ? argv[1] : "";
	char tmpl[PATH_MAX];
	int rc;

	setvbuf(stdout, NULL, _IOLBF, 0);
	began = time(NULL);
	signal(SIGALRM, hung);
	alarm((unsigned)atoi(PART_SECONDS));
	/* No window, no sound, and the app's own folder as its pack */
	setenv("SDL_VIDEODRIVER", "dummy", 1);
	setenv("SDL_RENDER_DRIVER", "software", 1);
	setenv("SDL_AUDIODRIVER", "dummy", 1);
	if (!getenv("ZY_APP_DIR") || !getenv("ZY_FONTS") || !getenv("ZY_ART")) {
		printf("FAILED the check itself: ZY_APP_DIR (apps/files), ZY_FONTS (the system's faces) and ZY_ART (its art) are not set\n");
		return 2;
	}
	if (!strcmp(phase, "album") && argc == 3) {
		umask(022);
		setenv("ZY_LANG", "en", 1);
		return the_album(argv[2]);
	}
	snprintf(tmpl, sizeof tmpl, "%s/files-app-check-XXXXXX", tmp && *tmp ? tmp : "/tmp");
	if (!mkdtemp(tmpl) || !realpath(tmpl, root)) die("mkdtemp", tmpl);
	umask(022);
	if (!strcmp(phase, "shot") && (argc == 4 || argc == 5)) {
		rc = shot(argv[2], argv[3], argc == 5 ? argv[4] : "");
		clear(root);
		return rc;
	}
	/* The check reads the app's words in English */
	setenv("ZY_LANG", "en", 1);
	if (!strcmp(phase, "box")) return said(the_box(), " (the folders the system keeps)");
	make_cards();
	if (!strcmp(phase, "bios")) return said(the_bios(), " (the Bios folder)");
	if (!strcmp(phase, "moves")) return said(the_moves(), " (what was moved, said to the system)");
	if (!strcmp(phase, "top")) return said(the_top(), " (a card's top)");
	if (!strcmp(phase, "cards")) return said(two_cards(), " (two cards)");
	if (!strcmp(phase, "edit")) return said(the_editor(), " (the text editor)");
	if (*phase) {
		printf("no part of the check is called \"%s\"\n", phase);
		clear(root);
		return 2;
	}
	return said(one_card(), "");
}
