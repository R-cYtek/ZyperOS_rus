/* SPDX-License-Identifier: GPL-3.0-only */
/* See vidstill.h. */
#include "vidstill.h"

#include <fcntl.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

/* The most a still can be: a frame of 640x480 as a PNG is a few hundred
 * kilobytes, and nothing the size of a photo belongs here */
#define STILL_MOST (8u * 1024 * 1024)

bool vidstill_named(const char *path)
{
	const size_t n = path ? strlen(path) : 0;

	return n > 4 && !strcasecmp(path + n - 4, ".mp4");
}

static uint32_t be32(const uint8_t *p)
{
	return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static uint64_t be64(const uint8_t *p) { return (uint64_t)be32(p) << 32 | be32(p + 4); }

typedef struct { char name[5]; int64_t at, end; } box;   /* `at`: what is in it */

static bool get(FILE *f, int64_t at, void *to, size_t n)
{
	return fseeko(f, (off_t)at, SEEK_SET) == 0 && fread(to, 1, n, f) == n;
}

/* The box at `*at`, no farther than `end`, and `*at` past it */
static bool next(FILE *f, int64_t *at, int64_t end, box *b)
{
	uint8_t h[16];
	int64_t size, head = 8;

	if (*at + 8 > end || !get(f, *at, h, 8)) return false;
	size = be32(h);
	if (size == 1) {
		if (*at + 16 > end || !get(f, *at, h, 16)) return false;
		size = (int64_t)be64(h + 8);
		head = 16;
	} else if (size == 0) {
		size = end - *at;
	}
	if (size < head || size > end - *at) return false;
	memcpy(b->name, h + 4, 4);
	b->name[4] = '\0';
	b->at = *at + head;
	b->end = *at + size;
	*at = b->end;
	return true;
}

/* The first box named `name` from `at` */
static bool find(FILE *f, int64_t at, int64_t end, const char *name, box *b)
{
	/* A box is eight bytes at least, but a file of nothing else is none */
	for (int k = 0; k < 4096 && next(f, &at, end, b); k++)
		if (!memcmp(b->name, name, 4)) return true;
	return false;
}

bool vidstill_read(FILE *f, vidstill *v)
{
	uint8_t h[96];
	int64_t end, at;
	box moov, b, t;

	memset(v, 0, sizeof *v);
	if (fseeko(f, 0, SEEK_END) != 0 || (end = (int64_t)ftello(f)) <= 0) return false;
	if (!find(f, 0, end, "moov", &moov) || !find(f, moov.at, moov.end, "mvhd", &b)) return false;
	/* Version 1 has its times in 64 bits */
	if (b.end - b.at < 32 || !get(f, b.at, h, 32)) return false;
	{
		const uint32_t scale = be32(h + (h[0] == 1 ? 20 : 12));
		const uint64_t d = h[0] == 1 ? be64(h + 24) : be32(h + 16);

		if (!scale || d / scale > 86400) return false;
		v->ms = (long)(d * 1000 / scale);
	}
	/* The track with a size is the picture's: the sound's says 0 by 0 */
	at = moov.at;
	for (int k = 0; k < 16 && next(f, &at, moov.end, &t); k++) {
		size_t from;

		if (memcmp(t.name, "trak", 4) || !find(f, t.at, t.end, "tkhd", &b) || b.end - b.at < 84) continue;
		if (!get(f, b.at, h, 84)) return false;
		from = h[0] == 1 ? 88 : 76;
		if (from == 88 && (b.end - b.at < 96 || !get(f, b.at, h, 96))) continue;
		if (!be32(h + from) || !be32(h + from + 4)) continue;
		v->w = (int)lround(be32(h + from) / 65536.0);
		v->h = (int)lround(be32(h + from + 4) / 65536.0);
		break;
	}
	if (v->w < 1 || v->h < 1) return false;
	/* moov/udta/meta/ilst/covr/data: a meta has four bytes before its boxes,
	 * a data eight before its bytes */
	if (find(f, moov.at, moov.end, "udta", &b) && find(f, b.at, b.end, "meta", &b) &&
	    find(f, b.at + 4, b.end, "ilst", &b) && find(f, b.at, b.end, "covr", &b) &&
	    find(f, b.at, b.end, "data", &b) && b.end - b.at > 8 && b.end - b.at < STILL_MOST) {
		v->at = (long)(b.at + 8);
		v->bytes = (size_t)(b.end - b.at - 8);
	}
	return true;
}

/* ---- the player's name for it --------------------------------------------- */

static const char NAM[4] = { '\251', 'n', 'a', 'm' };
static const char *const WAY[3] = { "udta", "meta", "ilst" };
/* All of a FAT card's file, and an index of one */
#define FILE_MOST  (4ll * 1024 * 1024 * 1024 - 1)
#define INDEX_MOST (256ll * 1024 * 1024)

bool vidstill_name(FILE *f, char *out, size_t n)
{
	int64_t end;
	box b;
	size_t k;

	*out = '\0';
	if (fseeko(f, 0, SEEK_END) != 0 || (end = (int64_t)ftello(f)) <= 0) return false;
	if (!find(f, 0, end, "moov", &b) || !find(f, b.at, b.end, "udta", &b) || !find(f, b.at, b.end, "meta", &b) ||
	    !find(f, b.at + 4, b.end, "ilst", &b) || !find(f, b.at, b.end, NAM, &b) || !find(f, b.at, b.end, "data", &b) ||
	    b.end - b.at <= 8)
		return false;
	k = (size_t)(b.end - b.at - 8);
	if (k > n - 1) k = n - 1;
	if (!get(f, b.at + 8, out, k)) k = 0;
	/* Never half of a letter: one that goes on past the end goes whole */
	if (k && b.at + 8 + (int64_t)k < b.end) {
		uint8_t more;

		if (get(f, b.at + 8 + (int64_t)k, &more, 1) && (more & 0xc0) == 0x80) {
			while (k && ((uint8_t)out[k - 1] & 0xc0) == 0x80) k--;
			if (k) k--;
		}
	}
	out[k] = '\0';
	return out[0] != '\0';
}

static void put32(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)(v >> 24), p[1] = (uint8_t)(v >> 16), p[2] = (uint8_t)(v >> 8), p[3] = (uint8_t)v;
}

