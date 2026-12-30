/* SPDX-License-Identifier: GPL-3.0-only */
/* See logsaved.h. */
#include "logsaved.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utime.h>
#include <zlib.h>

#define BLOCK 512
#define LONGEST 1024   /* a name with its folders: ports/<255>/patchlog_error.txt and the pack's own */

/* A header's number, octal digits; -1 for anything else */
static long long octal(const unsigned char *p, int n)
{
	long long v = 0;
	int i = 0, digits = 0;

	while (i < n && p[i] == ' ') i++;
	for (; i < n && p[i] >= '0' && p[i] <= '7'; i++, digits++) v = v * 8 + (p[i] - '0');
	return digits && (i == n || !p[i] || p[i] == ' ') ? v : -1;
}

/* The header's sum: of its bytes, its own eight as spaces */
static bool sum_right(const unsigned char h[BLOCK])
{
	long long sum = 0;
	int i;

	for (i = 0; i < BLOCK; i++) sum += i >= 148 && i < 156 ? ' ' : h[i];
	return sum == octal(h + 148, 8);
}

static bool empty(const unsigned char h[BLOCK])
{
	int i;

	for (i = 0; i < BLOCK; i++)
		if (h[i]) return false;
	return true;
}

/* Every part of the name one that stays in its folder, and no control byte */
static bool name_stays(const char *name)
{
	const char *p = name;

	while (*p) {
		const size_t len = strcspn(p, "/");

		if (!len || len > 255 || (len <= 2 && !strncmp(p, "..", len))) return false;
		for (size_t i = 0; i < len; i++)
			if ((unsigned char)p[i] < 0x20 || p[i] == 0x7f) return false;
		p += len;
		if (*p && !*++p) return false;
	}
	return p > name;
}

/* A log's name, as the Board asks for it: .log or .txt, and a number of three
 * digits at most after it for one before (zyperos.log.3) */
static bool name_log(const char *name)
{
	const size_t all = strlen(name);
	size_t n = all;

	while (n && isdigit((unsigned char)name[n - 1])) n--;
	if (n < all && (!n || all - n > 3 || name[--n] != '.')) return false;
	return n > 4 && (!strncmp(name + n - 4, ".log", 4) || !strncmp(name + n - 4, ".txt", 4));
}

static bool block(gzFile g, unsigned char h[BLOCK])
{
	return gzread(g, h, BLOCK) == BLOCK;
}

/* The next `size` bytes, and what fills their last block, to `out` or away */
static bool pass(gzFile g, FILE *out, long long size)
{
	unsigned char buf[BLOCK * 32];

	while (size > 0) {
		const long long whole = (size + BLOCK - 1) / BLOCK * BLOCK;
		const unsigned want = whole < (long long)sizeof buf ? (unsigned)whole : (unsigned)sizeof buf;
		const size_t mine = size < (long long)want ? (size_t)size : want;

		if (gzread(g, buf, want) != (int)want) return false;
		if (fwrite(buf, 1, mine, out) != mine) return false;
		size -= (long long)mine;
	}
	return true;
}

static bool one_file(gzFile g, const char *path, long long size, long long when)
{
	struct utimbuf t;
	int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0644);
	FILE *out = fd >= 0 ? fdopen(fd, "wb") : NULL;
	bool ok;

	if (!out) {
		if (fd >= 0) close(fd);
		return false;
	}
	ok = pass(g, out, size);
	if (fclose(out) != 0) ok = false;
	/* when the log was written, as the pack kept it */
	t.actime = t.modtime = (time_t)when;
	if (ok && when > 0) utime(path, &t);
	return ok;
}

/* To the end of the gzip: its own sum is looked at there */
static bool rest(gzFile g)
{
	unsigned char h[BLOCK];
	int n, more = 0;

	while ((n = gzread(g, h, sizeof h)) > 0)
		if (++more > 128) return false;
	return n == 0;
}

static bool open_all(gzFile g, const char *dir, long long room, int entries, char *folder, size_t fn)
{
	unsigned char h[BLOCK];
	char name[LONGEST], longer[LONGEST] = "", path[LONGEST * 2];
	int files = 0;

	for (;;) {
		long long size;
		size_t n;
		bool is_dir;

		if (!block(g, h)) return false;
		if (empty(h)) return files > 0 && rest(g);
		if (!sum_right(h) || (size = octal(h + 124, 12)) < 0) return false;
		if (h[156] == 'L') {
			/* a name of more than 99 bytes, in blocks of its own */
			const int whole = (int)((size + BLOCK - 1) / BLOCK * BLOCK);

			if (size <= 0 || size >= LONGEST || gzread(g, longer, (unsigned)whole) != whole) return false;
			longer[size] = '\0';
			continue;
		}
		is_dir = h[156] == '5';
		if (!is_dir && h[156] != '0' && h[156] != '\0') return false;
		if (longer[0]) snprintf(name, sizeof name, "%s", longer);
		else if (h[345]) snprintf(name, sizeof name, "%.155s/%.100s", (const char *)h + 345, (const char *)h);
		else snprintf(name, sizeof name, "%.100s", (const char *)h);
		longer[0] = '\0';
		n = strlen(name);
		if (is_dir && n && name[n - 1] == '/') name[n - 1] = '\0';
		if (--entries < 0 || !name_stays(name) || (is_dir && size)) return false;
		if (snprintf(path, sizeof path, "%s/%s", dir, name) >= (int)sizeof path) return false;
		if (!folder[0]) {
			/* the pack's own folder first, and a new one */
			if (!is_dir || strchr(name, '/') || strlen(name) >= fn || mkdir(path, 0755) != 0) return false;
			snprintf(folder, fn, "%s", name);
			continue;
		}
		n = strlen(folder);
		if (strncmp(name, folder, n) != 0 || name[n] != '/') return false;
		if (is_dir) {
			if (mkdir(path, 0755) != 0) return false;
			continue;
		}
		if (!name_log(name) || (room -= size) < 0) return false;
		if (!one_file(g, path, size, octal(h + 136, 12))) return false;
		files++;
	}
}

bool logsaved_open(const char *pack, const char *dir, long long room, int entries, char *folder, size_t n)
{
	struct stat st;
	gzFile g = NULL;
	int fd = open(pack, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
	bool ok;

	folder[0] = '\0';
	if (fd < 0 || fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || !(g = gzdopen(fd, "rb"))) {
		if (fd >= 0) close(fd);
		return false;
	}
	ok = open_all(g, dir, room, entries, folder, n);
	return gzclose_r(g) == Z_OK && ok;
}
