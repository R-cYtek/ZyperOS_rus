/* See clipfile.h. */
#include "clipfile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

/* More than any clip comes to: a length past it is a broken file's */
#define MOST (256u << 20)

static const uint8_t SIG[8] = { 137, 'P', 'N', 'G', 13, 10, 26, 10 };

static uint32_t u32(const uint8_t *p)
{
	return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static void to32(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}

/* The tape's length and its sum, then the tape */
uint8_t *clip_packed(const uint8_t *tape, size_t n, size_t *out)
{
	uLongf z = compressBound((uLong)n);
	uint8_t *b;

	if (!n || n > MOST || !(b = malloc(8 + z))) return NULL;
	to32(b, (uint32_t)n);
	to32(b + 4, (uint32_t)crc32(0, tape, (uInt)n));
	if (compress2(b + 8, &z, tape, (uLong)n, 6) != Z_OK) {
		free(b);
		return NULL;
	}
	*out = 8 + z;
	return b;
}

/* The chunk after the header, whose place is the same in every PNG */
static bool meta_of(FILE *f, char *meta, size_t cap, uint32_t *len)
{
	uint8_t h[8 + 25 + 8], sum[4];

	if (fread(h, 1, sizeof h, f) != sizeof h || memcmp(h, SIG, 8) || memcmp(h + 12, "IHDR", 4) ||
	    memcmp(h + 37, "zyMt", 4) || (*len = u32(h + 33)) >= cap || fread(meta, 1, *len, f) != *len ||
	    fread(sum, 1, 4, f) != 4)
		return false;
	meta[*len] = '\0';
	return u32(sum) == (uint32_t)crc32(crc32(0, h + 37, 4), (const uint8_t *)meta, *len) && strlen(meta) == *len;
}

bool clip_meta(const char *path, char *meta, size_t cap)
{
	FILE *f = fopen(path, "rbe");
	uint32_t n;
	const bool ok = f && meta_of(f, meta, cap, &n);

	if (f) fclose(f);
	if (!ok && cap) meta[0] = '\0';
	return ok;
}

static const char *line_of(const char *meta, const char *key, size_t *len)
{
	const size_t k = strlen(key);
	const char *p = meta;

	while (*p) {
		const size_t n = strcspn(p, "\n");

		if (n > k && !strncmp(p, key, k) && p[k] == '=') {
			*len = n;
			return p;
		}
		p += n + (p[n] == '\n');
	}
	return NULL;
}

bool clip_said(const char *meta, const char *key, char *out, size_t cap)
{
	size_t n;
	const char *p = line_of(meta, key, &n);

	if (cap) out[0] = '\0';
	if (!p || n - strlen(key) - 1 >= cap) return false;
	n -= strlen(key) + 1;
	memcpy(out, p + strlen(key) + 1, n);
	out[n] = '\0';
	return true;
}

bool clip_say(char *meta, size_t cap, const char *key, const char *value)
{
	size_t n = 0, all = strlen(meta);
	char *p = (char *)(uintptr_t)line_of(meta, key, &n);
	const size_t was = p ? n + (p[n] == '\n') : 0, add = *value ? strlen(key) + strlen(value) + 2 : 0;

	if (strpbrk(value, "\n\r") || all - was + add >= cap) return false;
	if (p) memmove(p, p + was, strlen(p + was) + 1);
	if (add) snprintf(meta + strlen(meta), cap - strlen(meta), "%s=%s\n", key, value);
	return true;
}

static uint8_t *whole(const char *path, size_t *n)
{
	FILE *f = fopen(path, "rbe");
	uint8_t *b = NULL;
	long len = -1;

	if (!f) return NULL;
	if (!fseek(f, 0, SEEK_END)) len = ftell(f);
	if (len > 0 && (unsigned long)len < MOST && !fseek(f, 0, SEEK_SET) && (b = malloc((size_t)len)) &&
	    fread(b, 1, (size_t)len, f) != (size_t)len) {
		free(b);
		b = NULL;
	}
	fclose(f);
	*n = (size_t)len;
	return b;
}

uint8_t *clip_tape(const char *path, char *meta, size_t cap, size_t *n)
{
	size_t fn = 0, at = 8;
	uint8_t *f, *raw = NULL;

	if (!clip_meta(path, meta, cap) || !(f = whole(path, &fn))) return NULL;
	while (at + 12 <= fn) {
		const uint32_t len = u32(f + at);
		const uint8_t *d = f + at + 8;
		uLongf got;

		if (len > fn - at - 12) break;
		if (memcmp(f + at + 4, "zyRw", 4)) { at += 12 + (size_t)len; continue; }
		if (len <= 8 || u32(d + len) != (uint32_t)crc32(0, f + at + 4, len + 4)) break;
		got = u32(d);
		if (!got || got > MOST || !(raw = malloc(got))) break;
		if (uncompress(raw, &got, d + 8, len - 8) != Z_OK || got != u32(d) || (uint32_t)crc32(0, raw, (uInt)got) != u32(d + 4)) {
			free(raw);
			raw = NULL;
		}
		*n = got;
		break;
	}
	free(f);
	return raw;
}

uint8_t *clip_resaid(const char *path, const char *meta, size_t *n)
{
	char was[CLIP_META_MOST];
	const size_t len = strlen(meta);
	size_t fn = 0, rest;
	uint8_t *f, *b;

	if (len >= CLIP_META_MOST || !clip_meta(path, was, sizeof was) || !(f = whole(path, &fn))) return NULL;
	rest = 33 + 12 + strlen(was);
	if (fn < rest || !(b = malloc(fn - strlen(was) + len))) {
		free(f);
		return NULL;
	}
	memcpy(b, f, 33);
	to32(b + 33, (uint32_t)len);
	memcpy(b + 37, "zyMt", 4);
	memcpy(b + 41, meta, len);
	to32(b + 41 + len, (uint32_t)crc32(0, b + 37, (uInt)(4 + len)));
	memcpy(b + 45 + len, f + rest, fn - rest);
	free(f);
	*n = 45 + len + fn - rest;
	return b;
}