static size_t put_box(uint8_t *to, const char *four, size_t size)
{
	put32(to, (uint32_t)size);
	memcpy(to + 4, four, 4);
	return 8;
}

/* What is in a box, `n` bytes at `p`, written to `to` with the name in its place
 * below WAY[deep]: how many bytes, or BAD where it is no boxes */
#define BAD SIZE_MAX
static size_t renamed(const uint8_t *p, size_t n, int deep, const char *name, uint8_t *to)
{
	const size_t len = strlen(name);
	size_t at = 0, w = 0;
	bool had = false;

	/* A meta has four bytes before its boxes */
	if (deep == 2) {
		if (n < 4) return BAD;
		memcpy(to, p, 4);
		at = w = 4;
	}
	while (at + 8 <= n) {
		const uint32_t size = be32(p + at);

		if (size < 8 || size > n - at) return BAD;
		if (deep < 3 && !had && !memcmp(p + at + 4, WAY[deep], 4)) {
			const size_t k = renamed(p + at + 8, size - 8, deep + 1, name, to + w + 8);

			if (k == BAD) return BAD;
			put_box(to + w, WAY[deep], 8 + k);
			w += 8 + k;
			had = true;
		} else if (deep < 3 || memcmp(p + at + 4, NAM, 4) != 0) {
			memcpy(to + w, p + at, size);
			w += size;
		}
		at += size;
	}
	if (deep == 3 && len) {
		w += put_box(to + w, NAM, 24 + len);
		w += put_box(to + w, "data", 16 + len);
		put32(to + w, 1);              /* UTF-8 */
		put32(to + w + 4, 0);
		memcpy(to + w + 8, name, len);
		w += 8 + len;
	} else if (deep < 3 && !had && len) {
		static const uint8_t none[4 + 33] = { 0, 0, 0, 0,   0, 0, 0, 33, 'h', 'd', 'l', 'r', 0, 0, 0, 0, 0, 0, 0, 0,
		                                      'm', 'd', 'i', 'r', 'a', 'p', 'p', 'l' };
		const size_t head = deep == 1 ? sizeof none : 0;
		const size_t k = renamed(none, head, deep + 1, name, to + w + 8);

		put_box(to + w, WAY[deep], 8 + k);
		w += 8 + k;
	}
	return w;
}

bool vidstill_rename(const char *path, const char *name)
{
	const int fd = open(path, O_RDWR | O_CLOEXEC | O_NOFOLLOW);
	FILE *f = fd >= 0 ? fdopen(fd, "r+b") : NULL;
	int64_t end, n = 0;
	uint8_t *was = NULL, *is = NULL;
	size_t k = 0;
	bool ok = false;
	box moov;

	if (!f) {
		if (fd >= 0) close(fd);
		return false;
	}
	/* All that is added at the most: the name, and the boxes it is in */
	if (fseeko(f, 0, SEEK_END) != 0 || (end = (int64_t)ftello(f)) <= 0 || !find(f, 0, end, "moov", &moov)) goto out;
	n = moov.end - moov.at;
	if (n > INDEX_MOST || !(was = malloc((size_t)n)) || !(is = malloc((size_t)n + strlen(name) + 256)) ||
	    !get(f, moov.at, was, (size_t)n) || (k = renamed(was, (size_t)n, 0, name, is + 8)) == BAD)
		goto out;
	put_box(is, "moov", 8 + k);
	if (end + 8 + (int64_t)k > FILE_MOST) goto out;
	if (pwrite(fd, is, 8 + k, (off_t)end) != (ssize_t)(8 + k) || fsync(fd) != 0) {
		if (ftruncate(fd, (off_t)end) != 0) perror(path);
		goto out;
	}
	/* "koov" is no box anything knows, and is stepped over as "free" is */
	ok = pwrite(fd, "k", 1, (off_t)(moov.at - 4)) == 1 && fsync(fd) == 0;
	if (ok && pwrite(fd, "free", 4, (off_t)(moov.at - 4)) != 4) perror(path);
out:
	free(was);
	free(is);
	if (fclose(f) != 0) ok = false;
	return ok;
}

void *vidstill_bytes(FILE *f, size_t *n)
{
	vidstill v;
	void *p;

	*n = 0;
	if (!vidstill_read(f, &v) || !v.bytes || !(p = malloc(v.bytes))) return NULL;
	if (!get(f, v.at, p, v.bytes)) {
		free(p);
		return NULL;
	}
	*n = v.bytes;
	return p;
}

void vidstill_time(long ms, char *out, size_t n)
{
	const long s = ms < 0 ? 0 : (ms + 500) / 1000;

	if (s < 3600) snprintf(out, n, "%ld:%02ld", s / 60, s % 60);
	else snprintf(out, n, "%ld:%02ld:%02ld", s / 3600, s / 60 % 60, s % 60);
}
